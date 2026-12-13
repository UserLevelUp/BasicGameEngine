// consumer: bge.physics.fuzzball
// defines: bge.physics.fuzzball.owner
// Included by BasicGameEngine.cpp. All mutable state below belongs to
// ballConfigMutex. Only the game-loop owner advances or renders a frame.
namespace FuzzHost
{
using namespace bge::fuzz;
constexpr Id wallId = ~Id(0);
struct Frame
{
    std::vector<Body> input;
    std::vector<Pair> pairs;
    std::vector<Contact> hits;
    Vec viewport;
    double seconds = 0, width = 0;
    unsigned selected = 0;
    bool debug = false;
};
struct Settings
{
    int group = -1;
    bool debug = false, demo = false;
    double width = 64;
    Body wall{wallId, {}, {}, 0, {}, 0, .8};
    std::shared_ptr<const Frame> frame;
} settings;
std::atomic<bool> enabled{false};

bool eligible()
{
    return g_activeGameModule == BgeActiveGameModule::None && !g_vectorShipActive && !g_ufoActive &&
           std::none_of(g_objectSlots.begin(), g_objectSlots.end(), [](const BgeObjectSlotState &s) {
               return s.visible && !s.isDeleted &&
                      (s.kind != BgeObjectKind::Generic || s.shape != BgeObjectShape::Ball);
           });
}

// trigger: bge.physics.fuzzball.demo
bool command(const std::vector<std::wstring> &args, std::wstring &status)
{
    if (!CurrentProcessOwnsGameLoop())
    {
        status = L"Run fuzzball in bge.game-loop";
        return false;
    }
    auto op = args.size() > 1 ? LowerArg(args[1]) : L"status";
    auto vp = CurrentGameViewport();
    std::lock_guard<std::mutex> lock(ballConfigMutex);
    auto &cfg = settings;
    if (op == L"off")
        cfg = {};
    else if (op == L"on" || op == L"demo")
    {
        if (!eligible())
        {
            status = L"Fuzzball needs a generic bouncing-ball scene";
            return false;
        }
        cfg = {};
        if (op == L"demo")
        {
            AddObjectGroupStateLocked(L"Fuzzball");
            cfg.demo = cfg.debug = true;
            // The Graph2 marble and wall scaled uniformly to the viewport.
            double u = (std::max)(1., (std::min)(vp.width / 126., vp.playHeight / 86.));
            Vec center{vp.width * .5, vp.playTop + vp.playHeight * .5};
            cfg.width = 14 * u;
            cfg.wall.p = center + Vec{u, 0};
            cfg.wall.half = {u, 21 * u};
            for (auto &slot : g_objectSlots)
                slot.visible = false;
            auto &s = g_objectSlots[0];
            s = BgeObjectSlotState{};
            s.visible = true;
            s.x = float(center.x - 35 * u);
            s.y = float(center.y + 10 * u);
            s.velocityX = float(3000 * u);
            s.velocityY = float(-1000 * u);
            s.radius = float(5 * u);
            for (int i = 0; i < 4; ++i)
            {
                auto &dotSlot = g_objectSlots[i + 1];
                dotSlot = s;
                dotSlot.x = float(center.x + (i % 2 ? 38 : -48) * u);
                dotSlot.y = float(center.y + (i < 2 ? 30 : -30) * u);
                dotSlot.radius = float(2 * u);
                dotSlot.velocityX = dotSlot.velocityY = 0;
                dotSlot.colorR = .65f;
                dotSlot.colorG = .82f;
                dotSlot.colorB = 1;
            }
            g_selectedObjectSlot = 0;
            g_ballAnimationRunning = true;
            RefreshSelectedObjectGlobalsLocked();
            PersistActiveObjectGroupLocked();
        }
        cfg.group = g_activeObjectGroupIndex;
    }
    else if (op == L"debug" && args.size() == 3 && (args[2] == L"on" || args[2] == L"off"))
    {
        cfg.debug = args[2] == L"on";
    }
    else if (op == L"wall")
    {
        if (cfg.group != g_activeObjectGroupIndex || !eligible())
        {
            status = L"Enable fuzzball in this group first";
            return false;
        }
        if (args.size() == 3 && LowerArg(args[2]) == L"off")
            cfg.wall.half = {};
        else
        {
            status = L"fuzzball wall left top width height restitution (0 to 1)";
            if (args.size() != 7)
                return false;
            double v[5]{};
            for (int i = 0; i < 5; ++i)
            {
                wchar_t *end = nullptr;
                const auto &token = args[i+2];
                v[i] = std::wcstod(token.c_str(), &end);
                if (end == token.c_str() || *end || !std::isfinite(v[i]) || std::abs(v[i]) > 1e8)
                    return false;
            }
            if (v[2] <= 0 || v[3] <= 0 || v[4] < 0 || v[4] > 1)
                return false;
            cfg.wall.half = {v[2] * .5, v[3] * .5};
            cfg.wall.p = Vec{v[0], v[1]} + cfg.wall.half;
            cfg.wall.restitution = v[4];
        }
        cfg.frame.reset();
    }
    else if (op == L"cell" && args.size() == 3)
    {
        wchar_t *end = nullptr;
        double h = std::wcstod(args[2].c_str(), &end);
        if (*end || !(h > 0 && std::isfinite(h)))
        {
            status = L"Use a positive cell width";
            return false;
        }
        cfg.width = h;
    }
    else if (op != L"status")
    {
        status = L"fuzzball on | off | demo | debug on/off | cell N | wall | status";
        return false;
    }
    if (op != L"status")
    {
        enabled.store(cfg.group >= 0);
        ++g_fuzzRevision.scene;
        g_rendererStateDirty = true;
    }
    status = std::wstring(L"Fuzzball ") +
             (cfg.group == g_activeObjectGroupIndex && eligible() ? L"on" : L"off") +
             (cfg.debug ? L"  debug" : L"") + L"  cell " + std::to_wstring(cfg.width);
    return true;
}

bool tick(double ms, bool stepping)
{
    if (!enabled.load())
        return false;
    auto vp = CurrentGameViewport();
    Settings cfg;
    decltype(g_fuzzRevision) revision;
    auto frame = std::make_shared<Frame>();
    auto &input = frame->input;
    input.reserve(BGE_OBJECT_SLOT_COUNT + 1);
    const auto edge = BgeCurrentEdgePolicy();
    bool running;
    {
        std::lock_guard<std::mutex> lock(ballConfigMutex);
        if (settings.group != g_activeObjectGroupIndex || !eligible())
            return false;
        running = g_ballAnimationRunning;
        cfg = settings;
        revision = g_fuzzRevision;
        frame->selected = g_selectedObjectSlot;
        for (unsigned i = 0; i < g_objectSlots.size(); ++i)
        {
            auto &s = g_objectSlots[i];
            if (!s.visible || s.isDeleted)
                continue;
            if (!(s.radius > 0 && std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.radius) &&
                  std::isfinite(s.velocityX) && std::isfinite(s.velocityY)))
                return true;
            input.push_back(
                {handle(i, revision.generation[i]), {s.x, s.y}, {s.velocityX, s.velocityY}, s.radius});
        }
    }
    if (cfg.wall.half.x > 0)
        input.push_back(cfg.wall);
    const double dt = (running || stepping) ? ms * .001 * (cfg.demo ? .01 : 1.) : 0.;
    frame->seconds = dt;
    frame->width = cfg.width;
    frame->debug = cfg.debug;
    RECT client{};
    GetClientRect(g_hWnd, &client);
    frame->viewport = {double((std::max)(1L, client.right)), vp.height};
    Config options{cfg.width, 2, cfg.demo ? Mode::Hybrid : Mode::Auto};
    thread_local Scratch scratch;
    Result result;
    if (dt > 0)
        result = simulate(input, dt, options, scratch);
    if (cfg.debug)
    {
        Stats stats;
        scratch.build(input, dt, {cfg.width, 2, Mode::Hybrid}, stats);
        scratch.query(input, stats);
        scratch.each(input, [&](Pair p) { frame->pairs.push_back(p); });
        frame->hits = result.events;
        if (frame->hits.empty() && cfg.frame)
            frame->hits = cfg.frame->hits;
    }
    {
        std::lock_guard<std::mutex> lock(ballConfigMutex);
        if (!g_fuzzRevision.accepts(revision, shouldRun.load()) || cfg.group != g_activeObjectGroupIndex ||
            !eligible() || running != g_ballAnimationRunning || edge != BgeCurrentEdgePolicy())
            return true;
        for (auto &b : input)
            if (b.id != wallId)
            {
                auto &s = g_objectSlots[unsigned(b.id)];
                if (!s.visible || s.isDeleted || s.x != b.p.x || s.y != b.p.y || s.radius != b.radius ||
                    s.velocityX != b.v.x || s.velocityY != b.v.y)
                    return true;
            }
        settings.frame = frame;
        if (dt > 0)
        {
            for (auto &b : result.bodies)
                if (b.id != wallId)
                {
                    auto &s = g_objectSlots[unsigned(b.id)];
                    s.x = float(b.p.x);
                    s.y = float(b.p.y);
                    s.velocityX = float(b.v.x);
                    s.velocityY = float(b.v.y);
                    BgeApplyEdgePolicy(s,
                                       {s.radius, (std::max)(s.radius, vp.width - s.radius),
                                        vp.playTop + s.radius,
                                        (std::max)(vp.playTop + s.radius, vp.height - s.radius)},
                                       edge);
                }
            BgeUpdateCollisionFlags(g_objectSlots);
            RefreshSelectedObjectGlobalsLocked();
            PersistActiveObjectGroupLocked();
        }
    }
    if (cfg.debug && result.stats.responses)
        LogRendererMessage("[bge.physics.fuzzball] contacts=" + std::to_string(result.events.size()) +
                           " responses=" + std::to_string(result.stats.responses) +
                           " renderer=" + RendererApiName());
    return true;
}

// consumer: bge.physics.fuzzball.index
inline void draw(std::vector<BgeColorVertex> &vertices)
{
    if (!enabled.load())
        return;
    std::shared_ptr<const Frame> view;
    {
        std::lock_guard<std::mutex> lock(ballConfigMutex);
        if (settings.group != g_activeObjectGroupIndex || !eligible())
            return;
        view = settings.frame;
    }
    if (!view)
        return;
    auto &f = *view;
    auto line = [&](Vec a, Vec b, Vec c, double width = 1.) {
        if (vertices.size() + 6 > 8192)
            return;
        Vec v = b - a;
        if (length(v) == 0)
            return;
        Vec n = Vec{-v.y, v.x} * (width * .5 / length(v));
        for (Vec p : {a + n, b + n, b - n, b - n, a - n, a + n})
            vertices.push_back({float(2 * p.x / f.viewport.x - 1), float(1 - 2 * p.y / f.viewport.y),
                                float(c.x), float(c.y), float(c.z), 1});
    };
    auto rect = [&](Vec a, Vec b, Vec c) {
        Vec x{b.x, a.y}, y{a.x, b.y};
        line(a, x, c);
        line(x, b, c);
        line(b, y, c);
        line(y, a, c);
    };
    for (auto &b : f.input)
        if (b.id == wallId)
            line(b.p - Vec{0, b.half.y}, b.p + Vec{0, b.half.y}, {.85, .91, 1}, 2 * b.half.x);
    if (!f.debug)
        return;
    for (auto &hit : f.hits)
    {
        Vec c{1, .24, .32}, p = hit.point;
        line(p, p + hit.normal * 54, c, 4);
        rect(p - Vec{5, 5}, p + Vec{5, 5}, c);
    }
    for (auto &a : f.input)
    {
        if (unsigned(a.id) == f.selected)
        {
            Vec x{85, 0}, y{0, 85};
            line(a.p - x, a.p + x, {.95, .36, .4}, 2);
            line(a.p - y, a.p + y, {.23, .9, .64}, 2);
            for (auto &b : f.input)
                if (b.id != a.id)
                {
                    Vec d = b.p - a.p;
                    auto tint = neighborhood({d.x, -d.y}, length(f.viewport));
                    line(a.p, b.p, tint.rgb * tint.weight, 2);
                }
        }
        if (length(a.v))
        {
            Vec u = a.v * (1 / length(a.v)), p = a.p + u * 84, n{-u.y, u.x}, c{1, .94, .56};
            line(a.p, p, c, 3);
            line(p, p - u * 12 + n * 6, c, 3);
            line(p, p - u * 12 - n * 6, c, 3);
        }
        auto bounds = sweep(a, f.seconds, 2);
        rect(bounds.lo, bounds.hi, {.28, .81, .92});
    }
    for (auto p : f.pairs)
        line(f.input[p.first].p, f.input[p.second].p, {1, .84, .66});
    size_t budget = 270;
    for (auto &a : f.input)
    {
        Cell l, h;
        if (cells(sweep(a, f.seconds, 2), f.width, l, h, budget))
            visit(l, h, [&](Cell c) {
                Vec v{c.x * f.width, c.y * f.width};
                rect(v, v + Vec{f.width, f.width}, {.15, .34, .44});
            });
    }
}
void caption(std::vector<BgeSceneOverlayText> &overlays, const BgeGameViewport &vp)
{
    if (!enabled.load())
        return;
    std::lock_guard<std::mutex> lock(ballConfigMutex);
    if (!settings.debug || settings.group != g_activeObjectGroupIndex || !eligible())
        return;
    overlays.push_back(
        {settings.demo ? L"FUZZBALL   /   SLOW MOTION" : L"FUZZBALL", 18, vp.playTop + 15, 2, .62f, .87f, 1});
    if (vp.width > 720)
    {
        overlays.push_back({L"SWEEP", vp.width - 326, vp.playTop + 15, 2, .28f, .81f, .92f});
        overlays.push_back({L"VELOCITY", vp.width - 237, vp.playTop + 15, 2, 1, .94f, .56f});
        overlays.push_back({L"CONTACT", vp.width - 109, vp.playTop + 15, 2, 1, .32f, .4f});
    }
}
} // namespace FuzzHost
