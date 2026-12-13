# trigger: bge.ui.menu.opnodes
using Test
const root = normpath(joinpath(@__DIR__, ".."))
const exe = get(ENV, "BGE_EXE", joinpath(root,"BasicGameEngine","x64","Debug","BasicGameEngine.exe"))
const HWND = Ptr{Cvoid}
function window(pid)
    h = HWND(0)
    while true
        h = ccall((:FindWindowExW,"user32"),HWND,(HWND,HWND,HWND,HWND),C_NULL,h,C_NULL,C_NULL)
        h == C_NULL && return h
        owner = Ref{UInt32}()
        ccall((:GetWindowThreadProcessId,"user32"),UInt32,(HWND,Ref{UInt32}),h,owner)
        if owner[] == pid && ccall((:IsWindowVisible,"user32"),Cint,(HWND,),h) != 0
            return h
        end
    end
end
struct Packet
    kind::UInt
    bytes::UInt32
    data::Ptr{UInt16}
end
function sendcmd(h,cmd)
    data = transcode(UInt16,cmd*"\0")
    reply = Ref{UInt}(0)
    GC.@preserve data begin
        packet = Packet(0xb6e00001, sizeof(data), pointer(data))
        ok = ccall((:SendMessageTimeoutW,"user32"),Int,
            (HWND,UInt32,UInt,Ref{Packet},UInt32,UInt32,Ref{UInt}),h,0x4a,0,packet,2,3000,reply)
        ok != 0 || error("Timeout sending $cmd")
    end
    reply[] == 1
end
waitfor(f) = timedwait(f,15;pollint=0.05) == :ok
function worker(test,renderer; extra=String[])
    mktempdir() do dir
        session = "node-menu-$(time_ns())"
        logpath = joinpath(dir,"BasicGameEngine.log")
        logtext() = isfile(logpath) ? read(logpath,String) : ""
        args = renderer==12 ? String[] : ["--renderer","dx11"]
        cmd = Cmd(`$exe --worker bge.game-loop --session $session $args $extra`;dir=dir)
        p = run(pipeline(addenv(cmd,"BGE_SETTINGS_PATH"=>joinpath(dir,"settings.ini"));stdout=devnull,stderr=devnull);wait=false)
        h = HWND(0)
        try
            waitfor(() -> occursin("Renderer] initialized",logtext())) || error(logtext())
            h = window(getpid(p))
            @assert h != C_NULL
            test(h,session,logtext,dir)
        finally
            h != C_NULL && ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),h,0x10,0,0)
            if timedwait(() -> !process_running(p),4) != :ok
                kill(p)
            end
            wait(p)
            @test success(p)
        end
    end
end

bar(h)=ccall((:GetMenu,"user32"),HWND,(HWND,),h)
sub(h,i)=ccall((:GetSubMenu,"user32"),HWND,(HWND,Cint),h,i)
items(h)=0:ccall((:GetMenuItemCount,"user32"),Cint,(HWND,),h)-1
function label(h,i)
    buf=zeros(UInt16,256)
    n=ccall((:GetMenuStringW,"user32"),Cint,(HWND,UInt32,Ptr{UInt16},Cint,UInt32),h,i,buf,256,0x400)
    replace(transcode(String,buf[1:n]),"&"=>"")
end
labels(h)=[label(h,i) for i in items(h)]
function send(h,msg,w,l=0)
    result=Ref{UInt}(0)
    ok=ccall((:SendMessageTimeoutW,"user32"),Int,(HWND,UInt32,UInt,Int,UInt32,UInt32,Ref{UInt}),h,msg,w,l,2,3500,result)
    ok!=0 || error("Window unresponsive")
end
function section(h,s)
    main=bar(h)
    index=findfirst(==(s),labels(main))-1
    popup=sub(main,index)
    send(h,0x117,UInt(popup),index)
    popup
end
function action(m,name)
    index=findfirst(==(name),labels(m))-1
    id=ccall((:GetMenuItemID,"user32"),UInt32,(HWND,Cint),m,index)
    flags=ccall((:GetMenuState,"user32"),UInt32,(HWND,UInt32,UInt32),m,index,0x400)
    (;id,enabled=flags&3==0,checked=flags&8!=0)
end
@testset "Active engine menus" begin
    for renderer in (12,11)
        worker(renderer) do h,session,logtext,dir
            @test labels(bar(h))==["File","Edit","Scene","Animation","Physics","Game","View","Tools","Help"]
            @test action(section(h,"View"),"DirectX $renderer").checked
            @test sendcmd(h,"menu list")
            @test !sendcmd(h,"menu run physics.off")
            @test !sendcmd(h,"menu run missing.action")
            add=action(section(h,"Scene"),"Add ball")
            send(h,0x111,add.id)
            @test occursin("action=scene.add result=ok",logtext())
            @test sendcmd(h,"select 1")
            resize=action(section(h,"Edit"),"Resize object 1")
            @test resize.enabled
            @test sendcmd(h,"select none")
            send(h,0x111,resize.id)
            @test occursin("action=object.resize result=rejected",logtext())
            @test sendcmd(h,"select 1")
            @test sendcmd(h,"menu run object.resize")
            @test action(section(h,"Edit"),"Resize object 1").checked
            @test sendcmd(h,"menu run scene.play")
            @test !action(section(h,"Animation"),"Step one frame").enabled
            @test !sendcmd(h,"menu run scene.step")
            @test sendcmd(h,"menu run scene.stop")
            @test sendcmd(h,"opnode menu.scene.step run")
            @test waitfor(() -> occursin("step-animation ticks=1",logtext()))
            @test count("step-animation ticks=1",logtext()) == 1
            @test sendcmd(h,"menu run physics.on")
            physics=section(h,"Physics")
            @test !("Enable collisions" in labels(physics))
            @test "Disable collisions" in labels(physics)
            send(h,0x111,action(physics,"Show collision overlay").id)
            @test "Hide collision overlay" in labels(section(h,"Physics"))
            @test sendcmd(h,"ui-action disable button.resolution-status")
            @test !action(section(h,"View"),"Resolution status").enabled
            @test !sendcmd(h,"menu run ui.button.resolution-status")
            @test sendcmd(h,"ui-action enable button.resolution-status")
            @test sendcmd(h,"menu run ui.button.resolution-status")
            @test sendcmd(h,"ui-action remove button.resolution-status")
            @test !("Resolution status" in labels(section(h,"View")))
            @test sendcmd(h,"menu run physics.off")
            @test sendcmd(h,"menu run games.rocks")
            @test "Space Rocks" in labels(section(h,"Game"))
            @test !sendcmd(h,"menu run physics.demo")
        end
    end
end

@testset "Controller reflects live game-loop OpNodes" begin
    mktempdir() do dir
        session = "menu-session-$(time_ns())"
        cmd=Cmd(addenv(`$exe --session $session`,"BGE_SETTINGS_PATH"=>joinpath(dir,"settings.ini"));dir=dir)
        controller=run(cmd;wait=false)
        try
            @test waitfor(() -> window(getpid(controller)) != C_NULL)
            main=window(getpid(controller))
            @test waitfor(() -> "Window" in labels(bar(main)))
            @test !("Add ball" in labels(section(main,"Scene")))
            game=run(Cmd(addenv(`$exe --worker bge.game-loop --session $session`,"BGE_SETTINGS_PATH"=>joinpath(dir,"settings.ini"));dir=dir);wait=false)
            try
                @test waitfor(() -> window(getpid(game)) != C_NULL)
                h=window(getpid(game))
                @test waitfor(() -> "Add ball" in labels(section(main,"Scene")))
                add=action(section(main,"Scene"),"Add ball")
                send(main,0x111,add.id)
                @test "Resize object 1" in labels(section(h,"Edit"))
                resize=action(section(main,"Edit"),"Resize object 1")
                @test sendcmd(h,"select none")
                send(main,0x111,resize.id)
                @test sendcmd(h,"select 1")
                @test !action(section(h,"Edit"),"Resize object 1").checked
                send(main,0x111,action(section(main,"Edit"),"Resize object 1").id)
                @test action(section(h,"Edit"),"Resize object 1").checked
                stale=action(section(main,"Scene"),"Add ball")
                ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),h,0x10,0,0)
                @test waitfor(() -> !process_running(game))
                @test success(game)
                send(main,0x111,stale.id)
                @test !("Add ball" in labels(section(main,"Scene")))
            finally
                process_running(game) && kill(game)
                wait(game)
            end
        finally
            # The controller asks for interactive close confirmation. Reap only this test's process.
            process_running(controller) && kill(controller)
            wait(controller)
        end
    end
end

function inmenu(h)
    info=zeros(UInt32,18)
    info[1]=sizeof(info)
    tid=ccall((:GetWindowThreadProcessId,"user32"),UInt32,(HWND,HWND),h,C_NULL)
    ok=ccall((:GetGUIThreadInfo,"user32"),Cint,(UInt32,Ptr{UInt32}),tid,info)
    ok!=0 && info[2]&4!=0
end
@testset "Player and compact editor isolation" begin
    worker(12;extra=["--player"]) do h,session,logtext,dir
        @test bar(h)==C_NULL
        @test !sendcmd(h,"menu list")
    end
    studio=isfile(joinpath(root,"BasicGameEngine","include","BgeStudio.inl"))
    worker(12;extra=[studio ? "--studio" : "--authoring-ui"]) do h,session,logtext,dir
        @test bar(h)==C_NULL
        @test sendcmd(h,"menu list")
        @test occursin(studio ? "studio.points" : "workspace.scene.add", logtext())
        ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),h,0x104,UInt('N'),1<<29)
        @test timedwait(()->inmenu(h),3)==:ok
        ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),h,0x1f,0,0)
        @test timedwait(()->!inmenu(h),3)==:ok
        @test sendcmd(h,"menu list")
    end
end
