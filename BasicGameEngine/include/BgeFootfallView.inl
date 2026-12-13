// defines: bge.physics.fuzzball.footfall.demo
// Native triangles and BGE glyphs, shared by both renderers. 980 x 720 design.
struct Canvas {
    std::vector<BgeColorVertex> vertices;
    std::vector<BgeSceneOverlayText> labels;
    double width,height,scale,x0,y0;
    Canvas(double w,double h):width(w),height(h),scale((std::min)(w/980.,h/720.)),
        x0((w-980*scale)/2),y0((h-720*scale)/2) {vertices.reserve(8192);}
    void vertex(double x,double y,Vec c) {
        vertices.push_back({float((x0+x*scale)*2/width-1),float(1-(y0+y*scale)*2/height),
                            float(c.x),float(c.y),float(c.z),1});
    }
    void rect(double x,double y,double w,double h,Vec c) {
        vertex(x,y,c);vertex(x+w,y,c);vertex(x,y+h,c);
        vertex(x,y+h,c);vertex(x+w,y,c);vertex(x+w,y+h,c);
    }
    void line(Vec a,Vec b,double size,Vec c) {
        auto d=b-a;
        if (length(d)<.01) return;
        Vec r=Vec{-d.y,d.x}*(.5*size/length(d));
        for (auto p:{a+r,a-r,b-r,b-r,b+r,a+r}) vertex(p.x,p.y,c);
    }
    void dotAt(Vec p,double r,double h,Vec c,int n=16) {
        for(int i=0;i<n;++i) {
            vertex(p.x,p.y,c);
            for(int j=i;j<=i+1;++j) {
                double a=j*6.28318530718/n;
                vertex(p.x+r*std::cos(a),p.y+h*std::sin(a),c);
            }
        }
    }
    void text(double x,double y,double size,Vec c,const std::wstring& s) {
        labels.push_back({s,float(x0+x*scale),float(y0+y*scale),float(size*scale),
                          float(c.x),float(c.y),float(c.z)});
    }
};
inline Vec mix(Vec a,Vec b,double u) {return a+(b-a)*std::clamp(u,0.,1.);}
static std::wstring mm(double value) {
    int tenths=int(std::round(10*value));
    return std::to_wstring(tenths/10)+L"."+std::to_wstring(tenths%10);
}
static void draw(const Frame& frame) {
    auto started=std::chrono::steady_clock::now();
    RECT client{};GetClientRect(g_hWnd,&client);
    if (client.right<1 || client.bottom<1) return;
    Canvas v(client.right,client.bottom);
    auto& c=frame.controls;
    const auto& pose=step[c.pose];
    const auto& s=frame.contact.sample;
    bool on=frame.contact.history.plate.pressed;
    bool gap=c.scene==Scene::Gap,stone=c.scene==Scene::StoneOnly;
    Vec paper{.89,.94,1},muted{.55,.66,.77},cyan{.19,.88,.84},gold{1,.72,.26};
    Vec ink{.035,.06,.105},panel{.072,.109,.165},grid{.13,.19,.26},rock{.24,.32,.43};
    Vec light=on?cyan:muted;
    auto heat=[&](double u) {
        return u<.25?mix(panel,{.1,.44,.69},u*4):
            u<.65?mix({.1,.44,.69},cyan,(u-.25)*2.5):mix(cyan,gold,(u-.65)/.35);
    };
    v.rect(0,0,980,720,ink);
    for(int i=0;i<4;++i) v.rect(29+i*7,46-i*6,4,9+i*6,heat(.3+.23*i));
    v.text(70,27,4,paper,L"FOOTFALL");
    v.text(290,35,2,muted,L"01 / SOLE CONTACT");
    v.text(665,35,2,cyan,names[int(c.scene)]);
    v.text(811,35,2,paper,c.replay?(c.slow?L"SLOW REPLAY":L"REPLAY"):L"MANUAL");
    v.rect(28,79,924,2,grid);
    v.rect(28,80,924*c.pose/50.,2,cyan);
    v.dotAt({28+924*c.pose/50.,81},5,5,cyan);

    // Side elevation. The small shank follows the weighted pivot. The pad
    // thickness deforms locally and recovers when its own load is removed.
    constexpr double base=352;
    for(int x=42;x<566;x+=32) for(int y=119;y<342;y+=32) v.rect(x,y,2,2,grid);
    v.text(30,103,1.7,muted,L"HEEL");
    v.text(503,103,1.7,muted,L"TOE");
    auto floorY=[&](int i){return base-(pose[i].x>=128?2*frame.plateY:0);};
    // Widen the side camera only during lift-off, about the material seam.
    double zoom=1;
    for (Vec p:pose) zoom=(std::min)(zoom,204./(2*p.y+55.));
    auto point=[&](int i) {return Vec{298+(pose[i].x-128)*2*zoom,base-2*zoom*pose[i].y};};
    v.rect(42,base,256,37,rock);
    v.rect(42,base,256,3,muted);
    for(int i=0;i<10;++i) v.line({48.+i*25,386},{62.+i*25,357},2,grid);
    double top=base-2*frame.plateY;
    if (!gap) {
        v.rect(298,top,256,37,stone?rock:on?Vec{.06,.35,.34}:grid);
        v.rect(298,top,256,3,stone?muted:light);
        // A recessed indicator follows raw travel. The lights use only the latch.
        if (!stone) v.rect(313,top+6,226,24,ink);
        double travel=stone?0.:std::clamp(s.plate*1.8,0.,13.);
        for(int x=315;x<546;x+=36) v.rect(x,top+(stone?16:9+travel),9,5,stone?muted:on?cyan:rock);
    }
    if(c.scene==Scene::Seam||c.scene==Scene::Dense)
        for(int x=42;x<554;x+=c.scene==Scene::Seam?64:32) v.rect(x,base,2,36,ink);
    v.text(125,407,2,paper,L"STONE");
    v.text(373,407,2,light,gap?L"GAP":stone?L"STONE":on?L"PLATE ON":L"PLATE OFF");
    // Door leaves retract only on a debounced switch press.
    v.rect(580,214,56,138,rock);
    v.rect(585,219,46,133,ink);
    v.rect(589,219,38,on?20:131,on?cyan:muted);
    v.rect(580,198,56,6,on?cyan:grid);
    if(!on) v.rect(614,287,6,6,ink);
    v.text(578,368,1.7,light,on?L"OPEN":L"CLOSED");

    Vec ankle=point(2)+Vec{0,-58*zoom};
    Vec shin=ankle+Vec{(frame.pivot-100)*.37,-82};
    shin.y=(std::max)(112.,shin.y);
    if(ankle.y>141) {
        v.line(ankle,shin,36,grid);
        v.line(ankle,shin,11,muted);
        v.dotAt(ankle,23,23,rock);
        v.dotAt(ankle,12,12,paper);
    }
    std::array<Vec,6> joint{point(0)+Vec{-5,-30*zoom},point(2)+Vec{0,-32*zoom},point(3)+Vec{0,-25*zoom},
        point(4)+Vec{5,-20*zoom},point(6)+Vec{0,-20*zoom},point(7)+Vec{3,-15*zoom}};
    for(unsigned i=0;i<joint.size();++i) {
        if(i) v.line(joint[i-1],joint[i],(i<3?51:37)*zoom,grid);
        v.dotAt(joint[i],(i<3?25:18)*zoom,(i<3?25:18)*zoom,grid);
    }
    for(int i=0;i<8;++i) {
        Vec p=point(i);
        double h=(std::max)(2.,18-s.depth[i]);
        p.y-=s.depth[i];
        if (s.depth[i]) p.y=floorY(i)-h;
        v.dotAt(p,(18+s.depth[i]*.65)*zoom,h*zoom,s.depth[i]?heat(.22+s.depth[i]/8):rock);
        if (s.depth[i]) v.rect(p.x-9,floorY(i)-3,18,3,paper);
    }
    if (ankle.y>141) v.line(ankle,joint[1],11,paper);
    for(unsigned i=0;i<joint.size();++i) {
        if(i) v.line(joint[i-1],joint[i],(i<3?12:8)*zoom,paper);
        v.dotAt(joint[i],(i<3?13:9)*zoom,(i<3?13:9)*zoom,paper);
        v.dotAt(joint[i],4,4,rock,10);
    }
    if (c.directions) {
        for(int i=0;i<8;++i) for(auto& p:s.pads[i]) if (p.depth>0) {
            Vec start{42+2*p.point.x,base-2*p.point.y};
            Vec end=start+Vec{p.normal.x,-p.normal.y}*40;
            v.line(start,end,2,cyan);
            v.dotAt(end,3,3,cyan,10);
        }
    }
    if (s.weight>0) {
        auto x=42+2*s.center.x;
        v.rect(x-1,base+3,2,26,gold);
        v.dotAt({x,base+20},9,9,ink);
        v.dotAt({x,base+20},6,6,gold);
    }
    v.rect(660,105,292,325,panel);
    v.text(679,123,2,paper,L"COMPRESSION");
    v.text(905,123,2,muted,L"MM");
    const wchar_t* labels[]={L"HEEL L",L"HEEL R",L"REAR",L"ARCH",L"BALL L",L"BALL R",L"TOE 1",L"TOE 2"};
    unsigned held=0;
    double slip=0;
    for(int i=0;i<8;++i) {
        double y=165+32*i, d=s.depth[i];
        v.text(679,y,1.7,d?paper:muted,labels[i]);
        v.rect(764,y+1,116,10,grid);
        v.rect(764,y+1,116*std::clamp(d/8.,0.,1.),10,heat(.22+d/8));
        v.text(894,y,1.7,d?cyan:muted,mm(d));
        for(auto& p:s.pads[i]) {
            held=(std::max)(held,p.ticks);
            slip=(std::max)(slip,p.slipSpeed());
        }
    }
    v.text(42,460,2,paper,L"CONTACT MAP");
    v.text(273,461,1.7,muted,c.directions?L"LOCAL DIRECTIONS":L"AREA X COMPRESSION");
    // Rasterize surface-local kernels. Grid cells end exactly at the seam.
    for(int side=0;side<(gap?1:2);++side) {
        Vec colors[25][13];
        for(int i=0;i<=24;++i) for(int j=0;j<=12;++j) {
            double value=density(s,side && !stone?Switch:Stone,128.*side+i*128./24,(j-6)*6.);
            colors[i][j]=heat(value/1.15);
        }
        auto pixel=[&](int i,int j) {
            v.vertex(42+256.*side+i*256./24,490+10*j,colors[i][j]);
        };
        for(int i=0;i<24;++i) for(int j=0;j<12;++j) {
            pixel(i,j);pixel(i+1,j);pixel(i,j+1);
            pixel(i,j+1);pixel(i+1,j);pixel(i+1,j+1);
        }
    }
    if (!stone) v.rect(297,490,2,120,ink);
    for(int i=0;i<8;++i) {
        Vec p{42+2*pose[i].x,550+pose[i].z*10/6};
        if (c.directions) {
            Vec origin{42+2*(s.weight?s.center.x:128),550+(s.weight?s.center.z*10/6:0)};
            auto tint=neighborhood({p.x-origin.x,origin.y-p.y},640);
            v.line(origin,p,2,tint.rgb*tint.weight);
        }
        v.dotAt(p,6,6,ink,12);
        v.dotAt(p,3.5,3.5,s.depth[i]?paper:muted,12);
    }
    if (s.weight) {
        Vec p{42+2*s.center.x,550+s.center.z*10/6};
        v.dotAt(p,9,9,ink);v.dotAt(p,6,6,gold);
    }
    v.dotAt({680,465},5,5,gold);
    v.text(698,458,1.8,gold,L"BALANCE POINT");
    v.text(665,502,2,muted,L"CONTACTS");
    v.text(821,502,2,paper,std::to_wstring(s.supported)+L" / 8");
    v.text(665,539,2,muted,L"LONGEST");
    v.text(821,539,2,paper,std::to_wstring(held*16ull)+L" MS");
    v.text(665,576,2,muted,L"SLIP MM/S");
    v.text(821,576,2,paper,mm(slip));
    v.rect(28,635,924,2,grid);
    v.text(34,657,2,cyan,L"A/D ROCK    W LIFT    S FLAT    SPACE SLOW REPLAY    R HEEL    V DIRECTIONS");
    v.text(34,691,1.75,muted,L"1 SPLIT    2 SEAMS    3 GAP    4 MOVING    5 STONE    6 DENSE    DEL REMOVE PLATE");
    if(g_directX11Renderer) g_directX11Renderer->SetSceneGeometry(v.vertices);
    if(g_directX12Renderer) g_directX12Renderer->SetSceneGeometry(v.vertices);
    ApplySceneOverlayTextToRenderer(v.labels);
    if(c.replay) {
        auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-started).count();
        LogRendererMessage(std::string(tag)+"view vertices="+std::to_string(v.vertices.size())+
            " us="+std::to_string(us));
    }
}
