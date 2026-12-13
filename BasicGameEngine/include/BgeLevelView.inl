// consumer: bge.ui.menu.level.compose
// One room drawing routine for the native designer and the DX game viewport.
namespace LevelArt {
using namespace bge::level;
using bge::fuzz::Vec;
constexpr Vec ink{.035,.055,.105},dark{.07,.11,.19},tile{.11,.17,.26},edge{.18,.26,.39},
    white{.91,.96,1},muted{.55,.68,.83},gold{1,.76,.27},red{1,.33,.39},mint{.23,.93,.75};
constexpr Vec wires[]={{.19,.86,1},{.82,.56,1},{1,.59,.28},{.51,.9,.31}};
inline Vec center(int i) {return {30.+60*(i%cols),30.+60*(i/cols)};}
template<class View>
void actor(View& v,double x,double y) {
    v.dotAt({x,y+15},18,6,ink,10);
    v.rect(x-12,y+9,8,8,mint);v.rect(x+4,y+9,8,8,mint);
    v.rect(x-13,y-8,26,20,mint);
    v.rect(x-16,y-20,32,20,white);
    v.rect(x-12,y-16,24,12,ink);
    v.rect(x-8,y-13,5,5,mint);v.rect(x+3,y-13,5,5,mint);
    v.rect(x-3,y+3,6,6,ink);
}
template<class View>
void room(View& v,const Room& r,const Game* game=nullptr,int selected=-1) {
    v.rect(0,0,720,480,ink);
    for(int i=0;i<cells;++i) {
        auto p=center(i);double x=p.x,y=p.y;
        auto t=r.tiles[i];
        Vec wire=wires[t.channel];
        if(i==selected) v.rect(x-30,y-30,60,60,white);
        v.rect(x-28,y-28,56,56,t.kind==Wall?edge:tile);
        v.rect(x-28,y+23,56,5,t.kind==Wall?tile:dark);
        if(t.kind==Wall) {
            v.rect(x-28,y-28,56,8,muted*.7);v.rect(x-25,y+7,50,16,tile);continue;
        }
        bool open=game&&game->channel[t.channel];
        switch(t.kind) {
        case Player: if(!game) actor(v,x,y);break;
        case Plate: case Lift: {
            v.rect(x-23,y-21,46,41,wire*.38);
            v.rect(x-23,y-21,46,4,wire);
            v.rect(x-19,y-15,38,31,open?wire:ink);
            auto str=std::wstring(1,wchar_t(L'A'+t.channel));
            str+=t.region==Toe?L"T":t.region==Heel?L"H":L"";
            v.text(x-11,y-7,2,open?ink:wire,str);
            if(t.kind==Lift) {v.rect(x-26,y-8,4,16,white);v.rect(x+22,y-8,4,16,white);}
            if(t.pulse) v.rect(x-8,y+10,16,3,open?ink:white);
            break;
        }
        case Door:
            v.rect(x-24,y-22,6,44,wire);v.rect(x+18,y-22,6,44,wire);
            if(!open) {v.rect(x-16,y-21,32,42,wire*.55);
                v.text(x-6,y-8,2.3,white,std::wstring(1,wchar_t(L'A'+t.channel)));}
            break;
        case Gem:
            v.line({x-9,y+1},{x,y-12},11,gold);v.line({x,y-12},{x+9,y+1},11,gold);
            v.line({x+9,y},{x,y+13},11,gold*.72);v.line({x,y+13},{x-9,y},11,gold);
            v.rect(x-4,y-5,8,10,white);break;
        case Trap:
            v.rect(x-22,y-20,44,39,ink);
            for(int a=-12;a<=12;a+=12) {
                v.line({x+a-6,y+9},{x+a,y-10},4,red);
                v.line({x+a,y-10},{x+a+6,y+9},4,red);
            }
            break;
        case Exit: {
            auto c=game&&game->remaining?muted:mint;
            v.rect(x-18,y-22,36,44,c);v.rect(x-14,y-18,28,40,ink);
            v.line({x-8,y},{x+9,y},4,c);
            v.line({x+1,y-9},{x+10,y},4,c);v.line({x+1,y+9},{x+10,y},4,c);break;
        }
        default: v.rect(x-2,y-2,4,4,edge);break;
        }
    }
    if(selected>=0) {
        auto t=r.tiles[selected];
        if(t.kind==Plate||t.kind==Lift||t.kind==Door)
            for(int i=0;i<cells;++i) {
                auto other=r.tiles[i];
                if(other.channel!=t.channel || (other.kind!=Plate&&other.kind!=Door&&other.kind!=Lift)) continue;
                if((other.kind==Door)==(t.kind==Door)) continue;
                auto a=center(selected),d=center(i)-a;
                for(int n=1;n<12;++n) {auto p=a+d*(n/12.);v.rect(p.x-2,p.y-2,5,5,wires[t.channel]);}
            }
    }
    if(game) {
        auto a=center(game->player),b=center(game->from);
        auto p=a+(b-a)*(game->phase==Phase::Playing?game->cooldown/9.:0.);
        actor(v,p.x,p.y);
    }
}
} // namespace LevelArt
