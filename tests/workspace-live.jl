# trigger: bge.ui.workspace.controller
# trigger: bge.ui.workspace.tools
include("designer-helpers.jl")
function rect(h)
    r=Ref{NTuple{4,Int32}}()
    @assert ccall((:GetWindowRect,"user32"),Cint,(HWND,Ref{NTuple{4,Int32}}),h,r)!=0
    r[]
end
function resize(h,w,height)
    @assert ccall((:SetWindowPos,"user32"),Cint,(HWND,HWND,Cint,Cint,Cint,Cint,UInt32),h,C_NULL,0,0,w,height,0x16)!=0
end
function separated(h,ids)
    shown=[rect(child(h,id)) for id in ids if visible(child(h,id))]
    l,t,r,b=rect(h)
    all(a->a[1]>=l && a[2]>=t && a[3]<=r && a[4]<=b,shown) &&
        all(a[3]<=z[1] || z[3]<=a[1] || a[4]<=z[2] || z[4]<=a[2] for (i,a) in enumerate(shown) for z in shown[i+1:end])
end
function click(h,id)
    control=child(h,id)
    @assert control!=C_NULL && visible(control) && enabled(control) "inactive control $id"
    send(control,0xf5,0)
end
function controller_session(renderer)
    mktempdir() do dir
        session="panels-$(time_ns())"
        procs=Base.Process[]
        function launch(extra...)
            args=Cmd([exe,"--session",session,"--show-workers","--renderer",renderer,extra...])
            cmd=Cmd(addenv(args,"BGE_SETTINGS_PATH"=>joinpath(dir,"settings.ini"),"BGE_GAMES_DIR"=>"Games");dir=dir)
            p=run(cmd;wait=false)
            push!(procs,p)
            @assert waitfor(()->window(getpid(p))!=C_NULL)
            window(getpid(p))
        end
        try
            h=launch()
            @assert waitfor(()->"Window" in labels(bar(h)) && visible(child(h,56010)))
            @test !enabled(child(h,56044))
            @test readtext(child(h,56020))=="Launch"
            @test !visible(child(h,42402))
            @test child(h,42927)==C_NULL
            ids=[56010:56013;56020:56025;56030:56035;56044;56045;42400:42405;42800:42805;42300:42302;42900]
            @test separated(h,ids)
            resize(h,570,575)
            @test separated(h,ids)
            resize(h,996,780)
            for (id,field) in [(56010,53001),(56012,52001)]
                post(child(h,id),0xf5,0)
                @assert waitfor(()->!enabled(h)&&popup(h)!=C_NULL&&child(popup(h),field)!=C_NULL)
                @test visible(child(popup(h),field))
                post(popup(h),0x10)
                @assert waitfor(()->enabled(h))
            end
            game=launch("--worker","bge.game-loop")
            audio=launch("--worker","bge.sound")
            @test waitfor(()->enabled(child(h,56044))&&enabled(child(h,56035)))
            @test visible(child(audio,56048)) && !visible(child(audio,42001))
            @test child(audio,42200)==C_NULL
            click(h,42405)
            @test occursin("Sound",readtext(child(h,42900)))
            click(h,42400)
            @test occursin("Game Loop",readtext(child(h,42900)))
            @test separated(h,ids)
            renderer=="dx12" && capture(h,"workspace-controller.png")
            click(h,56044)
            waitfor(()->child(popup(game),54001)!=C_NULL) || error("Inspector failed: $(readtext(child(h,42302))) / $(last(read(joinpath(dir,"BasicGameEngine.log"),String),1100))")
            @test visible(child(popup(game),54001))
            send(popup(game),0x10,0)
            click(h,56030)
            @test waitfor(()->!visible(child(h,42300)) && visible(game))
            @test sendcmd(game,"add ball")
            @test visible(child(game,56040))
            @test visible(child(game,101)) && visible(child(h,101))
            @test ccall((:GetParent,"user32"),HWND,(HWND,),game)==h
        finally
            for p in reverse(procs)
                process_running(p)&&kill(p)
                wait(p)
            end
        end
    end
end
@testset "Controller workspace" begin
    for r in ["dx12","dx11"]
        controller_session(r)
    end
end
@testset "Worker tool panels" begin
    for renderer in [12,11]
        worker(renderer) do h,s,logtext,dir
            @test visible(child(h,56040))
            @test all(child(h,id)==C_NULL for id in [42100,42200,42930,42931,42932,42003])
            @test !enabled(child(h,42002))
            key(h,0x09) # Tab focuses the first visible tool.
            @test waitfor(()->focused(child(h,56040)))
            key(child(h,56040),0x09)
            @test waitfor(()->focused(child(h,56041)))
            key(child(h,56041),0x20)
            @test waitfor(()->visible(child(h,42004)))
            key(child(h,56041),0x1b)
            @test waitfor(()->focused(h))
            click(h,56040)
            click(h,42001)
            @test waitfor(()->enabled(child(h,42002)))
            @test occursin("action=scene.add result=ok",logtext())
            renderer==12 && capture(h,"workspace-scene.png")
            click(h,42002)
            @test visible(child(h,42012)) && !visible(child(h,42002))
            click(h,42012)
            click(h,56046)
            @test occursin("action=scene.step result=ok",logtext())
            @test sendcmd(h,"menu run features.designer")
            @test waitfor(()->!visible(child(h,56044)))
            @test sendcmd(h,"menu run features.designer")
            @test waitfor(()->visible(child(h,56044)))
            click(h,56041)
            @test !visible(child(h,42001)) && visible(child(h,42004))
            settext(child(h,42004),"33")
            settext(child(h,42005),"oops")
            click(h,42006)
            @test occursin("number",readtext(child(h,42302)))
            settext(child(h,42005),"-42")
            key(child(h,42005),13)
            @test waitfor(()->readtext(child(h,42302))=="Velocity applied")
            @test sendcmd(h,"opnode designer inspect")
            @test occursin("\"vx\":33,\"vy\":-42",logtext())
            renderer==12 && capture(h,"workspace-motion.png")
            click(h,56042)
            for (i,value) in enumerate([18,52,86])
                settext(child(h,42006+i),string(value))
            end
            click(h,42010)
            @test sendcmd(h,"opnode designer inspect")
            @test occursin("123456",logtext())
            resize(h,388,530)
            ids=[56040:56047;42001:42014;42300:42302;42910:42915;42938]
            for i in 0:3
                click(h,56040+i)
                @test separated(h,ids)
            end
            @test visible(child(h,42914))
            click(h,42914)
            @test occursin("player",lowercase(readtext(child(h,42302))))
            @test sendcmd(h,"asteroid game")
            @test waitfor(()->!visible(child(h,56040)) && visible(child(h,56050)))
            @test !visible(child(h,42006))
            click(h,56050)
            @test waitfor(()->visible(child(h,56040))&&!visible(child(h,56050)))
        end
        worker(renderer;extra=["--studio"]) do h,s,logtext,dir
            @test waitfor(()->occursin("id=studio.kinematics min=",logtext()))
            @test !visible(child(h,56040))
            key(h,0x79) # F10 enters the full editor.
            @test waitfor(()->visible(child(h,56040))&&visible(child(h,42001)))
            click(h,56042)
            @test visible(child(h,42007))
            key(h,0x79)
            @test waitfor(()->!visible(child(h,42007))&&!visible(child(h,56042)))
        end
    end
end
