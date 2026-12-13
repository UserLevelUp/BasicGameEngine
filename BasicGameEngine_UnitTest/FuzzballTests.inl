// trigger: bge.physics.fuzzball.regression
#include "../BasicGameEngine/include/BgeFuzzball.h"
#include "../BasicGameEngine/include/BgeScenePrimitives.h"
#include <future>
#include <mutex>
#include <random>

namespace FuzzballTests
{
using namespace bge::fuzz;
using Microsoft::VisualStudio::CppUnitTestFramework::Assert;
static void closeEnough(double expected, double actual)
{
    Assert::AreEqual(expected, actual, 1e-7);
}
TEST_CLASS(Continuous)
{
  public:
    TEST_METHOD(MarbleAndThinWall)
    {
        for (int dim : {2, 3})
        {
            Body ball{1, {-35, -10, 5}, {3000, 1000}, 5};
            Body wall{2, {1, 0, 8}, {}, 0, {1, 21, 8}, 0, .8};
            Contact h;
            Assert::IsFalse(impact(ball, wall, 0, dim, h));
            auto unchecked = ball;
            unchecked.p = ball.p + ball.v * .020;
            Assert::IsFalse(impact(unchecked, wall, 0, dim, h));
            for (Mode mode : {Mode::Brute, Mode::HashGrid, Mode::Hybrid, Mode::Kd})
            {
                Scratch scratch;
                auto r = simulate({wall, ball}, .020, {4, dim, mode}, scratch);
                Assert::IsTrue(r.stats.responses == 1 && r.events.size() == 1 && !r.unconsumed);
                closeEnough(.010, r.events[0].time);
                closeEnough(0, r.events[0].point.x);
                closeEnough(-5, ball.p.x + ball.v.x * r.events[0].time);
                closeEnough(0, ball.p.y + ball.v.y * r.events[0].time);
                auto &a = r.bodies[0];
                closeEnough(-29, a.p.x);
                closeEnough(10, a.p.y);
                closeEnough(-2400, a.v.x);
                closeEnough(1000, a.v.y);
                if (dim == 3)
                    closeEnough(5, a.p.z);
            }
        } // namespace FuzzballTests
    }
    TEST_METHOD(RoundedCornersAndTangency)
    {
        Body a{1, {-35, 26, 5}, {1, 0}, 5}, b{2, {1, 0, 8}, {}, 0, {1, 21, 8}, 0};
        Contact h;
        Assert::IsTrue(impact(a, b, 60, 3, h));
        closeEnough(35, h.time);
        a.p.y = 24;
        Assert::IsTrue(impact(b, a, 60, 3, h));
        closeEnough(31, h.time);
        a.p.z = 19;
        Assert::IsTrue(impact(a, b, 60, 3, h));
        closeEnough(35 - std::sqrt(7.), h.time);
        a.p = {-35, 25, 20};
        Assert::IsFalse(impact(a, b, 60, 3, h));
        a.p = {-35, 0, 25};
        Assert::IsFalse(impact(a, b, 60, 3, h));
        a.p = {-35, 26.01};
        Assert::IsFalse(impact(a, b, 60, 2, h));
    }
    TEST_METHOD(MoversSensorsAndBoxes)
    {
        Body a{1, {-100, 0}, {2000, 0}}, b{2, {100, 0}, {-2000, 0}};
        Scratch scratch;
        Config cfg{10, 2, Mode::HashGrid};
        auto r = simulate({a, b}, .1, cfg, scratch);
        Assert::IsTrue(r.stats.duplicates > 0 && r.stats.responses == 1);
        closeEnough(-2000, r.bodies[0].v.x);
        b.solid = false;
        r = simulate({a, b}, .1, cfg, scratch);
        Assert::IsTrue(r.events.size() == 1 && !r.stats.responses);
        closeEnough(100, r.bodies[0].p.x);
        b.solid = true;
        a.radius = b.radius = 0;
        a.half = b.half = {1, 3, 4};
        b.restitution = 0;
        r = simulate({a, b}, .1, cfg, scratch);
        closeEnough(0, r.bodies[0].v.x);
        closeEnough(-1, r.bodies[0].p.x);
        a.half = {500000, 1};
        r = simulate({a, b}, .01, cfg, scratch);
        Assert::IsTrue(r.stats.fallbacks && !r.events.empty());
    }
    TEST_METHOD(RestingOverlapAndRepeatedHits)
    {
        Scratch scratch;
        Body a{1, {}, {}}, b{2, {2, 0}, {}};
        auto r = simulate({a, b}, .1, {}, scratch);
        Assert::IsTrue(!r.stats.responses && !r.unconsumed && r.events.size() == 1);
        b.p = {};
        r = simulate({b, a}, .1, {}, scratch);
        closeEnough(2, length(r.bodies[1].p - r.bodies[0].p));
        a.v = {10, 0};
        Body left{2, {-3, 0}, {}, 0, {1, 10}, 0}, right{3, {3, 0}, {}, 0, {1, 10}, 0};
        r = simulate({left, a, right}, .55, {}, scratch);
        Assert::IsTrue(r.stats.responses == 3 && r.events.size() == 3);
        closeEnough(.5, r.bodies[0].p.x);
        r = simulate({left, a, right}, .55, {1, 2, Mode::Hybrid, 1}, scratch);
        Assert::IsTrue(r.unconsumed > 0);
        closeEnough(1, r.bodies[0].p.x);
        Body floorBox{4, {0, 3}, {}, 0, {10, 1}, 0};
        a.v = {10, 10};
        r = simulate({a, right, floorBox}, .15, {}, scratch);
        Assert::IsTrue(r.stats.responses == 2);
        closeEnough(-10, r.bodies[0].v.x);
        closeEnough(-10, r.bodies[0].v.y);
    }
    TEST_METHOD(SignedCellsCacheAndColor)
    {
        Cell l, h;
        size_t budget = 100;
        Assert::IsTrue(cells({{-10, -.01}, {10, 0}}, 10, l, h, budget));
        Assert::IsTrue(l == Cell{-1, -1, 0} && h == Cell{1, 0, 0});
        Scratch s;
        Body a{1, {}, {}}, b{2, {1, 0}, {}};
        Config cfg{1, 2, Mode::Hybrid};
        auto r = simulate({a, b}, 0, cfg, s);
        Assert::IsTrue(r.stats.rebuilds == 1);
        Assert::IsTrue(!simulate({a, b}, 0, cfg, s).stats.rebuilds);
        b.p.x = 50;
        Assert::IsTrue(simulate({a, b}, 0, cfg, s).stats.rebuilds == 1);
        auto i = neighborhood({3, 4}, 10), iii = neighborhood({-3, -4}, 10);
        closeEnough(.5, i.weight);
        closeEnough(i.weight, iii.weight);
        Assert::IsTrue(i.rgb.y == 1 && iii.rgb.z == 1 && neighborhood({-1, 2}, 8).rgb.z == 1 &&
                       neighborhood({1, -2}, 8).rgb.x == 1);
        auto neutral = neighborhood({0, 0, 2}, 4);
        closeEnough(neutral.rgb.x, neutral.rgb.z);
    }
    TEST_METHOD(IsolationAndWrapSeam)
    {
        Scratch s;
        Body a{1, {98, 1}, {50, 0}}, b{2, {50, 1}, {}};
        auto r = simulate({a, b}, .1, {}, s);
        BgeObjectSlotState slot, other;
        slot.visible = other.visible = true;
        slot.x = float(r.bodies[0].p.x);
        slot.y = 1;
        slot.velocityX = 50;
        BgeApplyEdgePolicy(slot, {0, 100, 0, 100}, BgeEdgePolicy::Wrap);
        closeEnough(3, slot.x);
        Assert::IsTrue(r.events.empty());
        slot.x = 103;
        BgeApplyEdgePolicy(slot, {0, 100, 0, 100}, BgeEdgePolicy::Clamp);
        closeEnough(100, slot.x);
        closeEnough(50, slot.velocityX);
        slot.x = 103;
        BgeApplyEdgePolicy(slot, {0, 100, 0, 100}, BgeEdgePolicy::Bounce);
        closeEnough(-50, slot.velocityX);
        other = slot;
        other.isDeleted = true;
        Assert::IsFalse(BgeObjectSlotsOverlap(slot, other));
        other.isDeleted = false;
        other.visible = false;
        Assert::IsFalse(BgeObjectSlotsOverlap(slot, other));
        b.p = a.p;
        b.group = 1;
        Assert::IsTrue(simulate({a, b}, 1, {}, s).events.empty());
        b.group = 0;
        b.mask = 0;
        Assert::IsTrue(simulate({a, b}, 1, {}, s).events.empty());
        b.mask = ~0u;
        b.enabled = false;
        Assert::IsTrue(simulate({a, b}, 1, {}, s).events.empty());
    }
    TEST_METHOD(ParallelNarrowPhaseMatchesOwner)
    {
        std::vector<Body> bodies;
        for (unsigned i = 0; i < 72; ++i)
        {
            Body a{i, {1. + i * .3, 3}, {}, 1};
            a.solid = false;
            bodies.push_back(a);
        }
        Scratch s;
        auto serial = simulate(bodies, .016, {32, 2, Mode::HashGrid}, s);
        auto parallel = simulate(bodies, .016, {32, 2, Mode::HashGrid, 64, 4}, s);
        Assert::IsTrue(serial.stats.candidates > 2048 && serial.events.size() == parallel.events.size());
        for (size_t i = 0; i < serial.events.size(); ++i)
        {
            Assert::IsTrue(serial.events[i].a == parallel.events[i].a &&
                           serial.events[i].b == parallel.events[i].b);
            closeEnough(serial.events[i].time, parallel.events[i].time);
        }
    }
    TEST_METHOD(ConcurrentEditReuseAndShutdown)
    {
        std::mutex lock;
        Revision<10> live;
        auto snapshot = live;
        std::promise<void> release;
        auto worker = std::async(std::launch::async, [&, snapshot] {
            Scratch s;
            auto r = simulate({Body{handle(1, snapshot.generation[1]), {}, {1, 0}}}, 1, {}, s);
            release.get_future().wait();
            std::lock_guard<std::mutex> guard(lock);
            return live.accepts(snapshot, true) && r.bodies[0].p.x == 1;
        });
        {
            std::lock_guard<std::mutex> guard(lock);
            live.replace(1);
            live.replace(1);
        }
        release.set_value();
        Assert::IsFalse(worker.get());
        Assert::IsFalse(live.accepts(live, false));
        snapshot = live;
        ++live.scene;
        Assert::IsFalse(live.accepts(snapshot, true));
    }
    TEST_METHOD(SeededExactAgreementAndReplay)
    {
        std::mt19937 gen(1873);
        auto rnd = [&] { return int(gen() % 101) - 50.; };
        for (int dim : {2, 3})
            for (int scene = 0; scene < 60; ++scene)
            {
                std::vector<Body> v;
                for (unsigned i = 0; i < 40; ++i)
                {
                    Body a{i, {rnd(), rnd(), rnd()}, {rnd(), rnd(), rnd()}, 1. + i % 6};
                    if (i % 4 == 0)
                    {
                        a.radius = 0;
                        a.half = {2, 6, 3};
                    }
                    if (i % 3 == 0)
                        a.v = {};
                    v.push_back(a);
                }
                Scratch ref, s;
                Stats stats;
                ref.build(v, .2, {8, dim, Mode::Brute}, stats);
                ref.exact(v, .2, dim, stats);
                for (auto mode : {Mode::HashGrid, Mode::Hybrid, Mode::Kd})
                {
                    Config cfg{8, dim, mode};
                    s.build(v, .2, cfg, stats);
                    s.query(v, stats);
                    s.exact(v, .2, dim, stats);
                    Assert::IsTrue(ref.hits.size() == s.hits.size());
                    for (size_t i = 0; i < s.hits.size(); ++i)
                    {
                        Assert::IsTrue(ref.hits[i].pair == s.hits[i].pair);
                        closeEnough(ref.hits[i].hit.time, s.hits[i].hit.time);
                    }
                }
                if (scene % 10)
                    continue;
                auto a = simulate(v, .02, {8, dim, Mode::Brute}, ref);
                std::reverse(v.begin(), v.end());
                auto b = simulate(v, .02, {8, dim, Mode::Hybrid}, s);
                Assert::IsTrue(a.stats.responses == b.stats.responses && a.events.size() == b.events.size());
                for (size_t i = 0; i < v.size(); ++i)
                    Assert::IsTrue(a.bodies[i].p == b.bodies[i].p && a.bodies[i].v == b.bodies[i].v);
            }
    }
};
} // namespace FuzzballTests
