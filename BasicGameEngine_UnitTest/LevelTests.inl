// trigger: bge.ui.menu.level.verify
#include "../BasicGameEngine/include/BgeLevel.h"
namespace LevelTests {
using namespace bge::level;
using Microsoft::VisualStudio::CppUnitTestFramework::Assert;

struct Run {
    Project p;
    Game g;
    bge::fuzz::Scratch scratch;
    void tick(Input input={}) { g.tick(p,input,scratch); }
    void enter() { Input i;i.enter=true;tick(i); }
    void begin() {g.load(p,0);enter();}
    void wait(int n) {while(n-->0) tick();}
    void right(int count=1) {while(count-->0) {tick({1});wait(14);}}
};

TEST_CLASS(LevelProjects) {
public:
    TEST_METHOD(StrictRoundTrip) {
        Project p,q;
        p.rooms.resize(limit,blank());
        p.rooms.back().put(52,{Lift,3,Heel,true});
        auto data=p.Script();
        Assert::IsTrue(Project::Parse(data,q) && q.Script()==data);
        Assert::IsFalse(Project::Parse(data+"exec",q));
        Assert::IsFalse(Project::Parse(data.substr(0,data.size()-2),q));
        data.replace(data.find("0000"),4,"0900");
        Assert::IsFalse(Project::Parse(data,q));
        Assert::IsTrue(q.Script()==p.Script());
        p.rooms.push_back(blank());
        Assert::IsFalse(p.Valid());
        p.rooms={blank()};p.name="../Game";
        Assert::IsFalse(p.Valid());
    }
    TEST_METHOD(PlaceValidateUndo) {
        Edit e{blank()};
        e.cursor=50;e.brush={Player};e.paint();
        Assert::IsTrue(e.room.find(Player)==50 && e.room.tiles[49].kind==Floor);
        e.history(true);Assert::IsTrue(e.room.find(Player)==49);
        e.history(false);Assert::IsTrue(e.room.find(Player)==50);
        e.cursor=51;e.brush={Door,3};e.paint();
        Assert::IsFalse(e.room.error().empty());
        e.cursor=63;e.brush={Plate,3,Heel};e.paint();
        Assert::IsTrue(e.room.error().empty());
        e.cursor=58;e.brush={};e.paint();
        Assert::IsFalse(e.room.error().empty());
    }
    TEST_METHOD(ToeCircuitAndSecondRoom) {
        Run run;
        run.p.rooms.push_back(blank());
        run.begin();run.right(2);run.wait(40);
        Assert::IsTrue(run.g.player==51 && !run.g.channel[0]);
        run.tick({0,0,36});run.wait(20);
        Assert::IsTrue(run.g.channel[0]==-1);
        run.right(7);
        Assert::IsTrue(run.g.remaining==0 && run.g.phase==Phase::Cleared);
        run.enter();run.right(9);
        Assert::IsTrue(run.g.index==1 && run.g.phase==Phase::Won);
        run.enter();Assert::IsTrue(run.g.index==0 && run.g.remaining==1);
    }
    TEST_METHOD(HeelTimerAndPause) {
        Run run;
        auto& room=run.p.rooms[0];
        room.put(51,{Plate,2,Heel,true});room.put(54,{Door,2});
        run.begin();run.right(2);
        Assert::IsTrue(!run.g.channel[2]);
        run.tick({0,0,10});run.wait(20);
        int time=run.g.channel[2];
        Assert::IsTrue(time>0);
        Input i;i.pause=true;run.tick(i);run.wait(180);
        Assert::IsTrue(run.g.channel[2]==time);
        run.tick(i);run.wait(time);run.right(3);
        Assert::IsTrue(!run.g.channel[2] && run.g.player==53);
    }
    TEST_METHOD(TrapExitAndMovingPlate) {
        Run run;
        auto& room=run.p.rooms[0];
        room.put(50,{Exit});
        room.put(37,{Trap});
        run.begin();run.right();Assert::IsTrue(run.g.player==49);
        run.tick({0,-1});Assert::IsTrue(run.g.phase==Phase::Lost);
        run.enter();Assert::IsTrue(run.g.player==49);
        room.put(50,{Lift,0,Any});room.put(58,{Exit});
        run.begin();run.right();run.wait(160);
        Assert::IsTrue(run.g.channel[0]==-1);
    }
};
}
