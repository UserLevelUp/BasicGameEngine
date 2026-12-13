// trigger: bge.physics.fuzzball.footfall
#include "BgeFootfall.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <numeric>
#include <string>
using namespace bge::footfall;
using Clock=std::chrono::steady_clock;
static void check(bool good,const char* message) {
    if (!good) throw std::runtime_error(message);
}
static double elapsed(Clock::time_point start) {
    return std::chrono::duration<double,std::micro>(Clock::now()-start).count();
}
static void controls() {
    Scratch scratch;
    Gate gate;
    check(!gate.update(1) && !gate.update(.9) && !gate.update(1) && gate.update(1)==1 &&
          !gate.update(.1) && !gate.update(.2) && !gate.update(0) && gate.update(0)==-1,"threshold reset");
    check(std::abs(std::accumulate(area.begin(),area.end(),0.)-1)<1e-12,"sole area");
    Pose p=step[24];
    auto ground=terrain(Scene::Split);
    auto a=sense(p,p,ground,{},scratch);
    auto b=sense(p,p,ground,a.history,scratch);
    check(b.heelEvent==1 && b.plateEvent==1 && b.sample.pads[4][Switch].ticks==2,"dwell");
    check(b.sample.center.x>33 && b.sample.center.x<234 && b.sample.supported==7,"balance");
    auto c=sense(p,p,{},b.history,scratch);
    auto d=sense(p,p,{},c.history,scratch);
    check(!c.sample.supported && !c.sample.weight && d.heelEvent==-1 && d.plateEvent==-1,"empty");
    auto only=sense(p,p,terrain(Scene::StoneOnly),{},scratch);
    check(!only.sample.plate && !density(only.sample,Switch,200,0) && density(only.sample,Stone,200,0)>0,"KDE leak");
    auto gap=sense(p,p,terrain(Scene::Gap),{},scratch);
    check(gap.sample.heel>0 && !gap.sample.plate && !gap.sample.depth[4],"gap");
    // All eight sensors over the same moving plate. Relative slip is horizontal.
    p.fill({180,11,0});
    ground.tiles[1].velocity={30,250,0};
    auto rising=sense(p,p,ground,{},scratch);
    auto pad=rising.sample.pads[6][Switch];
    check(std::abs(pad.depth-2)<1e-9 && pad.relative.y==-250 && pad.slipSpeed()==30 &&
          std::abs(pad.point.y-4)<1e-9,"moving platform");
    auto q=p;
    q.fill({180,-30,0});
    auto pass=sense(p,q,terrain(Scene::Split),{},scratch);
    check(pass.sample.swept.size()==8 && !pass.sample.supported && !pass.plateEvent,"transient");
    // A 106 degree turn about (160,30) reaches y=5. Endpoints sit above contact.
    p.fill({140,15,0}); q.fill({180,15,0});
    Arc turn{{160,30,0},1.8545904360032244};
    auto chord=sense(p,q,terrain(Scene::Split),{},scratch);
    auto arc=sense(p,q,terrain(Scene::Split),{},scratch,Mode::Brute,turn);
    check(chord.sample.swept.empty() && !arc.sample.swept.empty() && !arc.sample.supported,"rotation");
    // Two separated supports can balance above air.
    Floor ledge;
    ledge.tiles={ {Stone,{30,-6,0},{14,6,32},{}},{Switch,{210,-6,0},{14,6,32},{}} };
    for(unsigned i=0;i<count;++i) p[i]={i<4?30.:210.,6,0};
    auto ledgeHit=sense(p,p,ledge,{},scratch);
    check(ledgeHit.sample.supported==8 && ledgeHit.sample.center.x>44 && ledgeHit.sample.center.x<196,"ledge");
}
// Reuse raw readings. The demo's heel and plate gates have no meaning here.
static void applications() {
    Scratch scratch;
    Floor floor;
    floor.tiles={{Stone,{0,-6,0},{160,6,160},{}}};
    Pose p{},q{};
    p.fill({0,40,0});
    // Palm on a vertical wall in the wall's local frame: local Y is world X.
    // Two fingertips touch, only one slides tangentially.
    p[3]={-20,7,0}; p[5]={20,6,0}; q=p; q[5].z+=1.6;
    auto palm=sense(p,q,floor,{},scratch);
    check(palm.sample.supported==2 && palm.sample.depth[3]==2 &&
        std::abs(palm.sample.pads[5][Stone].slipSpeed()-100)<1e-8,"palm shear");
    // The upward filter rejects an untransformed wall for sustained load.
    Floor wall;
    wall.tiles={{Stone,{-6,0,0},{6,160,160},{}}};
    p.fill({6,0,0});
    auto side=sense(p,p,wall,{},scratch);
    check(!side.sample.swept.empty() && !side.sample.supported,"wall frame");
    // Eight tread samples, one eighth turn. The loaded tread changes identity.
    Arc turn{{0,30,0},-3.141592653589793/4};
    for(unsigned i=0;i<count;++i) {
        auto spoke=turn.rotate({0,-25,0},-double(i));
        p[i]=turn.pivot+spoke;
        q[i]=turn.pivot+turn.rotate(spoke,1)+Vec{19.635,0,0};
    }
    auto before=sense(p,p,floor,{},scratch);
    auto wheel=sense(p,q,floor,before.history,scratch,Mode::Auto,turn);
    check(before.sample.depth[0]>3.99 && wheel.sample.depth[0]==0 &&
          wheel.sample.depth[1]>3.99 && !wheel.sample.responses,"rolling tread");
    // Two pads per corner. One side of the chassis crosses a 3 mm rise.
    Floor axle;
    axle.tiles={{Stone,{-50,-6,0},{50,6,100},{}},{Stone,{50,-3,0},{50,6,100},{}}};
    for(unsigned i=0;i<count;++i) p[i]={i%2?40.:-40.,8.,i*10.-35.};
    auto load=sense(p,p,axle,{},scratch);
    for(unsigned i=0;i<count;++i) check(load.sample.depth[i]==(i%2?4.:1.),"independent pads");
    // A soft layer unloads locally. No synthetic bounce or force is applied.
    q=p; q[3].y+=6;
    auto unload=sense(p,q,axle,load.history,scratch);
    check(!unload.sample.depth[3] && unload.sample.depth[5]==4 &&
          unload.sample.pads[5][Stone].ticks==2 && !unload.sample.responses,"local unload");
    std::cout<<"Passed: palm, wall filter, rolling tread, stepped suspension, local unload\n";
}
int main(int argc,char** argv) try {
    check(argc==2,"give a CSV destination");
    controls();
    applications();
    std::ofstream csv(argv[1]);
    csv<<"tiles,mode,median_sense_us,p95_sense_us,median_kde_us,median_combined_us,p95_combined_us,sweeps,mismatches,duplicates,fallbacks\n";
    double sum=0;
    for(auto scene:{Scene::Split,Scene::Seam,Scene::Dense}) {
        auto floor=terrain(scene);
        Scratch oracle;
        std::vector<Output> refs;
        History history;
        for(int k=1;k<=50;++k) {
            refs.push_back(sense(step[k-1],step[k],floor,history,oracle,Mode::Brute));
            history=refs.back().history;
        }
        int j=0;
        for(auto mode:{Mode::Brute,Mode::HashGrid,Mode::Kd,Mode::Hybrid,Mode::Auto}) {
            const char* name=std::array{"Brute","HashGrid","Kd","Hybrid","Auto"}[j++];
            std::vector<double> query,kde,both;
            Scratch scratch;
            unsigned raw=0, fallbacks=0;
            for(int pass=0;pass<12;++pass) {
                History previous;
                std::vector<int> edges;
                for(int k=1;k<=50;++k) {
                    const auto begin=Clock::now();
                    auto out=sense(step[k-1],step[k],floor,previous,scratch,mode);
                    const double cost=elapsed(begin);
                    const auto blur=Clock::now();
                    auto& s=out.sample;
                    for(int side=0;side<2;++side) for(int x=0;x<=24;++x) for(int z=0;z<=12;++z)
                        sum+=density(s,side?Switch:Stone,128.*side+x*128./24,(z-6)*6.);
                    const double blurCost=elapsed(blur);
                    if(pass>=2) {query.push_back(cost); kde.push_back(blurCost); both.push_back(cost+blurCost);}
                    previous=out.history;
                    if(!pass) {raw+=unsigned(s.swept.size()); fallbacks+=s.fallback;}
                    if(out.heelEvent) edges.push_back(out.heelEvent*k*16);
                    if(out.plateEvent) edges.push_back(out.plateEvent*k*16);
                    const auto& ref=refs[k-1].sample;
                    check(!s.responses && s.swept.size()==ref.swept.size(),"swept mismatch");
                    for(size_t i=0;i<s.swept.size();++i) {
                        const auto& a=s.swept[i]; const auto& b=ref.swept[i];
                        check(a.probe==b.probe && a.surface==b.surface &&
                            std::abs(a.seconds-b.seconds)<1e-9 && a.point==b.point,"sweep id/time");
                    }
                    for(unsigned i=0;i<count;++i)
                        check(std::abs(s.depth[i]-(std::max)(0.,radius-step[k][i].y))<1e-7,"plane mismatch");
                    check(s.heel==ref.heel && s.plate==ref.plate && s.center==ref.center,"aggregate mismatch");
                }
                check(edges==std::vector<int>{128,256,-496,-768},"missing or duplicate edge");
            }
            for(auto v:{&query,&kde,&both}) std::sort(v->begin(),v->end());
            csv<<floor.tiles.size()<<','<<name<<','<<query[249]<<','<<query[474]<<','<<kde[249]<<','
               <<both[249]<<','<<both[474]<<','<<raw<<",0,0,"<<fallbacks<<'\n';
        }
    }
    check(bool(csv) && sum>0,"output");
    std::cout<<"15 cases passed; 500 timed ticks per case; KDE checksum "<<sum<<"\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
