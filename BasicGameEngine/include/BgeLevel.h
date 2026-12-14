#pragma once
// defines: bge.ui.menu.level.compose
// consumer: bge.physics.fuzzball.footfall
#include "BgeFootfall.h"
#include <sstream>
#include <string>

namespace bge::level {
constexpr int cols=12,rows=8,cells=cols*rows,limit=8;
enum Kind { Floor,Player,Wall,Plate,Door,Gem,Trap,Exit,Lift,KindCount };
enum Region { Any,Heel,Toe };
struct Tile {
    Kind kind=Floor;
    int channel=0;
    Region region=Any;
    bool pulse=false;
    bool operator==(const Tile&) const=default;
};
struct Room {
    std::array<Tile,cells> tiles{};
    int find(Kind k) const {
        for(int i=0;i<cells;++i) if(tiles[i].kind==k) return i;
        return -1;
    }
    void put(int at,Tile tile) {
        if (at<0 || at>=cells) return;
        if(tile.kind==Player || tile.kind==Exit) {
            int old=find(tile.kind);
            if(old>=0) tiles[old]={};
        }
        if(tile.kind!=Plate && tile.kind!=Lift) {tile.region=Any;tile.pulse=false;}
        if(tile.kind!=Plate && tile.kind!=Lift && tile.kind!=Door) tile.channel=0;
        tiles[at]=tile;
    }
    std::string error() const {
        int player=0,exit=0,inputs=0,outputs=0;
        for(auto t:tiles) {
            if(t.channel<0||t.channel>=4||t.kind<Floor||t.kind>=KindCount||t.region<Any||t.region>Toe)
                return "Invalid component";
            player+=t.kind==Player;exit+=t.kind==Exit;
            if(t.kind==Plate||t.kind==Lift) inputs|=1<<t.channel;
            if(t.kind==Door) outputs|=1<<t.channel;
        }
        if(player!=1 || exit!=1) return "Place one player and one exit";
        if(outputs&~inputs) return "Match each door to a plate on the same channel";
        return {};
    }
};
inline Room blank() {
    Room r;
    r.put(49,{Player});r.put(58,{Exit});return r;
}
inline Room example() {
    auto r=blank();
    for(int y=0;y<rows;++y) r.put(6+y*cols,{Wall});
    r.put(51,{Plate,0,Toe}); r.put(54,{Door});r.put(56,{Gem});
    for(int i:{15,16,17,25,32,33,34,62,63,78,79,80}) r.put(i,{Wall});
    for(int i:{40,65,69,70}) r.put(i,{Trap});
    return r;
}
struct Project {
    std::string name="Lumen Vault";
    std::vector<Room> rooms{example()};
    bool ValidName() const {
        return !name.empty() && name.size()<=24 && name.front()!=' ' && name.back()!=' ' &&
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -")==std::string::npos;
    }
    std::string error() const {
        if(!ValidName()) return "Use 1-24 letters, numbers, spaces or hyphens for the title";
        if(rooms.empty()||rooms.size()>limit) return "Use 1 to 8 rooms";
        for(size_t i=0;i<rooms.size();++i) {
            auto reason=rooms[i].error();
            if(!reason.empty()) return "Room "+std::to_string(i+1)+" - "+reason;
        }
        return {};
    }
    bool Valid() const {return error().empty();}
    std::string Script() const {
        if(!Valid()) return {};
        std::ostringstream out;
        out<<"BGE-LEVEL-1\n"<<name<<"\n"<<rooms.size()<<"\n";
        for(const auto& r:rooms) for(int i=0;i<cells;++i) {
            auto t=r.tiles[i];
            out<<int(t.kind)<<t.channel<<int(t.region)<<int(t.pulse)<<((i+1)%cols?' ':'\n');
        }
        return out.str();
    }
    static bool Parse(const std::string& data,Project& output) {
        if(data.size()>8192) return false;
        Project p;
        std::istringstream input(data);
        std::string magic;
        int n=0;
        if(!std::getline(input,magic)||magic!="BGE-LEVEL-1"||!std::getline(input,p.name)||
           !(input>>n)||n<1||n>limit) return false;
        p.rooms.assign(n,{});
        for(auto& r:p.rooms) for(int i=0;i<cells;++i) {
            std::string t;
            if(!(input>>t)||t.size()!=4||t.find_first_not_of("0123456789")!=std::string::npos||
               t[0]-'0'>=KindCount||t[1]>'3'||t[2]>'2'||t[3]>'1') return false;
            r.put(i,{Kind(t[0]-'0'),t[1]-'0',Region(t[2]-'0'),t[3]=='1'});
        }
        if(p.Script()!=data) return false;
        output=std::move(p);
        return true;
    }
};
struct Edit {
    Room room;
    int cursor=49;
    Tile brush{Plate};
    std::vector<Room> undo,redo;
    void remember(const Room& before) {
        if(undo.size()>=128) undo.erase(undo.begin());
        undo.push_back(before);redo.clear();
    }
    void paint() {
        auto before=room;
        room.put(cursor,brush);
        if(room.tiles!=before.tiles) remember(before);
    }
    void history(bool back) {
        auto& src=back?undo:redo;
        if(src.empty()) return;
        (back?redo:undo).push_back(room);
        room=src.back();src.pop_back();
    }
};
inline int neighbor(int pos,int dx,int dy) {
    int x=pos%cols+dx,y=pos/cols+dy;
    return x<0||x>=cols||y<0||y>=rows?pos:y*cols+x;
}
// defines: bge.ui.menu.level.play
enum class Phase { Title,Playing,Lost,Cleared,Won,Paused };
struct Input {
    int dx=0,dy=0,pose=-1;
    bool enter=false,retry=false,pause=false;
};
struct Game {
    Room board{};
    Phase phase=Phase::Title;
    int index=0,player=0,from=0,remaining=0,pose=24,goal=24,cooldown=0,steps=0;
    unsigned ticks=0;
    std::array<int,4> channel{};
    int active=-1;
    footfall::History history{};
    footfall::Gate gate{};
    double depth=0;
    bool pressed=false,strike=false;
    void load(const Project& project,int room) {
        *this=Game{};
        board=project.rooms.at(room); index=room;
        from=player=board.find(Player);
        for(auto t:board.tiles) remaining+=t.kind==Gem;
    }
    void tick(const Project& project,Input in,fuzz::Scratch& scratch) {
        pressed=strike=false;
        if(in.retry) {load(project,index);phase=Phase::Playing;return;}
        if(in.pause && (phase==Phase::Playing||phase==Phase::Paused)) {
            phase=phase==Phase::Playing?Phase::Paused:Phase::Playing;return;
        }
        if(phase!=Phase::Playing) {
            if(in.enter) {
                if(phase==Phase::Cleared) load(project,index+1);
                if(phase==Phase::Won) load(project,0);
                if(phase==Phase::Lost) load(project,index);
                phase=Phase::Playing;
            }
            return;
        }
        ++ticks;
        for(int& time:channel) if(time>0) --time;
        if(in.pose>=0) goal=in.pose;
        if(cooldown) --cooldown;
        if(!cooldown && (in.dx||in.dy)) {
            int dest=neighbor(player,in.dx,in.dy);
            auto& tile=board.tiles[dest];
            if(dest!=player && tile.kind!=Wall && (tile.kind!=Door||channel[tile.channel]) &&
                (tile.kind!=Exit||!remaining)) {
                from=player;player=dest;cooldown=9;++steps;
                if(tile.kind==Gem) {--remaining;tile={};}
                if(tile.kind==Trap) {phase=Phase::Lost;return;}
                if(tile.kind==Exit) {
                    phase=(index+1==int(project.rooms.size()))?Phase::Won:Phase::Cleared;
                    return;
                }
            }
        }
        // Each destination is a local support frame. A 300 mm tile contains
        // the entire sole. Transfer to that frame only after the stride.
        if(cooldown) {active=-1;depth=0;history={};gate={};return;}
        auto t=board.tiles[player];
        bool sensor=t.kind==Plate||t.kind==Lift;
        if(active!=player) {active=player;history={};gate={};}
        int old=pose;pose+=goal>pose?1:goal<pose?-1:0;
        footfall::Floor floor;
        auto height=[](unsigned k){return -3.+3.*std::cos(.06*k);};
        double h=t.kind==Lift?height(ticks-1):0;
        double vy=t.kind==Lift?(height(ticks)-h)/footfall::dt:0;
        floor.tiles.push_back({sensor?footfall::Switch:footfall::Stone,{128,h-6,0},{150,6,150},{0,vy,0}});
        auto out=footfall::sense(footfall::step[old],footfall::step[pose],floor,history,scratch);
        history=out.history;
        strike=out.heelEvent>0;
        depth=0;
        for(int i=0;i<8;++i) {
            if((t.region==Heel&&i>=2)||(t.region==Toe&&i<4)) continue;
            depth=(std::max)(depth,out.sample.depth[i]);
        }
        // Firm heel/toe switches require an intentional weight transfer.
        // Keep the two-tick gate and its release hysteresis in millimetres.
        double signal=depth;
        if(t.region!=Any && !gate.pressed && signal<5.5) signal=0;
        if(sensor && gate.update(signal)>0) {
            channel[t.channel]=t.pulse?180:-1;
            pressed=true;
        }
    }
};
} // namespace bge::level
