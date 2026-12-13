// trigger: bge.physics.fuzzball.footfall.probes
#include "../BasicGameEngine/include/BgeFootfall.h"
namespace FootfallTests {
using namespace bge::footfall;
using Microsoft::VisualStudio::CppUnitTestFramework::Assert;

TEST_CLASS(DistributedContact) {
public:
    TEST_METHOD(HeelToToe) {
        Scratch scratch;
        for (auto scene:{Scene::Split,Scene::Seam,Scene::StoneOnly,Scene::Gap}) {
            auto floor=terrain(scene);
            History previous;
            std::vector<int> heel,plate;
            for(int k=1;k<=50;++k) {
                auto result=sense(step[k-1],step[k],floor,previous,scratch);
                previous=result.history;
                Assert::IsTrue(!result.sample.responses);
                if(result.heelEvent) heel.push_back(result.heelEvent*k*16);
                if(result.plateEvent) plate.push_back(result.plateEvent*k*16);
            }
            Assert::IsTrue(heel==std::vector<int>{128,-496});
            if(scene==Scene::Gap||scene==Scene::StoneOnly) Assert::IsTrue(plate.empty());
            else Assert::IsTrue(plate==std::vector<int>{256,-768});
        }
    }
    TEST_METHOD(OnlyFinalPositiveDepthCounts) {
        Scratch scratch;
        Pose p{},q{};
        p.fill({140,12,0});
        for(double y:{9.,-26.}) {
            q.fill({140,y,0});
            auto result=sense(p,q,terrain(Scene::Split),{},scratch);
            Assert::IsTrue(result.sample.swept.size()==8);
            Assert::IsTrue(!result.sample.weight && !result.sample.supported &&
                           result.history.plate.streak==0);
        }
    }
    TEST_METHOD(SeamDoesNotDoubleCountOrBlurIntoSwitch) {
        Scratch scratch;
        Pose p{};
        p.fill({96,5,0});
        auto result=sense(p,p,terrain(Scene::Seam),{},scratch);
        Assert::AreEqual(4.,result.sample.weight,1e-8);
        Assert::IsTrue(result.sample.pads[1][Stone].ticks==1);
        Assert::IsTrue(density(result.sample,Stone,128,0)>0);
        Assert::IsTrue(density(result.sample,Switch,128,0)==0);
    }
    TEST_METHOD(PlatformRelativeMotion) {
        Scratch scratch;
        Pose p{};
        p.fill({193,11,0});
        auto floor=terrain(Scene::Split);
        floor.tiles[1].velocity={0,250,25};
        auto result=sense(p,p,floor,{},scratch);
        auto& pad=result.sample.pads[6][Switch];
        Assert::AreEqual(2.,pad.depth,1e-8);
        Assert::AreEqual(-250.,pad.relative.y,1e-8);
        Assert::AreEqual(25.,pad.slipSpeed(),1e-8);
    }
};
}
