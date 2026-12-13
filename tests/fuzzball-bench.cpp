// trigger: bge.physics.fuzzball.timing
#include "../BasicGameEngine/include/BgeFuzzball.h"
#include "../BasicGameEngine/include/BgeScenePrimitives.h"
#include <chrono>
#include <iostream>
#include <mutex>
#include <random>
#include <string>
using namespace bge::fuzz;
using Clock = std::chrono::steady_clock;
using Samples = std::vector<double>;
constexpr double dt = 1. / 60;
static double us(Clock::time_point a, Clock::time_point b)
{
    return std::chrono::duration<double, std::micro>(b - a).count();
}
static void report(Samples values)
{
    std::sort(values.begin(), values.end());
    std::cout << ',' << values[values.size() / 2] << ',' << values[size_t(std::ceil(.95 * values.size())) - 1];
}
static std::vector<Body> scene(const std::string &kind, int count)
{
    std::mt19937 random(217);
    auto unit = [&]() { return double(random()) / 4294967296.; };
    double side = std::sqrt(count) * (kind == "clustered" ? 10 : 65);
    std::vector<Body> v;
    for (int i = 0; i < count; ++i)
    {
        Body a{Id(i), {side * (unit() - .5), side * (unit() - .5)}, {}, .5 + unit() * 2};
        if (kind == "moving" || i % 10 == 0)
            a.v = {300 * (unit() - .5), 300 * (unit() - .5)};
        else
            a.inverseMass = 0;
        if (i % 8 == 7)
        {
            a.half = {1, 3};
            a.radius = 0;
        }
        v.push_back(a);
    }
    return v;
}
static void verify(const Scratch &s, const Scratch &ref)
{
    if (s.hits.size() != ref.hits.size())
        throw std::runtime_error("contact count mismatch");
    for (size_t i = 0; i < s.hits.size(); ++i)
        if (s.hits[i].pair != ref.hits[i].pair || s.hits[i].hit.time != ref.hits[i].hit.time)
            throw std::runtime_error("contact mismatch");
}
int main()
{
    std::cout << "scene,n,index,candidates,duplicates,contacts,fallbacks,impulses";
    for (auto stage : {"build", "update", "query", "exact", "resolve", "lock", "steady"})
        std::cout << ',' << stage << "_median_us," << stage << "_p95_us";
    std::cout << '\n';
    for (std::string kind : {"sparse", "clustered", "moving"})
        for (int n : {10, 32, 64, 128, 512, 2048, 20001})
        {
            if (n == 20001 && kind != "sparse")
                continue;
            auto input = scene(kind, n), next = input;
            for (auto &a : next)
                a.p = a.p + a.v * dt;
            if (n == 10)
            {
                // Legacy endpoint-only radius flags, measured separately from CCD.
                std::array<BgeObjectSlotState, 10> slots{};
                for (int i = 0; i < n; ++i)
                {
                    slots[i].visible = true;
                    slots[i].x = float(next[i].p.x);
                    slots[i].y = float(next[i].p.y);
                    slots[i].radius = float(next[i].radius);
                }
                Samples elapsed;
                size_t overlaps = 0;
                for (int i = 0; i < n; ++i)
                    for (int j = i + 1; j < n; ++j)
                        overlaps += BgeObjectSlotsOverlap(slots[i], slots[j]);
                for (int i = -4; i < 31; ++i)
                {
                    auto start = Clock::now();
                    BgeUpdateCollisionFlags(slots);
                    auto end = Clock::now();
                    if (std::any_of(slots.begin(), slots.end(), [](auto &a) { return a.collisionDetected; }) !=
                        (overlaps > 0))
                        throw std::runtime_error("flag mismatch");
                    if (i >= 0)
                        elapsed.push_back(us(start, end));
                }
                std::cout << kind << ",10,legacy-flags,45,0," << overlaps << ",0,0,,,,,,";
                report(elapsed);
                std::cout << ",,,,";
                report(elapsed);
                std::cout << '\n';
            }
            Scratch ref;
            Stats refstats;
            ref.exact(next, dt, 2, refstats);
            for (auto item : {std::make_pair(Mode::Brute, "brute"),
                              {Mode::HashGrid, "grid"},
                              {Mode::Hybrid, "hybrid"},
                              {Mode::Kd, "kd"}})
            {
                if (n == 20001 && item.first == Mode::Brute)
                    continue; // one oracle traversal above
                Config cfg{8, 2, item.first};
                Samples build, update, query, exact, resolve, lockWait, total;
                Stats stats;
                std::mutex owner;
                for (int repeat = -4; repeat < 31; ++repeat)
                {
                    auto v = next;
                    Scratch s;
                    Stats cold;
                    stats = {};
                    auto start = Clock::now();
                    s.build(input, dt, cfg, cold);
                    auto t0 = Clock::now();
                    s.build(v, dt, cfg, stats);
                    auto t1 = Clock::now();
                    s.query(v, stats);
                    auto t2 = Clock::now();
                    s.exact(v, dt, 2, stats);
                    auto t3 = Clock::now();
                    double step = dt;
                    for (auto &h : s.hits)
                        if (actionable(v[h.pair.first], v[h.pair.second], h.hit))
                            step = (std::min)(step, h.hit.time);
                    for (auto &a : v)
                        a.p = a.p + a.v * step;
                    for (auto &h : s.hits)
                        if (h.hit.time == step)
                        {
                            Body &a = v[h.pair.first];
                            Body &b = v[h.pair.second];
                            if (actionable(a, b, h.hit))
                            {
                                respond(a, b, h.hit);
                                ++stats.responses;
                            }
                        }
                    auto end = Clock::now();
                    std::unique_lock<std::mutex> guard(owner);
                    auto acquired = Clock::now();
                    guard.unlock();
                    verify(s, ref);
                    if (repeat < 0)
                        continue;
                    build.push_back(us(start, t0));
                    update.push_back(us(t0, t1));
                    query.push_back(us(t1, t2));
                    exact.push_back(us(t2, t3));
                    resolve.push_back(us(t3, end));
                    lockWait.push_back(us(end, acquired));
                    total.push_back(us(t0, end));
                }
                std::cout << kind << ',' << n << ',' << item.second << ',' << stats.candidates << ','
                          << stats.duplicates << ',' << stats.contacts << ',' << stats.fallbacks << ','
                          << stats.responses;
                for (auto &samples : {build, update, query, exact, resolve, lockWait, total})
                    report(samples);
                std::cout << std::endl;
            }
        }
}
