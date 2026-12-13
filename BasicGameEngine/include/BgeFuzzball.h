#pragma once
// defines: bge.physics.fuzzball
// Seconds, world units, constant linear velocities. A snapshot owns its input.
// Each caller owns its scratch space. No renderer, live objects or callbacks.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <future>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace bge
{
namespace fuzz
{
using Id = std::uint64_t;
inline Id handle(unsigned slot, unsigned generation)
{
    return (Id(generation) << 32) | slot;
}
struct Vec
{
    double x = 0, y = 0, z = 0;
    double &operator[](int i) { return i == 0 ? x : i == 1 ? y : z; }
    double operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
    Vec operator+(Vec b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec operator-(Vec b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec operator*(double k) const { return {x * k, y * k, z * k}; }
    bool operator==(Vec b) const { return x == b.x && y == b.y && z == b.z; }
};
inline double dot(Vec a, Vec b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline double length(Vec a)
{
    return std::sqrt(dot(a, a));
}
inline Vec axis(int i, double s)
{
    Vec v;
    v[i] = s;
    return v;
}
inline double sign(double x)
{
    return x < 0 ? -1 : 1;
}
struct Body
{
    Id id;
    Vec p, v;
    double radius = 1; // zero selects a box
    Vec half{};
    double inverseMass = 1, restitution = 1;
    unsigned layer = 1, mask = ~0u, group = 0;
    bool solid = true, enabled = true;
    Vec extent(int dim) const
    {
        Vec e = radius > 0 ? Vec{radius, radius, radius} : half;
        if (dim == 2)
            e.z = 0;
        return e;
    }
};
struct Tint
{
    Vec rgb;
    double weight;
};
inline Tint neighborhood(Vec d, double range)
{
    // Y up. Half-open sectors make points on an axis reverse symmetrically.
    Vec c{.7, .7, .7};
    if (d.x > 0 && d.y >= 0)
        c = {.15, 1, .4};
    else if (d.x <= 0 && d.y > 0)
        c = {.16, .52, 1};
    else if (d.x < 0 && d.y <= 0)
        c = {.78, .32, 1};
    else if (d.x >= 0 && d.y < 0)
        c = {1, .65, .1};
    return {c, range > 0 ? std::clamp(1 - length(d) / range, 0., 1.) : 0};
}

struct Contact
{
    double time = 0;
    Vec normal{}, point{}; // from B towards A
    double depth = 0;
    Id a = 0, b = 0;
};
inline bool root(Vec p, Vec v, double radius, double dt, double &t)
{
    const double c = dot(p, p) - radius * radius, m = dot(p, v), q = dot(v, v);
    if (c <= 0)
    {
        t = 0;
        return true;
    }
    if (m >= 0 || q == 0)
        return false;
    const double disc = std::fma(-q, c, m * m);
    if (disc < -8 * std::numeric_limits<double>::epsilon() * m * m)
        return false;
    t = c / (-m + std::sqrt((std::max)(0., disc)));
    return t <= dt;
}
// defines: bge.physics.fuzzball.geometry
// Graph2 ribbon-barrier. Between slab crossings the squared distance to
// the closest point is a single quadratic, even on rounded edges.
inline bool roundBox(Vec p, Vec v, Vec e, double r, double dt, int dim, Contact &hit)
{
    double cut[8] = {0, dt};
    int count = 2;
    for (int i = 0; i < dim; ++i)
        if (v[i] != 0)
        {
            for (double side : {-e[i], e[i]})
            {
                double t = (side - p[i]) / v[i];
                if (t > 0 && t < dt)
                    cut[count++] = t;
            }
        }
    std::sort(cut, cut + count);
    for (int k = 1; k < count; ++k)
    {
        double l = cut[k - 1], u = cut[k], tau;
        Vec origin = p + v * l, mid = p + v * ((l + u) * .5), a, b;
        for (int i = 0; i < dim; ++i)
            if (std::abs(mid[i]) > e[i])
            {
                a[i] = origin[i] - sign(mid[i]) * e[i];
                b[i] = v[i];
            }
        if (!root(a, b, r, u - l, tau))
            continue;
        hit.time = l + tau;
        Vec x = p + v * hit.time, d;
        int nearest = 0;
        for (int i = 0; i < dim; ++i)
        {
            d[i] = x[i] - std::clamp(x[i], -e[i], e[i]);
            if (e[i] - std::abs(x[i]) < e[nearest] - std::abs(x[nearest]))
                nearest = i;
        }
        double dist = length(d);
        hit.normal = dist ? d * (1 / dist) : axis(nearest, sign(x[nearest]));
        hit.depth = dist ? (std::max)(0., r - dist) : r + e[nearest] - std::abs(x[nearest]);
        return true;
    }
    return false;
}
inline bool impact(const Body &a, const Body &b, double dt, int dim, Contact &hit)
{
    hit = {};
    hit.a = a.id;
    hit.b = b.id;
    Vec p = a.p - b.p, v = a.v - b.v;
    if (dim == 2)
        p.z = v.z = 0;
    if (a.radius && b.radius)
    {
        double r = a.radius + b.radius;
        if (!root(p, v, r, dt, hit.time))
            return false;
        Vec d = p + v * hit.time;
        double dist = length(d);
        hit.normal = dist ? d * (1 / dist) : (length(v) ? v * (-1 / length(v)) : Vec{1, 0, 0});
        hit.depth = (std::max)(0., r - dist);
    }
    else if (a.radius || b.radius)
    {
        const Body &ball = a.radius ? a : b;
        const Body &box = a.radius ? b : a;
        double dir = a.radius ? 1 : -1;
        if (!roundBox(p * dir, v * dir, box.half, ball.radius, dt, dim, hit))
            return false;
        hit.point = ball.p + ball.v * hit.time - hit.normal * ball.radius;
        hit.normal = hit.normal * dir;
        return true;
    }
    else
    {
        Vec e = a.half + b.half;
        double enter = 0, leave = dt, depth = std::numeric_limits<double>::infinity();
        int face = 0, nearFace = 0;
        for (int i = 0; i < dim; ++i)
        {
            double gap = e[i] - std::abs(p[i]);
            if (gap < depth)
            {
                depth = gap;
                nearFace = i;
            }
            if (v[i] == 0)
            {
                if (gap < 0)
                    return false;
                continue;
            }
            double lo = (-e[i] - p[i]) / v[i], hi = (e[i] - p[i]) / v[i];
            if (lo > hi)
                std::swap(lo, hi);
            if (lo > enter)
            {
                enter = lo;
                face = i;
            }
            leave = (std::min)(leave, hi);
            if (enter > leave)
                return false;
        }
        hit.time = enter;
        hit.depth = (std::max)(0., depth);
        hit.normal = enter ? axis(face, -sign(v[face])) : axis(nearFace, sign(p[nearFace]));
        Vec ac = a.p + a.v * enter, bc = b.p + b.v * enter;
        for (int i = 0; i < dim; ++i)
            hit.point[i] = .5 * ((std::max)(ac[i] - a.half[i], bc[i] - b.half[i]) +
                                 (std::min)(ac[i] + a.half[i], bc[i] + b.half[i]));
        return true;
    }
    hit.point = a.p + a.v * hit.time - hit.normal * a.radius;
    return true;
}

// defines: bge.physics.fuzzball.index
struct Bounds
{
    Vec lo, hi;
};
inline Bounds sweep(const Body &a, double dt, int dim)
{
    Vec e = a.extent(dim), end = a.p + a.v * dt;
    Bounds b{};
    for (int k = 0; k < dim; ++k)
    {
        b.lo[k] = (std::min)(a.p[k], end[k]) - e[k];
        b.hi[k] = (std::max)(a.p[k], end[k]) + e[k];
    }
    return b;
}
struct Cell
{
    int x, y, z;
    bool operator==(Cell b) const { return x == b.x && y == b.y && z == b.z; }
};
struct Hash
{
    size_t operator()(Cell c) const
    {
        return (unsigned(c.x) * 73856093u) ^ (unsigned(c.y) * 19349663u) ^ (unsigned(c.z) * 83492791u);
    }
};
inline bool cells(Bounds b, double h, Cell &lo, Cell &hi, size_t &budget)
{
    int a[3], z[3];
    size_t n = 1;
    for (int k = 0; k < 3; ++k)
    {
        double l = std::floor(b.lo[k] / h), u = std::floor(b.hi[k] / h);
        if (!(l >= -2147483647. && u <= 2147483646. && u >= l) || u - l + 1 > budget / n)
            return false;
        a[k] = int(l);
        z[k] = int(u);
        n *= size_t(u - l + 1);
    }
    budget -= n;
    lo = {a[0], a[1], a[2]};
    hi = {z[0], z[1], z[2]};
    return true;
}
template <class F> inline void visit(Cell a, Cell b, F fn)
{
    for (int x = a.x; x <= b.x; ++x)
        for (int y = a.y; y <= b.y; ++y)
            for (int z = a.z; z <= b.z; ++z)
                fn(Cell{x, y, z});
}
using Index = std::size_t;
using Pair = std::pair<Index, Index>;
using Grid = std::unordered_map<Cell, std::vector<Index>, Hash>;
enum class Mode
{
    Auto,
    Brute,
    HashGrid,
    Hybrid,
    Kd
};
struct Config
{
    double width = 64;
    int dim = 2;
    Mode mode = Mode::Auto;
    unsigned iterations = 64;
    unsigned workers = 1; // optional parallel narrow phase for large candidate sets
};
struct Fixed
{
    Index index;
    Cell lo, hi;
    bool operator==(const Fixed &b) const { return index == b.index && lo == b.lo && hi == b.hi; }
};
struct Stats
{
    size_t candidates = 0, duplicates = 0, contacts = 0, fallbacks = 0, responses = 0, rebuilds = 0;
};
struct IndexedHit
{
    Pair pair;
    Contact hit;
};
struct Scratch
{
    Grid movers, fixed;
    std::vector<Fixed> cached, stationary, dynamic;
    std::vector<Pair> pairs;
    std::vector<Bounds> bounds, subtree;
    std::vector<Index> order;
    std::vector<IndexedHit> hits;
    Mode mode = Mode::Brute;

    void buildTree(Index l, Index r, int dim)
    {
        if (l == r)
            return;
        Index m = (l + r) / 2;
        Bounds box = bounds[order[l]];
        for (Index i = l + 1; i < r; ++i)
            for (int k = 0; k < dim; ++k)
            {
                box.lo[k] = (std::min)(box.lo[k], bounds[order[i]].lo[k]);
                box.hi[k] = (std::max)(box.hi[k], bounds[order[i]].hi[k]);
            }
        subtree[m] = box;
        Vec span = box.hi - box.lo;
        int k = span.x >= span.y ? 0 : 1;
        if (span.z > span[k])
            k = 2;
        std::nth_element(order.begin() + l, order.begin() + m, order.begin() + r, [&](Index i, Index j) {
            return bounds[i].lo[k] + bounds[i].hi[k] < bounds[j].lo[k] + bounds[j].hi[k];
        });
        buildTree(l, m, dim);
        buildTree(m + 1, r, dim);
    }
    template <class F> void walk(Index l, Index r, Index i, F &emit) const
    {
        if (l == r)
            return;
        Index m = (l + r) / 2;
        auto overlap = [&](const Bounds &b) {
            for (int k = 0; k < 3; ++k)
                if (bounds[i].lo[k] > b.hi[k] || bounds[i].hi[k] < b.lo[k])
                    return false;
            return true;
        };
        if (!overlap(subtree[m]))
            return;
        if (i < order[m] && overlap(bounds[order[m]]))
            emit(i, order[m]);
        walk(l, m, i, emit);
        walk(m + 1, r, i, emit);
    }
    static void populate(Grid &grid, const std::vector<Fixed> &list)
    {
        grid.clear();
        for (auto &f : list)
            visit(f.lo, f.hi, [&](Cell c) { grid[c].push_back(f.index); });
    }
    void build(const std::vector<Body> &bodies, double dt, Config cfg, Stats &stats)
    {
        mode = cfg.mode == Mode::Auto ? (bodies.size() <= 16 ? Mode::Brute : Mode::Hybrid) : cfg.mode;
        pairs.clear();
        hits.clear();
        if (mode == Mode::Brute)
            return;
        stationary.clear();
        dynamic.clear();
        bounds.resize(bodies.size());
        size_t budget = 2000000;
        for (Index i = 0; i < bodies.size(); ++i)
        {
            auto &a = bodies[i];
            bounds[i] = sweep(a, dt, cfg.dim);
            if (mode == Mode::Kd)
                continue;
            Fixed f{i};
            size_t left = (std::min)(budget, size_t(65536)), before = left;
            if (!cells(bounds[i], cfg.width, f.lo, f.hi, left))
            {
                mode = Mode::Brute;
                ++stats.fallbacks;
                return;
            }
            budget -= before - left;
            (mode == Mode::Hybrid && a.v == Vec{} ? stationary : dynamic).push_back(f);
        }
        if (mode == Mode::Kd)
        {
            order.resize(bodies.size());
            subtree.resize(order.size());
            for (Index i = 0; i < order.size(); ++i)
                order[i] = i;
            buildTree(0, order.size(), cfg.dim);
            return;
        }
        if (stationary != cached)
        {
            populate(fixed, stationary);
            cached = stationary;
            ++stats.rebuilds;
        }
        populate(movers, dynamic);
    }
    static bool allowed(const Body &a, const Body &b)
    {
        return a.enabled && b.enabled && a.group == b.group && (a.layer & b.mask) && (b.layer & a.mask);
    }
    void query(const std::vector<Body> &bodies, Stats &stats)
    {
        if (mode == Mode::Brute)
            return; // stream exhaustive pairs without quadratic storage
        auto emit = [&](Index i, Index j) {
            if (allowed(bodies[i], bodies[j]))
                pairs.emplace_back((std::min)(i, j), (std::max)(i, j));
        };
        if (mode == Mode::Kd)
        {
            for (Index i = 0; i < bodies.size(); ++i)
                walk(0, order.size(), i, emit);
        }
        else
        {
            for (auto grid : {&fixed, &movers})
                for (auto &bucket : *grid)
                {
                    auto &ids = bucket.second;
                    for (Index i = 0; i < ids.size(); ++i)
                        for (Index j = i + 1; j < ids.size(); ++j)
                            emit(ids[i], ids[j]);
                    if (grid == &movers && !fixed.empty())
                    {
                        auto it = fixed.find(bucket.first);
                        if (it != fixed.end())
                            for (auto i : ids)
                                for (auto j : it->second)
                                    emit(i, j);
                    }
                    if (pairs.size() > 4000000)
                    {
                        pairs.clear();
                        mode = Mode::Brute;
                        ++stats.fallbacks;
                        return;
                    }
                }
        }
        std::sort(pairs.begin(), pairs.end());
        auto last = std::unique(pairs.begin(), pairs.end());
        stats.duplicates += pairs.end() - last;
        pairs.erase(last, pairs.end());
    }
    template <class F> void each(const std::vector<Body> &bodies, F fn) const
    {
        if (mode != Mode::Brute)
        {
            for (auto p : pairs)
                fn(p);
            return;
        }
        for (Index i = 0; i < bodies.size(); ++i)
            for (Index j = i + 1; j < bodies.size(); ++j)
                if (allowed(bodies[i], bodies[j]))
                    fn(Pair{i, j});
    }
    void exact(const std::vector<Body> &bodies, double dt, int dim, Stats &stats, unsigned workers = 1)
    {
        // Workers read immutable pairs and bodies, writing only their own
        // result vector. Join in pair order before the owner applies impulses.
        if (mode != Mode::Brute && workers > 1 && pairs.size() >= 1024)
        {
            Index count = (std::min)({Index(workers), Index(16), pairs.size() / 512});
            std::vector<std::future<std::vector<IndexedHit>>> jobs;
            for (Index k = 0; k < count; ++k)
            {
                Index first = pairs.size() * k / count, last = pairs.size() * (k + 1) / count;
                jobs.push_back(std::async(std::launch::async, [this, &bodies, dt, dim, first, last] {
                    std::vector<IndexedHit> local;
                    for (Index i = first; i < last; ++i)
                    {
                        auto p = pairs[i];
                        Contact h;
                        if (impact(bodies[p.first], bodies[p.second], dt, dim, h))
                            local.push_back({p, h});
                    }
                    return local;
                }));
            }
            for (auto &job : jobs)
            {
                auto local = job.get();
                hits.insert(hits.end(), local.begin(), local.end());
            }
            stats.candidates += pairs.size();
        }
        else
            each(bodies, [&](Pair p) {
                Contact h;
                ++stats.candidates;
                if (impact(bodies[p.first], bodies[p.second], dt, dim, h))
                    hits.push_back({p, h});
            });
        stats.contacts += hits.size();
    }
};
// defines: bge.physics.fuzzball.response
inline bool actionable(const Body &a, const Body &b, const Contact &h)
{
    return a.solid && b.solid && a.inverseMass + b.inverseMass > 0 &&
           (h.depth > 1e-9 || dot(a.v - b.v, h.normal) < -1e-10);
}
inline void respond(Body &a, Body &b, const Contact &h)
{
    const double inv = a.inverseMass + b.inverseMass;
    if (!actionable(a, b, h))
        return;
    Vec shift = h.normal * (h.depth / inv);
    a.p = a.p + shift * a.inverseMass;
    b.p = b.p - shift * b.inverseMass;
    double speed = dot(a.v - b.v, h.normal);
    if (speed < 0)
    {
        double e = std::clamp((std::min)(a.restitution, b.restitution), 0., 1.);
        Vec impulse = h.normal * (-(1 + e) * speed / inv);
        a.v = a.v + impulse * a.inverseMass;
        b.v = b.v - impulse * b.inverseMass;
    }
}
struct Result
{
    std::vector<Body> bodies;
    std::vector<Contact> events;
    Stats stats;
    double unconsumed = 0;
};
inline Result simulate(const std::vector<Body> &snapshot, double seconds, Config cfg, Scratch &scratch)
{
    if (!(cfg.width > 0 && std::isfinite(cfg.width) && seconds >= 0 && std::isfinite(seconds)) ||
        (cfg.dim != 2 && cfg.dim != 3))
        throw std::invalid_argument("invalid tick or grid");
    Result result;
    auto &bodies = result.bodies;
    bodies = snapshot;
    std::sort(bodies.begin(), bodies.end(), [](const Body &a, const Body &b) { return a.id < b.id; });
    for (Index i = 0; i < bodies.size(); ++i)
    {
        Body &a = bodies[i];
        if ((i && bodies[i - 1].id == a.id) ||
            !(a.radius >= 0 && a.half.x >= 0 && a.half.y >= 0 && a.half.z >= 0 && a.inverseMass >= 0) ||
            !std::isfinite(length(a.p) + length(a.v) + length(a.half) + a.radius + a.inverseMass +
                           a.restitution))
            throw std::invalid_argument("invalid collider");
        if (cfg.dim == 2)
            a.p.z = a.v.z = 0;
    }
    double left = seconds;
    std::vector<Pair> previous;
    for (unsigned iteration = 0; iteration < cfg.iterations; ++iteration)
    {
        auto &stats = result.stats;
        scratch.build(bodies, left, cfg, stats);
        scratch.query(bodies, stats);
        scratch.exact(bodies, left, cfg.dim, stats, cfg.workers);
        double step = left;
        for (auto &x : scratch.hits)
            if (actionable(bodies[x.pair.first], bodies[x.pair.second], x.hit))
                step = (std::min)(step, x.hit.time);

        // Only report contacts on the path actually travelled. Suppress
        // persistent touching across successive re-queries within this tick.
        std::vector<Pair> current;
        for (auto &x : scratch.hits)
            if (x.hit.time <= step)
            {
                current.push_back(x.pair);
                if (x.hit.time == 0 && std::binary_search(previous.begin(), previous.end(), x.pair))
                    continue;
                Contact event = x.hit;
                event.time += seconds - left;
                result.events.push_back(event);
            }
        previous.swap(current);
        for (auto &a : bodies)
            if (a.enabled)
                a.p = a.p + a.v * step;
        left -= step;
        bool changed = false;
        for (auto &x : scratch.hits)
            if (x.hit.time == step)
            {
                Body &a = bodies[x.pair.first];
                Body &b = bodies[x.pair.second];
                if (!actionable(a, b, x.hit))
                    continue;
                respond(a, b, x.hit);
                ++stats.responses;
                changed = true;
            }
        if (!changed || left == 0)
            break;
    }
    result.unconsumed = left; // freeze at last safe impact if iteration budget ran out
    if (left > 0)
        ++result.stats.fallbacks;
    std::stable_sort(result.events.begin(), result.events.end(),
                     [](const Contact &a, const Contact &b) { return a.time < b.time; });
    return result;
}

// State protected by the host's object mutex. No locks inside the solver.
template <size_t N> struct Revision
{
    Id scene = 0;
    std::array<unsigned, N> generation{};
    void replace(size_t slot)
    {
        ++generation.at(slot);
        ++scene;
    }
    bool accepts(const Revision &expected, bool alive) const
    {
        return alive && scene == expected.scene && generation == expected.generation;
    }
};
} // namespace fuzz
} // namespace bge
