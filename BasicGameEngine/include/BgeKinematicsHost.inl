// defines: bge.studio.kinematics.owner
// consumer: bge.studio.kinematics.rig
#include "BgeKinematics.h"
#include <charconv>
namespace KinHost {
using namespace bge::kinematics;
using Result = OpNode::Result;
using Args = OpNode::Arguments;
using Version = std::uint64_t;
struct Snapshot {
    Clip clip;
    Route route;
    Version actor = 0, revision = 0;
    std::shared_ptr<const Frame> frame;
    std::string id() const { return std::to_string(g_currentPid) + "." + std::to_string(actor); }
};
static Snapshot live;
static std::atomic_bool opened = false, clearMarker = false;

static Route ReadLocked(unsigned index) {
    BgeMapEdgeV1 edge{};
    auto read = g_readMapEdge.load();
    if (g_activeGameModule != BgeActiveGameModule::Inti || !read || !read(index, &edge))
        return {};
    return {true, edge.generation, index, edge.count, edge.x0, edge.y0, edge.x1, edge.y1};
}
static void RefreshLocked() {
    auto route = ReadLocked(live.route.edge);
    if (!route.mapped && live.route.edge)
        route = ReadLocked(0);
    if (route == live.route)
        return;
    if (live.route.mapped)
        clearMarker = true;
    live.route = route;
    ++live.actor;
    ++live.revision;
    live.clip.playing = false;
    live.frame.reset();
}
static Snapshot Read() {
    std::lock_guard<std::mutex> lock(ballConfigMutex);
    if (opened)
        RefreshLocked();
    return live;
}
static void SetOpen(bool value) {
    std::lock_guard<std::mutex> lock(ballConfigMutex);
    if (value == opened)
        return;
    if (!value && live.route.mapped)
        clearMarker = true;
    live.clip.playing = false;
    ++live.actor;
    ++live.revision;
    live.frame.reset();
    opened = value;
    if (value)
        RefreshLocked();
}

// Only the game-loop thread advances playback. Seek and editing invalidate
// the published frame. No UI handles, rendering or solver calls under lock.
static bool Tick(double ms) {
    bool dirty = clearMarker.load() && clearMarker.exchange(false);
    if (!opened)
        return dirty;
    thread_local bge::fuzz::Scratch scratch;
    thread_local double elapsed = 0;
    Snapshot request;
    {
        std::lock_guard<std::mutex> lock(ballConfigMutex);
        if (!opened)
            return dirty;
        RefreshLocked();
        if (!live.frame || !live.clip.playing)
            elapsed = 0;
        if (live.frame) {
            if (!live.clip.playing)
                return dirty;
            elapsed += (std::min)(ms, 192.);
            if (elapsed < 96.)
                return dirty;
            elapsed -= 96.;
        }
        request = live;
    }
    if (request.frame) {
        request.clip.frame = (request.clip.frame + 1) % frames;
    }
    auto next = std::make_shared<Frame>(evaluate(request.clip, request.route, scratch, request.frame.get()));
    {
        std::lock_guard<std::mutex> lock(ballConfigMutex);
        if (!opened || request.revision != live.revision || request.route != ReadLocked(request.route.edge))
            return dirty;
        live.clip.frame = next->index;
        ++live.revision;
        live.frame = std::move(next);
    }
    return dirty || request.route.mapped;
}

static void Overlay(std::vector<BgeColorVertex>& out) {
    if (!opened)
        return;
    auto state = Read();
    if (!state.frame || !state.route.mapped)
        return;
    auto vp = CurrentGameViewport();
    auto p = state.frame->root;
    double x = vp.width * p.x / 10000., y = vp.playTop + vp.playHeight * p.z / 10000.;
    auto vertex = [&](double u, double v, float r, float g, float b) {
        out.push_back({float(2 * (x + u) / vp.width - 1), float(1 - 2 * (y + v) / vp.height), r, g, b, 1});
    };
    // A cyan diamond outside the usual checkpoint radius. This only
    // modifies the local upload. It never enters the module's geometry.
    for (int i = 0; i < 4; ++i) {
        double a = i * 90 * rad, c = std::cos(a), s = std::sin(a);
        auto point = [&](double u, double v) { vertex(u * c - v * s, u * s + v * c, .06f, .94f, .96f); };
        point(25, 0);
        point(0, 25);
        point(20, 0);
        point(20, 0);
        point(0, 25);
        point(0, 20);
    }
}

template <class T> static bool Number(const std::string& word, T& value) {
    auto end = word.data() + word.size();
    auto parsed = std::from_chars(word.data(), end, value);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}
static std::string Triple(Vec v) {
    std::ostringstream text;
    text << "[" << v.x << "," << v.y << "," << v.z << "]";
    return text.str();
}
static Result Inspect(const Args& args) {
    if (!args.empty() || !opened)
        return {false, "Open 3D Kinematics first"};
    auto s = Read();
    std::ostringstream out;
    out << R"({"actor":")" << s.id() << R"(","rev":)" << s.revision << R"(,"frame":)" << s.clip.frame + 1
        << R"(,"playing":)" << std::boolalpha << s.clip.playing << R"(,"edge":)"
        << (s.route.mapped ? s.route.edge + 1 : 0) << R"(,"ready":)" << bool(s.frame);
    if (s.frame) {
        const auto& f = *s.frame;
        out << R"(,"root":)" << Triple(f.root) << R"(,"ankle":)" << Triple(f.leg.ankle) << R"(,"worldAnkle":)"
            << Triple(f.worldAnkle) << R"(,"angles":)" << Triple(f.leg.angles) << R"(,"limited":)" << f.leg.limited
            << R"(,"depth":[)";
        for (unsigned i = 0; i < bge::footfall::count; ++i)
            out << (i ? "," : "") << f.contact.sample.depth[i];
        out << "]";
    }
    return {true, out.str() + "}"};
}
static Result EditPose(const Args& args) {
    if (args.size() != 3 && args.size() != 6)
        return {false, "pose <actor> <rev> reset | ik X Y Z | fk hip knee tilt"};
    Edit e;
    if (args.size() == 6 && (args[2] == "fk" || args[2] == "ik")) {
        e.mode = args[2] == "ik" ? Mode::IK : Mode::FK;
        for (int i = 0; i < 3; ++i)
            if (!Number(args[3 + i], e.value[i]))
                return {false, "Invalid coordinate"};
        if (!valid(e))
            return {false, "IK range +/-2000 mm. Hip -60..115, knee 0..145, tilt -50..50 degrees."};
    } else if (args.size() != 3 || args[2] != "reset")
        return {false, "Invalid pose command"};
    auto s = Read();
    if (!opened || !s.frame || args[0] != s.id() || args[1] != std::to_string(s.revision) || s.clip.playing)
        return {false, "Pose changed or playing. Pause and inspect again."};
    std::lock_guard<std::mutex> lock(ballConfigMutex);
    if (!opened || s.revision != live.revision || s.route != ReadLocked(s.route.edge))
        return {false, "Route or frame changed. Inspect again."};
    live.clip.poses[s.clip.frame] = e;
    ++live.revision;
    live.frame.reset();
    return {true, "Pose updated"};
}
static Result Transport(const Args& args) {
    if (args.empty() || args.size() > 2)
        return {false, "Use play, pause, step, seek N or edge N"};
    int n = 0;
    if (args.size() == 2 && (!Number(args[1], n) || n < 1))
        return {false, "Use a positive index"};
    std::lock_guard<std::mutex> lock(ballConfigMutex);
    if (!opened)
        return {false, "Open 3D Kinematics first"};
    RefreshLocked();
    auto& c = live.clip;
    if (args[0] == "seek" && n && n <= frames)
        c.frame = n - 1;
    else if (args[0] == "step" && !n)
        c.frame = (c.frame + 1) % frames;
    else if (args[0] == "edge" && n && unsigned(n) <= live.route.total) {
        live.route = ReadLocked(n - 1);
        ++live.actor;
    } else if (!n && (args[0] == "play" || args[0] == "pause")) {
        c.playing = args[0] == "play";
        ++live.revision;
        return {true, c.playing ? "Playing" : "Paused"};
    } else
        return {false, "Invalid transport command, frame or path"};
    c.playing = false;
    live.frame.reset();
    ++live.revision;
    return {true, "Preview updated"};
}
} // namespace KinHost
