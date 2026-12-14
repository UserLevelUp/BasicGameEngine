#pragma once
// defines: bge.studio.kinematics.rig
// consumer: bge.physics.fuzzball.footfall.samples
#include "BgeFootfall.h"
#include <cmath>
#include <numbers>

namespace bge::kinematics {
using fuzz::dot;
using fuzz::length;
using fuzz::Vec;
constexpr int frames = int(std::size(footfall::step));
constexpr double rad = std::numbers::pi / 180., bone = 430.;
constexpr double low[]{-60, 0, -50}, high[]{115, 145, 50};

// Normalized map coordinates. Positive map Y runs down the page into world Z.
struct Route {
    bool mapped = false;
    unsigned generation = 0, edge = 0, total = 0;
    float x0 = .18f, z0 = .5f, x1 = .82f, z1 = .5f;
    bool operator==(const Route&) const = default;
    Vec root(int frame) const {
        const double t = double(frame) / (frames - 1);
        return Vec{x0 + (x1 - x0) * t, 0, z0 + (z1 - z0) * t} * 10000.;
    }
    Vec world(int frame, Vec relative) const {
        const double yaw = std::atan2(double(z1) - z0, double(x1) - x0);
        const double c = std::cos(yaw), s = std::sin(yaw);
        return root(frame) + Vec{c * relative.x - s * relative.z, relative.y, s * relative.x + c * relative.z};
    }
};
enum class Mode { Recorded, IK, FK };
struct Edit {
    Mode mode = Mode::Recorded;
    Vec value{};
};
struct Clip {
    std::array<Edit, frames> poses{};
    int frame = 10;
    bool playing = false;
};
struct Leg {
    Vec hip, knee, ankle, angles, target;
    bool limited = false;
    footfall::Pose pads;
};

inline bool valid(Edit edit) {
    for (int i = 0; i < 3; ++i) {
        double v = edit.value[i];
        if (!std::isfinite(v) || std::abs(v) > 2000.)
            return false;
        if (edit.mode == Mode::FK && (v < low[i] || v > high[i]))
            return false;
    }
    return true;
}

// Flexion in a plane whose down axis can tilt laterally. The positive knee
// branch bends forward. At the hip singularity keep a deterministic direction.
inline Leg solve(int i, Edit edit) {
    Leg l{};
    l.hip = {-40. + 200. * i / (frames - 1), 836., 0};
    const auto& recorded = footfall::step[i];
    const Vec ankle = (recorded[0] + recorded[1]) * .5 + Vec{18, 62, 0};
    l.target = edit.mode == Mode::IK ? edit.value : ankle;
    auto a = edit.value;
    if (edit.mode != Mode::FK) {
        const Vec d = l.target - l.hip;
        const double reach = std::clamp(length(d) / (2 * bone), 0., 1.);
        const double bend = reach > 1. - 1e-14 ? 0. : std::acos(reach) / rad;
        const double sign = d.y > 0 ? -1. : 1.;
        const double down = sign * std::hypot(d.y, d.z);
        a = {std::atan2(d.x, down) / rad + bend, 2 * bend,
             std::abs(down) < 1e-9 ? 0. : std::atan2(sign * d.z, -sign * d.y) / rad};
        for (int k = 0; k < 3; ++k)
            a[k] = std::clamp(a[k], low[k], high[k]);
    }
    l.angles = a;
    auto segment = [&](double angle) {
        double drop = bone * std::cos(angle * rad);
        return Vec{bone * std::sin(angle * rad), -drop * std::cos(a.z * rad), drop * std::sin(a.z * rad)};
    };
    l.knee = l.hip + segment(a.x);
    l.ankle = l.knee + segment(a.x - a.y);
    if (edit.mode == Mode::FK)
        l.target = l.ankle;
    l.limited = length(l.target - l.ankle) > 1e-6;
    // Preserve the source contact samples exactly when the rig is unedited.
    l.pads = recorded;
    if (edit.mode != Mode::Recorded)
        for (auto& p : l.pads)
            p = p + (l.ankle - ankle);
    return l;
}

struct Frame {
    int index = 0;
    Leg leg;
    footfall::Output contact;
    Route route;
    Vec root, worldAnkle;
};

// Seeking replays the contact history from frame zero. Consecutive frames
// reuse the previous sample only for an unchanged clip and route.
inline Frame evaluate(const Clip& clip, Route route, fuzz::Scratch& scratch, const Frame* previous = nullptr) {
    static const auto floor = footfall::terrain(footfall::Scene::Split);
    Frame f{};
    f.index = clip.frame;
    f.route = route;
    f.root = route.root(f.index);
    int start = 0;
    footfall::Pose from = solve(0, clip.poses[0]).pads;
    if (previous && previous->index + 1 == f.index && previous->route == route) {
        start = f.index;
        f.contact.history = previous->contact.history;
        from = previous->leg.pads;
    }
    for (int i = start; i <= f.index; ++i) {
        f.leg = solve(i, clip.poses[i]);
        f.contact = footfall::sense(from, f.leg.pads, floor, f.contact.history, scratch);
        from = f.leg.pads;
    }
    f.worldAnkle = route.world(f.index, f.leg.ankle - Vec{f.leg.hip.x, 0, 0});
    return f;
}

enum class View { Orbit, Side, Front, Top };
struct Camera {
    View view = View::Orbit;
    double yaw = -32, pitch = 18;
    Vec center{90, 406, 0};
    double scale = 1;
    Vec right, up, toward;
    double distance = 0;
    void fit(double width, double height, bool detail) {
        double y = (view == View::Orbit ? yaw : view == View::Front ? -90. : 0.) * rad;
        double p = (view == View::Orbit ? pitch : view == View::Top ? 90. : 0.) * rad;
        right = {std::cos(y), 0, -std::sin(y)};
        up = {-std::sin(y) * std::sin(p), std::cos(p), -std::cos(y) * std::sin(p)};
        toward = {std::sin(y) * std::cos(p), std::sin(p), std::cos(y) * std::cos(p)};
        distance = view == View::Orbit ? 2400. : 0;
        center = {100, detail ? 98. : 410., 0};
        scale = (std::min)(width / (detail ? 470. : 720.), height / (detail ? 420. : 1080.));
    }
    // Relative to the center of the viewport, positive screen Y down.
    Vec project(Vec point) const {
        const auto d = point - center;
        double depth = dot(d, toward);
        double k = scale * (distance ? distance / (distance - depth) : 1.);
        return {k * dot(d, right), -k * dot(d, up), depth};
    }
    // Intersect a view ray with the plane through the grabbed ankle.
    // Lock Z in Side, X in Front, Y in Top and view depth in Orbit.
    Vec drag(Vec screen, Vec anchor) const {
        double k = (distance ? 1. - dot(anchor - center, toward) / distance : 1.) / scale;
        return center + right * (screen.x * k) - up * (screen.y * k) + toward * dot(anchor - center, toward);
    }
};
} // namespace bge::kinematics
