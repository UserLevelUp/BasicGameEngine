#pragma once
// defines: bge.ui.menu.new-game.recipe
#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

namespace BgeOrbit {
struct Point { float x, y; };
// Each letter is a spoke and a ring. A-L lie on the inner ring, M-X on the outer.
inline Point Position(char cell) {
    const float angle = ((cell-'A')%12) * 3.14159265f/6;
    const float radius = cell < 'M' ? .255f : .415f;
    return {.5f + radius*std::sin(angle), .5f - radius*std::cos(angle)};
}
inline bool ValidLayout(const std::string& cells) {
    if (cells.size()<2 || cells.size()>6) return false;
    for (size_t i=0;i<cells.size();++i) {
        if (cells[i]<'A' || cells[i]>'X') return false;
        auto a=Position(cells[i]);
        for (size_t j=0;j<i;++j) {
            auto b=Position(cells[j]);
            if (std::hypot(a.x-b.x,a.y-b.y)<.15f) return false;
        }
    }
    return true;
}

struct Project {
    std::string name = "Orbit Rush";
    std::string cells = "NQTW";
    int speed = 1, filled = 0, saucer = 1;

    bool Valid() const {
        return !name.empty() && name.size()<=24 && name.front()!=' ' && name.back()!=' ' &&
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -")==std::string::npos &&
            name.find_first_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=std::string::npos &&
            name.front()!='-' && ValidLayout(cells) && speed>=0 && speed<=2 &&
            (filled==0 || filled==1) && (saucer==0 || saucer==1);
    }
    std::string Script() const {
        if (!Valid()) return {};
        std::string title=name;
        std::replace(title.begin(),title.end(),' ','_');
        const char* pace[]={"25..65","45..125","90..185"};
        const char* style=filled?"filled":"outline";
        std::ostringstream out;
        out<<"# BGE-ORBIT-1 "<<speed<<" "<<filled<<" "<<saucer<<" "<<cells<<" "<<name<<"\n"
           <<"game define orbit --name "<<title<<"\n"
           <<"plugin import-set asteroids include bge.2d.arcade|bge.piece.vector-ship|bge.piece.breakable-rock-field|bge.piece.projectile|bge.piece.ufo|bge.piece.scoreboard|bge.piece.title-screen|bge.piece.audio\n"
           <<"viewport fit-host --design-size 1024x768 --wrap-x --wrap-y --background black\n"
           <<"counter define score 0 min 0\ncounter define lives 3 min 0 max 5\ncounter define wave 1 min 1\n"
           <<"projectile create --id shot --owner player --shape line --speed 650 --ttl 0.95 --wrap\n";
        if (saucer) out<<"projectile create --id enemy-shot --owner enemy --shape line --speed 320 --ttl 1.5 --wrap\n"
            <<"ufo create --id saucer --score score:250 --weapon enemy-shot --arrival 9..16 --aim player_ship --edge-spawn --style "<<style<<" --view 0\n";
        out<<"sound define --id shot --kind tone --freq 730 --duration 0.07 --volume 0.4\n"
           <<"player-ship create --id player_ship --shape vector-ship --lives lives --input-profile arrows-space --fire shot --hyperspace H --respawn 1.5 --invulnerable 2 --style "<<style<<"\n"
           <<"rock-field create --sizes large|medium|small --count "<<cells.size()<<" --layout "<<cells
           <<" --split 2 --score score:30|60|120 --speed-range "<<pace[speed]<<" --wave-counter wave --avoid player_ship:80 --style "<<style<<"\n"
           <<"scoreboard create --counters score|lives|wave --anchor top-left --format SCORE:{score}|LIVES:{lives}|WAVE:{wave} --font vector-5x7 --scale 2\n"
           <<"title-screen create --text "<<title<<" --subtitle ENTER_TO_LAUNCH --start Enter --next playing --legend STEER_A_D|THRUST_W|FIRE_SPACE --blink\n"
           <<"screen create --id game-over --when-state game-over --text GAME_OVER --score score --start Enter --next playing\n";
        return out.str();
    }
    static bool Parse(const std::string& bytes, Project& out) {
        Project p;
        std::istringstream input(bytes);
        std::string hash,version;
        if (!(input>>hash>>version>>p.speed>>p.filled>>p.saucer>>p.cells) ||
            hash!="#" || version!="BGE-ORBIT-1") return false;
        std::getline(input>>std::ws,p.name);
        // The project editor never executes arbitrary lines appended to a shared project.
        if (!p.Valid() || p.Script()!=bytes) return false;
        out=p;
        return true;
    }
};

struct Layout {
    std::string cells;
    int spoke=0;
    bool outer=true;
    char Cursor() const { return char((outer?'M':'A')+spoke); }
    void Turn(int delta) { spoke=(spoke+delta+12)%12; }
    bool Toggle() {
        auto next=cells;
        auto at=next.find(Cursor());
        if (at==std::string::npos) next+=Cursor();
        else next.erase(at,1);
        if (!ValidLayout(next)) return false;
        cells=next;
        return true;
    }
};
} // namespace BgeOrbit
