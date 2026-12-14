# trigger: bge.ui.menu.designer.dock
include("menu-helpers.jl")
parentof(h)=ccall((:GetParent,"user32"),HWND,(HWND,),h)
function rect(h)
    r=Ref{NTuple{4,Int32}}()
    ccall((:GetWindowRect,"user32"),Cint,(HWND,Ref{NTuple{4,Int32}}),h,r)
    r[]
end
function submenu(h,group,name)
    m=section(h,group)
    sub(m,findfirst(==(name),labels(m))-1)
end
function controller(h,cmd)
    field=child(h,42300)
    ccall((:SendMessageW,"user32"),Int,(HWND,UInt32,UInt,Cwstring),field,12,0,cmd)!=0 || error("No controller input")
    send(child(h,42301),0xf5,0)
    isempty(readtext(field))
end
designer(h)=ccall((:FindWindowExW,"user32"),HWND,(HWND,HWND,HWND,Cwstring),h,C_NULL,C_NULL,"BGE Designer")
kinematics(h)=ccall((:FindWindowExW,"user32"),HWND,(HWND,HWND,HWND,Cwstring),h,C_NULL,C_NULL,"BGE 3D Kinematics")
function resize_controller(h,w,hgt)
    ccall((:SetWindowPos,"user32"),Cint,(HWND,HWND,Cint,Cint,Cint,Cint,UInt32),h,C_NULL,0,0,w,hgt,0x16)
end
function docktest(renderer)
    mktempdir() do dir
        session="dock-$(time_ns())"
        procs=Base.Process[]
        function launch(args...)
            cmd=Cmd(addenv(Cmd([exe,"--session",session,"--show-workers","--renderer",renderer,args...]),"BGE_SETTINGS_PATH"=>joinpath(dir,"settings.ini"));dir=dir)
            p=run(cmd;wait=false)
            push!(procs,p)
            waitfor(()->window(getpid(p))!=C_NULL) || error("No window for $args")
            window(getpid(p))
        end
        try
            main=launch()
            @test waitfor(()->"Window" in labels(bar(main)))
            game=launch("--worker","bge.game-loop")
            sound=launch("--worker","bge.sound")
            @test waitfor(()->"Dock" in labels(submenu(main,"Window","Game Loop")))
            @test waitfor(()->"Dock" in labels(submenu(main,"Window","Sound")))
            @test sendcmd(game,"add ball")
            @test sendcmd(game,"vector 40 0")
            before=rect(game)
            send(main,0x111,action(section(main,"Window"),"Dock running panels").id)
            @test parentof(game)==main && parentof(sound)==main
            @test waitfor(()->visible(game)&&visible(sound)&&rect(game)[3]<=rect(sound)[1])
            @test bar(game)==C_NULL
            @test visible(child(main,101)) && visible(child(game,101)) && visible(child(sound,101))
            @test occursin("Docked: 2",statusline(main))
            @test waitfor(()->occursin("Sound slot",statusline(sound)))
            @test occursin(uppercase(renderer),statusline(game))
            @test rect(game)[4] <= rect(child(main,101))[2]
            @test "Resize object 1" in labels(section(main,"Edit"))
            send(main,0x111,action(section(main,"Edit"),"Resize object 1").id)
            @test action(section(main,"Edit"),"Resize object 1").checked
            @test controller(main,"menu run dock.focus.bge.sound")
            @test waitfor(()->visible(sound)&&!visible(game))
            send(child(main,54501),0xf5,0)
            @test waitfor(()->visible(game)&&!visible(sound))
            # The modeless inspector belongs to the game worker and docks beside it.
            resize_controller(main,1440,960)
            send(main,0x111,action(section(main,"View"),"Scene and Inspector...").id)
            @test waitfor(()->designer(main)!=C_NULL)
            inspector=designer(main)
            if inspector!=C_NULL
                @test visible(inspector) && rect(game)[3]<=rect(inspector)[1]
                @test readtext(child(inspector,54013))=="40"
                @test occursin("Object 1",readtext(child(inspector,54005)))
                resize_controller(main,770,565)
                @test waitfor(()->designer(main)==C_NULL && visible(inspector))
                resize_controller(main,1440,960)
                @test waitfor(()->designer(main)==inspector)
                send(inspector,0x10,0)
                @test waitfor(()->designer(main)==C_NULL)
            end
            # trigger: bge.studio.kinematics.workspace
            send(main,0x111,action(section(main,"View"),"3D Kinematics...").id)
            @test waitfor(()->kinematics(main)!=C_NULL)
            rig=kinematics(main)
            if rig!=C_NULL
                @test waitfor(()->occursin("11 of 51",readtext(child(rig,55019))))
                @test visible(rig) && rect(game)[3]<=rect(rig)[1]
                @test occursin("Docked: 2",statusline(main))
                send(child(rig,55002),0xf5,0)
                @test waitfor(()->kinematics(main)==C_NULL && visible(rig))
                send(child(rig,55018),0xf5,0)
                @test waitfor(()->occursin("12 of 51",readtext(child(rig,55019))))
                send(child(rig,55002),0xf5,0)
                @test waitfor(()->kinematics(main)==rig)
                @test occursin("12 of 51",readtext(child(rig,55019)))
                send(rig,0x10,0)
                @test waitfor(()->kinematics(main)==C_NULL)
            end
            @test controller(main,"menu run dock.home")
            @test waitfor(()->visible(child(main,42300))&&!visible(game))
            @test controller(main,"menu run dock.tile")
            @test controller(main,"menu run dock.detach.bge.game-loop")
            @test parentof(game)==C_NULL && bar(game)!=C_NULL
            @test rect(game)==before
            @test readtext(child(game,42004))=="40"
            @test parentof(sound)==main
            @test controller(main,"menu run features.docking")
            @test !controller(main,"menu run dock.attach.bge.game-loop")
            @test controller(main,"menu run dock.detach-all")
            @test parentof(sound)==C_NULL && visible(sound)
            @test controller(main,"menu run features.docking")
            if renderer=="dx12"
                others=[launch("--worker",role) for role in ("bge.scene-3d","bge.sample-game-one","bge.sample-game-two","bge.images")]
                allworkers=[game,sound,others...]
                @test controller(main,"menu run dock.all")
                @test waitfor(()->all(w->parentof(w)==main && visible(w) && visible(child(w,101)),allworkers))
                @test occursin("Docked: 6",statusline(main))
                @test controller(main,"menu run dock.detach-all")
                @test all(w->parentof(w)==C_NULL && bar(w)!=C_NULL,allworkers)
            end
            @test controller(main,"menu run dock.attach.bge.game-loop")
            @test parentof(game)==main
            ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),game,0x10,0,0)
            @test waitfor(()->!process_running(procs[2]) && visible(child(main,42300)))
            @test visible(sound)
        finally
            for p in reverse(procs)
                process_running(p) && kill(p)
                wait(p)
            end
        end
    end
end
@testset "Controller docking" begin
    for renderer in ("dx12","dx11")
        @testset "$renderer" begin
            docktest(renderer)
        end
    end
end
