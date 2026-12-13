# trigger: bge.ui.menu.opnodes
include("menu-helpers.jl")
@testset "Active engine menus" begin
    for renderer in (12,11)
        worker(renderer) do h,session,logtext,dir
            @test labels(bar(h))==["File","Edit","Scene","Level","Animation","Physics","Game","View","Tools","Help"]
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
            @test startswith(statusline(h),"Failed:")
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
                @test count(==("New Game..."),labels(section(main,"File")))==1
                @test count(==("Open Game..."),labels(section(main,"File")))==1
                add=action(section(main,"Scene"),"Add ball")
                send(main,0x111,add.id)
                @test visible(child(main,101))
                @test occursin("Instances:",statusline(main))
                @test startswith(statusline(main),"Add ball | Sent to ")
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
