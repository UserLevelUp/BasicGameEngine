// defines: bge.physics.fuzzball.footfall.publish
#include "BgeFootfall.h"
namespace FootHost {
using namespace bge::footfall;
constexpr auto tag="[bge.physics.fuzzball.footfall] ";
const wchar_t* names[]={L"SPLIT",L"SEAMS",L"GAP",L"MOVING",L"STONE",L"DENSE"};

struct Controls {
    Scene scene=Scene::Split;
    int pose=10,target=10,held=0;
    unsigned ticks=0;
    bool replay=false,slow=false,directions=false,remove=false;
};
struct Frame {
    Controls controls{};
    Output contact{};
    double plateY=0, pivot=33;
    double senseUs=0;
};
// UI commands revise the requested pose or terrain. The game-loop thread
// alone advances the pose and owns the scratch and the step accumulator.
struct State {
    Controls controls;
    Revision<2> revision;
    std::shared_ptr<const Floor> floor=std::make_shared<Floor>(terrain(Scene::Split));
    std::shared_ptr<const Frame> frame;
} live;

OpNode::Result launch() {
    auto args=QuoteArg(ExePath())+L" --footfall-demo --renderer "+RendererApiArg()+
        L" --session footfall-"+std::to_wstring(g_currentPid)+L"-"+std::to_wstring(GetTickCount64());
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION p{};
    if (!CreateProcessW(ExePath().c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&p))
        return {false,"Could not start Footfall"};
    LogRendererMessage(std::string(tag)+"launched pid="+std::to_string(p.dwProcessId));
    CloseHandle(p.hThread);
    CloseHandle(p.hProcess);
    return {true,"Footfall opened | A/D to rock, Space to replay"};
}

bool command(const std::vector<std::wstring>& tokens,std::wstring& status) {
    if (!g_footfall) {status=L"Use Physics > Footfall or --footfall-demo";return false;}
    auto op=tokens.size()>1?LowerArg(tokens[1]):L"status";
    int scene=-1;
    for (int i=0;i<6;++i) if (op==LowerArg(names[i])) scene=i;
    std::shared_ptr<const Floor> replacement;
    if (scene>=0) replacement=std::make_shared<Floor>(terrain(Scene(scene)));
    std::lock_guard<std::mutex> guard(ballConfigMutex);
    auto& c=live.controls;
    if (op==L"status") {
        const auto& f=live.frame;
        status=L"Footfall "+std::wstring(names[int(c.scene)])+L" pose="+std::to_wstring(c.pose);
        if (f) status+=L" heel="+std::to_wstring(f->contact.history.heel.pressed)+
            L" door="+std::to_wstring(f->contact.history.plate.pressed)+
            L" support="+std::to_wstring(f->contact.sample.supported);
        return true;
    }
    if (replacement) {
        live.floor=replacement;
        c.scene=Scene(scene);
        c.remove=false;
        live.revision.replace(1);
    } else if (op==L"replay" || op==L"run") {
        c.replay=true; c.slow=op==L"replay"; c.held=0; c.ticks=0;
        c.pose=0; c.target=50;
        live.frame.reset();
        live.revision.replace(0);
    } else if (op==L"directions") c.directions=!c.directions;
    else if (op==L"remove") c.remove=true;
    else if (op==L"heel" || op==L"flat" || op==L"toe" || op==L"air") {
        c.replay=false; c.held=0;
        c.target=op==L"heel"?10:op==L"flat"?24:op==L"toe"?36:50;
    } else {status=L"footfall replay/run/heel/flat/toe/air/split/seams/gap/moving/stone/dense/remove/directions";return false;}
    ++live.revision.scene;
    status=L"Footfall "+op;
    return true;
}

void key(WPARAM key,bool down) {
    if (key==VK_ESCAPE && down) { PostMessageW(g_hWnd,WM_CLOSE,0,0);return; }
    if (key=='A'||key==VK_LEFT||key=='D'||key==VK_RIGHT||!key) {
        int sign=(key=='A'||key==VK_LEFT)?-1:1;
        std::lock_guard<std::mutex> guard(ballConfigMutex);
        auto& c=live.controls;
        if (down) {
            c.replay=false; c.held=sign;
            c.target=std::clamp(c.pose+sign,10,36);
        } else if (!key||c.held==sign) c.held=0;
        ++live.revision.scene;
        return;
    }
    if (!down) return;
    std::wstring op;
    if (key>='1'&&key<='6') op=names[key-'1'];
    else if (key==VK_UP || key=='W') op=L"air";
    else if (key==VK_DOWN || key=='S') op=L"flat";
    else if (key==VK_SPACE) op=L"replay";
    else if (key=='V') op=L"directions";
    else if (key=='R') op=L"heel";
    else if (key==VK_DELETE) op=L"remove";
    else return;
    std::wstring status;
    command({L"footfall",op},status);
}

inline double platform(unsigned tick) {
    return -4.+4.*std::cos(tick*.07);
}
std::shared_ptr<Frame> calculate(const State& snapshot,Scratch& scratch) {
    auto start=std::chrono::steady_clock::now();
    auto frame=std::make_shared<Frame>();
    auto& c=frame->controls;
    c=snapshot.controls;
    int old=c.pose;
    if (c.held && c.ticks%3==0) c.target=std::clamp(c.pose+c.held,10,36);
    c.pose+=c.target>old?1:c.target<old?-1:0;
    Floor moving;
    const Floor* floor=snapshot.floor.get();
    if (c.scene==Scene::Moving) {
        moving=*floor;
        frame->plateY=platform(c.ticks+1);
        for(auto& tile:moving.tiles) if(tile.surface==Switch) {
            tile.center.y+=platform(c.ticks);
            tile.velocity.y=(frame->plateY-platform(c.ticks))/dt;
            // Side-to-side translation, still covering the visible map in Z.
            tile.center.z=12.*std::sin(c.ticks*.05);
            tile.velocity.z=(12.*std::sin((c.ticks+1)*.05)-tile.center.z)/dt;
        }
        floor=&moving;
    }
    ++c.ticks;
    frame->contact=sense(step[old],step[c.pose],*floor,
        snapshot.frame?snapshot.frame->contact.history:History{},scratch);
    // Drive only the visual shin pivot. Contact never feeds a second
    // integration back to the controller or to the renderer's object slots.
    const auto& sample=frame->contact.sample;
    double last=snapshot.frame?snapshot.frame->pivot:33.;
    frame->pivot=last+.24*((sample.weight?sample.center.x:90.)-last);
    frame->senseUs=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    return frame;
}

static bool strike() {
    // Stable PCM lifetime for asynchronous winmm. A short damped, inharmonic
    // impact with a noise transient, synthesized once in this isolated player.
    static const auto stone=[]{
        BgeSoundDefinition s;
        s.duration=.145f;
        SynthesizeBgeSoundWavLocked(s);
        unsigned noise=43;
        for(size_t j=44;j+1<s.wav.size();j+=2) {
            double t=(j-44)/44100.;
            noise=noise*1664525u+1013904223u;
            double value=std::sin(1181*t)*std::exp(-38*t)+.55*std::sin(2824*t)*std::exp(-53*t)
                        +1.6*(double(noise>>16)/32768.-1.)*std::exp(-180*t);
            int v=int(7100*value);
            s.wav[j]=static_cast<unsigned char>(v&255);
            s.wav[j+1]=static_cast<unsigned char>((v>>8)&255);
        }
        return s.wav;
    }();
    return PlaySoundW(reinterpret_cast<LPCWSTR>(stone.data()),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT)!=FALSE;
}
static void dispatch(const Frame& f) {
    const auto& r=f.contact;
    auto event=[&](const char* name) {
        auto msg=std::string(name)+" ms="+std::to_string(f.controls.ticks*16)+
            " pose="+std::to_string(f.controls.pose)+" door="+std::to_string(r.history.plate.pressed)+
            " support="+std::to_string(r.sample.supported);
        LogRendererMessage(tag+msg);
        SendWorkerTelemetry(L"game-event",L"footfall",WidenUtf8(msg));
    };
    if (r.heelEvent>0) {event("heel-down");event(strike()?"stone-sound":"sound-unavailable");}
    if (r.plateEvent>0) event("plate-down");
    if (r.heelEvent<0) event("heel-up");
    if (r.plateEvent<0) event("plate-up");
}
#include "BgeFootfallView.inl"

void tick(double ms) {
    thread_local Scratch scratch;
    thread_local double budget=16;
    budget+=(std::min)(ms,160.);
    for(int i=0;i<10;++i) {
        State snapshot;
        {
            std::lock_guard<std::mutex> guard(ballConfigMutex);
            snapshot=live;
        }
        const auto& c=snapshot.controls;
        const double interval=c.replay&&c.slow?96.:16.;
        if (budget<interval && snapshot.frame) break;
        if (budget<interval) budget=interval;
        budget-=interval;
        auto next=calculate(snapshot,scratch);
        // A queued terrain removal commits at the query boundary. This also
        // makes deletion during a step reproducible without Thread.sleep.
        auto gap=c.remove?std::make_shared<Floor>(terrain(Scene::Gap)):nullptr;
        bool valid;
        {
            std::lock_guard<std::mutex> guard(ballConfigMutex);
            if (gap && live.revision.accepts(snapshot.revision,shouldRun.load())) {
                live.floor=gap;
                live.controls.scene=Scene::Gap;
                live.controls.remove=false;
                live.revision.replace(1);
            }
            valid=live.revision.accepts(snapshot.revision,shouldRun.load());
            if (valid) {
                live.frame=next;
                live.controls=next->controls;
                if (live.controls.pose==50) live.controls.replay=false;
                ++live.revision.scene;
            }
        }
        if (!valid) {LogRendererMessage(std::string(tag)+"stale-discard");continue;}
        dispatch(*next);
        if (c.replay) {
            LogRendererMessage(std::string(tag)+"sample ms="+std::to_string(next->controls.ticks*16)+
                " heel="+std::to_string(next->contact.sample.heel)+" plate="+std::to_string(next->contact.sample.plate)+
                " raw="+std::to_string(next->contact.sample.swept.size())+" us="+std::to_string(next->senseUs));
        }
    }
    std::shared_ptr<const Frame> frame;
    {
        std::lock_guard<std::mutex> guard(ballConfigMutex);
        frame=live.frame;
    }
    if (frame) draw(*frame);
}
} // namespace FootHost
