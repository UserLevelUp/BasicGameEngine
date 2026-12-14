// trigger: bge.studio.kinematics.rig
#include "BgeKinematics.h"
#include <iostream>
#include <cassert>
using namespace bge::kinematics;
namespace foot = bge::footfall;
static bool close(Vec a, Vec b) {
    return length(a - b) < 1e-7;
}
int main() {
    Clip clip;
    Route route{true, 2, 0, 1, 0, 0, 0, 1};
    assert(close(route.root(25), {0, 0, 5000}));
    assert(close(route.world(25, {100, 5, 0}), {0, 5, 5100}));
    bge::fuzz::Scratch scratch, brute;
    auto floor = foot::terrain(foot::Scene::Split);
    foot::History history;
    Frame last;
    bool heel = false, toe = false;
    for (int i = 0; i < frames; ++i) {
        clip.frame = i;
        auto frame = evaluate(clip, route, scratch, i ? &last : nullptr);
        const auto& leg = frame.leg;
        assert(!leg.limited && leg.pads == foot::step[i]);
        auto expected =
            foot::sense(foot::step[i ? i - 1 : 0], foot::step[i], floor, history, brute, bge::fuzz::Mode::Brute);
        history = expected.history;
        assert(frame.contact.sample.depth == expected.sample.depth);
        assert(frame.contact.history.dwell == history.dwell);
        assert(frame.contact.history.plate.pressed == history.plate.pressed);
        heel |= frame.contact.sample.heel > 0;
        toe |= frame.contact.sample.plate > 0;
        if (i % 5 == 0) {
            auto seek = evaluate(clip, route, scratch);
            assert(seek.contact.history.dwell == history.dwell &&
                   seek.contact.sample.depth == expected.sample.depth);
        }
        last = frame;
    }
    assert(heel && toe);
    for (int k = 0; k <= 140; k += 10)
        for (int a = -45; a <= 75; a += 15)
            for (int t = -45; t <= 45; t += 15) {
                auto fk = solve(10, {Mode::FK, {double(a), double(k), double(t)}});
                auto ik = solve(10, {Mode::IK, fk.ankle});
                assert(!ik.limited && close(fk.ankle, ik.ankle));
                // When the target is exactly horizontal the bend plane is ambiguous.
                if (std::abs(fk.ankle.y - fk.hip.y) > 1e-7)
                    assert(close(fk.knee, ik.knee));
                assert(std::abs(length(ik.hip - ik.knee) - bone) < 1e-8 &&
                       std::abs(length(ik.knee - ik.ankle) - bone) < 1e-8);
            }
    auto extreme = solve(10, {Mode::IK, {2000, -300, 500}});
    assert(extreme.limited && valid({Mode::FK, extreme.angles}));
    assert(solve(10, {Mode::IK, extreme.hip}).limited);
    assert(!valid({Mode::FK, {0, 146, 0}}) && !valid({Mode::IK, {NAN, 1, 0}}));
    for (auto v : {View::Side, View::Top, View::Front, View::Orbit}) {
        Camera camera{v};
        camera.fit(420, 320, false);
        auto p = camera.project(extreme.ankle);
        assert(close(camera.drag(p, extreme.ankle), extreme.ankle));
        auto move = camera.drag(p + Vec{10, 16, 0}, extreme.ankle);
        assert(close(camera.project(move), p + Vec{10, 16, 0}));
        assert(std::abs(dot(move - extreme.ankle, camera.toward)) < 1e-7);
    }
    clip.frame = 24;
    auto before = evaluate(clip, route, scratch);
    clip.poses[24] = {Mode::IK, {32, 190, -20}};
    auto after = evaluate(clip, route, scratch);
    assert(before.contact.sample.supported && !after.contact.sample.supported);
    assert(after.root == before.root && after.worldAnkle != before.worldAnkle);
    std::cout << "Passed 51 reference poses, 945 FK/IK round trips, limits, 4 cameras, seek and contact edits\n";
}
