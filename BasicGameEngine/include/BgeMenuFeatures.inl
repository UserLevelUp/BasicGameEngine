// defines: bge.ui.menu.level.startup
// The controller owns its menu. Selecting a feature changes visibility,
// never authority. A missing worker still cannot run a simulation command.
namespace MenuFeatures {
struct Feature {const char* id; const wchar_t* label; bool enabled=true;};
enum FeatureId { Startup,Levels,Orbit,Fuzz,Foot,Examples,Sprites,Docking,Designer,Kinematics };
static Feature features[]={
    {"startup",L"Start scene worker on launch"},
    {"levels",L"Level designer"},
    {"orbit",L"Space Rocks projects"},
    {"fuzz",L"Fuzzball collisions"},
    {"footfall",L"Footfall demo"},
    {"examples",L"Sample games"},
    {"sprites",L"Sprite tools"},
    {"docking",L"Dock worker windows"},
    {"designer",L"Scene and Inspector panels"},
    {"kinematics",L"3D Kinematics"}
};
static bool read(const Feature& feature) {
    return GetPrivateProfileIntW(L"MenuFeatures",WidenUtf8(feature.id).c_str(),1,BgeUserSettingsPath().c_str())!=0;
}
static void refresh() {
    for(auto& f:features) f.enabled=read(f);
}
static bool changed() {
    for (const auto& f:features) if (read(f)!=f.enabled) return true;
    return false;
}
static bool allows(const std::string& id,bool confirm=false) {
    auto selected=[confirm](FeatureId feature) {
        return confirm?read(features[feature]):features[feature].enabled;
    };
    auto name=id.rfind("remote.",0)==0?id.substr(7):id;
    if(name.rfind("project.level.",0)==0) return selected(Levels);
    if(name.rfind("project.",0)==0) return selected(Orbit);
    // Always keep an exit from an existing workspace.
    if(name.rfind("dock.",0)==0 && name!="dock.detach-all" && name.rfind("dock.detach.",0)!=0 &&
       name!="dock.home" && name.rfind("dock.focus.",0)!=0) return selected(Docking);
    if(name.rfind("designer.",0)==0) return selected(Designer);
    if(name.rfind("kinematics.",0)==0) return selected(Kinematics);
    if(name=="physics.footfall") return selected(Foot);
    if(name.rfind("physics.",0)==0) return selected(Fuzz);
    if(name.rfind("ui.sprite.",0)==0) return selected(Sprites);
    if(name=="session.rocks" || name.rfind("games.",0)==0 || name.rfind("rocks.",0)==0 || name.rfind("inti.",0)==0) return selected(Examples);
    return true;
}
static void registerItems(const BgeNodeMenu::Node& root) {
    auto owner=BgeNodeMenu::Group(root,"Features");
    for(auto& f:features) {
        BgeNodeMenu::Add(BgeRoleNodes(),owner,{"features."+std::string(f.id),"Features",Narrow(f.label)},
            [&f]()->OpNode::Result {
                auto path=BgeUserSettingsPath();
                std::error_code ec;
                if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path(),ec);
                if(ec || !WritePrivateProfileStringW(L"MenuFeatures",WidenUtf8(f.id).c_str(),
                                                    read(f)?L"0":L"1",path.c_str()))
                    return {false,"Could not save feature selection"};
                f.enabled=read(f);
                PostMessageW(g_hWnd,WM_APP+86,0,0);
                return {true,Narrow(f.label)+(f.enabled?" on":" off")};
            },[&f](BgeNodeMenu::Item& item){item.checked=f.enabled;});
    }
}
} // namespace MenuFeatures
