// defines: bge.ui.menu.level.play
#include "BgeLevel.h"
#include "BgeLevelView.inl"

namespace LevelRuntime {
using namespace bge::level;
// One immutable project per player process. Only the game-loop owner advances
// the board. The window thread posts input and reads the published caption.
static Project project;
static Game game;
static std::wstring published;
static Input pending;
static WPARAM held=0;
bool load(const std::wstring& file) {
    std::error_code ec;
    std::filesystem::path path(file);
    if(std::filesystem::file_size(path,ec)>8192 || ec) return false;
    std::ifstream in(path);
    if(!in) return false;
    std::string text((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
    if(!Project::Parse(text,project)) return false;
    game.load(project,0);
    return true;
}
static void move(Input& in,WPARAM key) {
    in.dx=int(key=='D'||key==VK_RIGHT)-int(key=='A'||key==VK_LEFT);
    in.dy=int(key=='S'||key==VK_DOWN)-int(key=='W'||key==VK_UP);
}
void key(WPARAM k,bool down) {
    if(k==VK_ESCAPE&&down) {PostMessageW(g_hWnd,WM_CLOSE,0,0);return;}
    std::lock_guard<std::mutex> lock(ballConfigMutex);
    if(!k) {held=0;pending={};return;}
    if(!down) {if(held==k) held=0;return;}
    switch(k) {
    case VK_RETURN: pending.enter=true;break;
    case 'R': pending.retry=true;break;
    case 'P': pending.pause=true;break;
    case 'Q': pending.pose=10;break;
    case 'E': pending.pose=36;break;
    case VK_SPACE: pending.pose=24;break;
    case 'W':case 'A':case 'S':case 'D':case VK_LEFT:case VK_RIGHT:case VK_UP:case VK_DOWN:
        held=k;move(pending,k);break;
    }
}
static void caption() {
    std::wstring title;
    {std::lock_guard<std::mutex> lock(ballConfigMutex);title=published;}
    static std::wstring last;
    if(!title.empty() && title!=last && SetWindowTextW(g_hWnd,title.c_str())) last=title;
}
static std::wstring phaseText() {
    switch(game.phase) {
    case Phase::Title:return L"PRESS ENTER TO START";
    case Phase::Playing:return L"PLAYING";
    case Phase::Lost:return L"TRAP / ENTER TO RETRY";
    case Phase::Won:return L"VAULT CLEARED / ENTER TO REPLAY";
    case Phase::Cleared:return L"ROOM CLEAR / ENTER TO CONTINUE";
    case Phase::Paused:return L"PAUSED / P TO RESUME";
    }
    return {};
}
static void draw() {
    using namespace LevelArt;
    RECT rc{};GetClientRect(g_hWnd,&rc);
    if(rc.right<1||rc.bottom<1) return;
    FootHost::Canvas v(rc.right,rc.bottom);
    v.rect(0,0,980,720,ink);
    v.text(34,35,3.3,white,WidenUtf8(project.name));
    v.text(735,41,2,mint,L"ROOM "+std::to_wstring(game.index+1)+L" / "+std::to_wstring(project.rooms.size()));
    v.rect(34,86,908,2,edge);
    v.x0+=32*v.scale;v.y0+=109*v.scale;
    room(v,game.board,&game);
    v.x0-=32*v.scale;v.y0-=109*v.scale;
    v.rect(771,110,175,478,dark);
    v.text(789,133,2,gold,L"SHARDS");
    v.text(789,163,2,white,std::to_wstring(game.remaining)+L" LEFT");
    v.text(789,219,2,muted,L"STANCE");
    v.text(789,249,2,mint,game.goal==10?L"HEEL":game.goal==36?L"TOES":L"FLAT");
    v.rect(789,282,137,6,edge);v.rect(789,282,137*std::clamp(game.depth/7.,0.,1.),6,mint);
    v.text(789,329,2,muted,L"CIRCUITS");
    for(int i=0;i<4;++i) {
        auto color=wires[i];
        v.rect(789,367+34*i,11,11,color);
        v.text(811,366+34*i,1.8,game.channel[i]?color:muted,
            std::wstring(1,wchar_t(L'A'+i))+(game.channel[i]>0?L" TIMED":game.channel[i]?L" OPEN":L" OFF"));
        if(game.channel[i]>0) v.rect(811,383+34*i,109*game.channel[i]/180.,3,color);
    }
    v.text(789,541,1.8,white,L"MOVES "+std::to_wstring(game.steps));
    std::wstring hint=phaseText();
    if(game.phase==Phase::Playing) {
        const auto& t=game.board.tiles[game.player];
        if(t.kind==Plate || t.kind==Lift)
            hint=game.channel[t.channel]?L"CIRCUIT OPEN":t.region==Heel?L"PRESS Q TO LOAD THE HEEL":
                t.region==Toe?L"PRESS E TO LOAD THE TOES":L"PLANT YOUR FOOT";
        else hint=game.remaining?L"COLLECT THE GOLD SHARDS THEN REACH THE EXIT":L"REACH THE GREEN EXIT";
    }
    v.text(34,615,2.25,game.phase==Phase::Lost?red:mint,hint);
    v.text(34,669,1.85,muted,L"WASD MOVE    Q HEEL    E TOES    SPACE FLAT    P PAUSE    R RETRY    ESC QUIT");
    if(g_directX11Renderer) g_directX11Renderer->SetSceneGeometry(v.vertices);
    if(g_directX12Renderer) g_directX12Renderer->SetSceneGeometry(v.vertices);
    ApplySceneOverlayTextToRenderer(v.labels);
}
static void tick(double ms) {
    thread_local bge::fuzz::Scratch scratch;
    thread_local double budget=0;
    budget+=(std::min)(ms,160.);
    while(budget>=16) {
        budget-=16;
        Input input;
        {
            std::lock_guard<std::mutex> lock(ballConfigMutex);
            input=pending;
            if(!input.dx&&!input.dy) move(input,held);
            pending={};
        }
        auto old=game.phase;
        int at=game.player;
        game.tick(project,input,scratch);
        if(game.strike) FootHost::strike();
        if(old!=game.phase || at!=game.player || game.pressed || published.empty()) {
            auto title=WidenUtf8(project.name)+L" | "+phaseText()+L" | "+(BgeUsesDx12()?L"DX12":L"DX11");
            {std::lock_guard<std::mutex> lock(ballConfigMutex);published=title;}
            LogRendererMessage("[bge.ui.menu.level] room="+std::to_string(game.index+1)+
                " cell="+std::to_string(game.player)+" remaining="+std::to_string(game.remaining)+
                " signal="+std::to_string(game.pressed)+" "+Narrow(phaseText()));
        }
    }
    draw();
}
} // namespace LevelRuntime
