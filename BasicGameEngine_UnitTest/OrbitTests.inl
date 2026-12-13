// trigger: bge.ui.menu.new-game.recipe
#include "../BasicGameEngine/include/BgeOrbitProject.h"
namespace OrbitTests {
using namespace BgeOrbit;
using Microsoft::VisualStudio::CppUnitTestFramework::Assert;
TEST_CLASS(Projects) {
public:
    TEST_METHOD(RoundTripOptions) {
        for (int pace=0;pace<3;++pace) for (int bits=0;bits<4;++bits) {
            Project p{"Orbit Rush","NQTWC",pace,bits&1,bits>>1}, restored;
            auto bytes=p.Script();
            Assert::IsTrue(Project::Parse(bytes,restored));
            Assert::IsTrue(restored.Script()==bytes);
            Assert::IsTrue((bytes.find("ufo create")!=std::string::npos)==bool(p.saucer));
            Assert::IsTrue(bytes.find("--count 5 --layout NQTWC")!=std::string::npos);
        }
    }
    TEST_METHOD(RejectForeignOrModifiedCommands) {
        Project p;
        Assert::IsFalse(Project::Parse(p.Script()+"quit\n",p));
        Assert::IsFalse(Project::Parse("game define orbit\n",p));
        for (auto title: {"--extra","Name\nquit","../bad"," ", "A|B", "1234567890123456789012345"}) {
            p.name=title;
            Assert::IsTrue(p.Script().empty());
        }
    }
    TEST_METHOD(AimRangeAndToggle) {
        Layout l{"NQTW"};
        l.Turn(-1);
        Assert::IsTrue(l.Cursor()=='X');
        l.Turn(1); l.Turn(1); l.Turn(1);
        l.outer=false;
        Assert::IsTrue(l.Cursor()=='C' && l.Toggle() && l.cells=="NQTWC");
        Assert::IsTrue(l.Toggle() && l.cells=="NQTW");
        for (auto bad: {"","M","MM","AB","MZ","MNOPQRS"})
            Assert::IsFalse(ValidLayout(bad));
        float x=Position('M').x, y=Position('M').y;
        Assert::IsTrue(std::abs(x-.5f)<.001f && y<.1f);
    }
};
}
