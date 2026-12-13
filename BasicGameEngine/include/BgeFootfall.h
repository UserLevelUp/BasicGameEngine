#pragma once
// defines: bge.physics.fuzzball.footfall
// consumer: bge.physics.fuzzball
#include "BgeFuzzball.h"

namespace bge::footfall {
using namespace bge::fuzz;
// All contact math uses millimetres and seconds. Screen scaling is view-only.
constexpr double dt=.016, radius=9, cellWidth=24;
constexpr unsigned count=8;
using Pose=std::array<Vec,count>;
#include "BgeFootfallStep.inl"

// Fractions of represented sole area, not inferred force or pressure.
constexpr std::array<double,count> area{.15,.15,.10,.06,.16,.16,.12,.10};
enum Surface : unsigned { Stone, Switch, Surfaces };
enum class Scene { Split, Seam, Gap, Moving, StoneOnly, Dense };
struct Tile {
    Surface surface;
    Vec center,half,velocity;
};
struct Floor {
    std::vector<Tile> tiles;
    Scene scene=Scene::Split;
};
inline Floor terrain(Scene scene) {
    Floor out;
    out.scene=scene;
    const int width=scene==Scene::Seam?32:scene==Scene::Dense?16:256;
    for(int x=-128;x<384;x+=width) for(int z=-128;z<128;z+=width) {
        const bool front=x>=128;
        if (front && scene==Scene::Gap) continue;
        const double r=.5*width;
        out.tiles.push_back({front && scene!=Scene::StoneOnly?Switch:Stone,{x+r,-6,z+r},{r,6,r},{}});
    }
    return out;
}
struct Gate {
    bool pressed=false;
    int streak=0;
    int update(double mm) {
        const bool qualifies=pressed ? mm<.2 : mm>=1;
        streak=qualifies?streak+1:0;
        if (streak<2) return 0;
        streak=0;
        pressed=!pressed;
        return pressed?1:-1;
    }
};
struct Pad {
    double depth=0;
    Vec point{},normal{},relative{};
    unsigned ticks=0;
    double slipSpeed() const { return length(relative-normal*dot(relative,normal)); }
};
struct Touch {
    unsigned probe;
    Surface surface;
    double seconds;
    Vec normal,point,relative;
};
struct Sample {
    std::array<std::array<Pad,Surfaces>,count> pads{};
    std::array<double,count> depth{};
    double heel=0,plate=0,weight=0;
    Vec center{};
    unsigned supported=0;
    std::vector<Touch> swept; // Includes grazing/transient hits. Never used to press a switch.
    unsigned responses=0, fallback=0;
};
struct History {
    Gate heel,plate;
    std::array<std::array<unsigned,Surfaces>,count> dwell{};
};
struct Output {
    History history{};
    Sample sample{};
    int heelEvent=0,plateEvent=0;
};

// A rigid rotating parent can supply its old pivot and signed pitch in
// radians. Linear endpoint correction allows translation and local flexion.
// The fixture already supplies the animation at every substep.
struct Arc {
    Vec pivot{};
    double pitch=0;
    Vec rotate(Vec v,double t) const {
        const double a=t*pitch, c=std::cos(a), s=std::sin(a);
        return {v.x*c-v.y*s,v.x*s+v.y*c,v.z};
    }
    Vec at(Vec a,Vec b,double t) const {
        if (!pitch || t==0 || t==1) return t==0?a:t==1?b:a+(b-a)*t;
        Vec v=a-pivot;
        return pivot+rotate(v,t)+(b-pivot-rotate(v,1))*t;
    }
    int segments(const Pose& pose) const {
        if (!pitch) return 1;
        double r=0;
        for (Vec p:pose) r=(std::max)(r,length(p-pivot));
        // Bound chord error by 0.05 mm for a finite foot-sized arc.
        return (std::max)(1,int(std::ceil(std::abs(pitch)*std::sqrt(r/.4))));
    }
};

// consumer: bge.physics.fuzzball.footfall.samples
inline Output sense(const Pose& from,const Pose& to,const Floor& floor,const History& last,
                    Scratch& scratch,Mode mode=Mode::Auto,Arc arc={}) {
    Output out;
    out.history=last;
    auto& sample=out.sample;
    const int n=arc.segments(from);
    const double duration=dt/n;
    std::vector<Body> bodies(count+floor.tiles.size());
    for(int segment=0;segment<n;++segment) {
        for(unsigned i=0;i<count;++i) {
            auto& b=bodies[i];
            b.id=i; b.p=arc.at(from[i],to[i],double(segment)/n);
            b.v=(arc.at(from[i],to[i],double(segment+1)/n)-b.p)*(1/duration);
            b.radius=radius; b.inverseMass=0; b.solid=false; b.layer=1; b.mask=2;
        }
        for(size_t j=0;j<floor.tiles.size();++j) {
            const auto& tile=floor.tiles[j];
            auto& b=bodies[count+j];
            b.id=count+j; b.p=tile.center+tile.velocity*(duration*segment);
            b.v=tile.velocity; b.half=tile.half; b.radius=0;
            b.inverseMass=0; b.layer=2; b.mask=1;
        }
        auto result=simulate(bodies,duration,{cellWidth,3,mode},scratch);
        sample.responses+=unsigned(result.stats.responses);
        sample.fallback+=unsigned(result.stats.fallbacks);
        for(const auto& hit:result.events) {
            const unsigned i=unsigned(hit.a);
            const auto surface=floor.tiles[hit.b-count].surface;
            auto a=result.bodies[i],b=result.bodies[hit.b];
            Vec relative=a.v-b.v;
            sample.swept.push_back({i,surface,segment*duration+hit.time,hit.normal,hit.point,relative});
            if (segment+1!=n) continue;
            // A first impact can be at zero depth. Re-test at both final poses.
            a.v=b.v={};
            Contact end{};
            auto& pad=sample.pads[i][surface];
            if (!impact(a,b,duration,3,end) || end.normal.y<=0 || end.depth<=pad.depth) continue;
            pad={end.depth,a.p-end.normal*(radius-end.depth),end.normal,relative,0};
        }
    }
    for(unsigned i=0;i<count;++i) {
        const Pad* deepest=nullptr;
        for(unsigned j=0;j<Surfaces;++j) {
            auto& pad=sample.pads[i][j];
            auto& ticks=out.history.dwell[i][j];
            ticks=pad.depth>0 ? (ticks==UINT32_MAX?ticks:ticks+1) : 0;
            pad.ticks=ticks;
            if (pad.depth>sample.depth[i]) {
                sample.depth[i]=pad.depth;
                deepest=&pad;
            }
        }
        if (i<2) sample.heel=(std::max)(sample.heel,sample.pads[i][Stone].depth);
        if (i>=4) sample.plate=(std::max)(sample.plate,sample.pads[i][Switch].depth);
        // Each region contributes its area only once, even across a material seam.
        if (deepest) {
            ++sample.supported;
            double w=area[i]*deepest->depth;
            sample.weight+=w;
            sample.center=sample.center+deepest->point*w;
        }
    }
    if (sample.weight>0) sample.center=sample.center*(1/sample.weight);
    out.heelEvent=out.history.heel.update(sample.heel);
    out.plateEvent=out.history.plate.update(sample.plate);
    return out;
}

// Visual-only Gaussian kernel. Surface is supplied by the rasterizer after
// clipping to physical tiles. Do not normalize by the brightest pixel.
inline double density(const Sample& sample,Surface surface,double x,double z) {
    double sum=0;
    for(unsigned i=0;i<count;++i) {
        const auto& pad=sample.pads[i][surface];
        if (!pad.depth) continue;
        const double dx=x-pad.point.x,dz=z-pad.point.z;
        sum+=area[i]*pad.depth*std::exp(-(dx*dx+dz*dz)/(2*11.*11.));
    }
    return sum;
}
} // namespace bge::footfall
