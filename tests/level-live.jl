# trigger: bge.ui.menu.level.verify
include("designer-helpers.jl")

# Read the native bar without requesting WM_INITMENUPOPUP. A controller
# cannot pass this check by filling placeholders on the first click.
branch(m,s)=sub(m,findfirst(==(s),labels(m))-1)
features(h)=branch(section(h,"Tools"),"Features")
toggle(h,s)=send(h,0x111,action(features(h),s).id)

@testset "Desktop menu before first click" begin
    mktempdir() do dir
        settings=joinpath(dir,"settings.ini")
        for attempt=1:2
            session="level-menu-$(time_ns())"
            path=joinpath(dir,"BasicGameEngine.log")
            logtext()=isfile(path) ? read(path,String) : ""
            start=length(logtext())
            cmd=Cmd(`$exe --editor --session $session`;dir=dir)
            p=run(addenv(cmd,"BGE_SETTINGS_PATH"=>settings,"BGE_GAMES_DIR"=>"Games");wait=false)
            scene()=match(r"scene pid=(\d+)",last(logtext(),max(0,length(logtext())-start)))
            try
                @test waitfor(()->window(getpid(p))!=C_NULL && "Tools" in labels(bar(window(getpid(p)))))
                h=window(getpid(p))
                if attempt==1
                    @test waitfor(()->"Add ball" in labels(branch(bar(h),"Scene")))
                    @test "New Level Game..." in labels(branch(bar(h),"File"))
                    @test "Place Pressure plate..." in labels(branch(bar(h),"Level"))
                    @test "New marble demo" in labels(branch(bar(h),"Physics"))
                    @test "Footfall - stone and switch" in labels(branch(bar(h),"Physics"))
                    @test scene()!==nothing
                    for name in ("Level designer","Fuzzball collisions","Start scene worker on launch")
                        @test action(features(h),name).checked
                        toggle(h,name)
                        @test waitfor(()->!action(features(h),name).checked)
                    end
                    @test !("New marble demo" in labels(section(h,"Physics")))
                    other=window(parse(Int,scene().captures[1]))
                    @test waitfor(()->!("Level" in labels(bar(other))))
                    toggle(other,"Level designer")
                    @test waitfor(()->"Level" in labels(bar(h)))
                    dlg=modal(h,"File","New Level Game...")
                    @test child(dlg,53001)!=C_NULL
                    post(dlg,0x111,2)
                    @test waitfor(()->enabled(h))
                    toggle(h,"Level designer")
                    @test waitfor(()->!("Level" in labels(bar(h))))
                else
                    @test waitfor(()->"New Game..." in labels(branch(bar(h),"File")))
                    @test scene()===nothing
                    @test "Start game loop" in labels(branch(bar(h),"File"))
                    @test !action(features(h),"Level designer").checked
                end
                @test !("Level" in labels(bar(h)))
                @test !("New Level Game..." in labels(section(h,"File")))
                @test "Footfall - stone and switch" in labels(section(h,"Physics"))
                if attempt==2
                    toggle(h,"Level designer")
                    @test waitfor(()->"Level" in labels(bar(h)))
                    @test "New Level Game..." in labels(section(h,"File"))
                    toggle(h,"Sample games")
                    @test waitfor(()->"New Space Rocks game..." in labels(section(h,"Game")))
                    toggle(h,"Space Rocks projects")
                    @test waitfor(()->!("Game" in labels(bar(h))))
                    @test !("New Game..." in labels(section(h,"File")))
                    toggle(h,"Footfall demo")
                    @test waitfor(()->!("Physics" in labels(bar(h))))
                    toggle(h,"Fuzzball collisions")
                    @test waitfor(()->"Physics" in labels(bar(h)))
                end
            finally
                m=scene()
                if m!==nothing
                    pid=parse(Int,m.captures[1])
                    waitfor(()->window(pid)!=C_NULL) && post(window(pid),0x10)
                    @test waitfor(()->window(pid)==C_NULL)
                end
                process_running(p) && kill(p)
                wait(p)
            end
        end
    end
end

@testset "Compose and finish a two-room game" begin
    for renderer in (12,11)
        worker(renderer) do h,session,logtext,dir
            file=joinpath(dir,"Games","Game-Lumen-Vault.bgelevel")
            @test !action(section(h,"Level"),"Play saved game").enabled
            dlg=modal(h,"Level","Place Pressure plate...")
            map=child(dlg,53001)
            @test map!=C_NULL
            @test length(labels(sub(bar(dlg),0)))==9
            note()=readtext(child(dlg,53007))
            @test occursin("Player",note())
            key(map,'D');key(map,'D')
            @test waitfor(()->occursin("Pressure plate",note()))
            send(dlg,0x111,53022)
            renderer==12 && capture(dlg,"level-designer.png")
            # Remove the existing sensor, validate, then rebuild it from the Add menu.
            key(map,0x2e)
            @test waitfor(()->occursin("Stone",note()))
            send(dlg,0x111,53008)
            @test occursin("Match each door",note())
            @test !isfile(file)
            send(dlg,0x111,53016)
            @test occursin("Pressure plate",note())
            send(dlg,0x111,53017)
            @test occursin("Stone",note())
            send(dlg,0x111,53103)
            send(child(dlg,53005),0x14e,2)
            send(dlg,0x111,0x10000+53005)
            key(map,0x20)
            @test waitfor(()->occursin("Pressure plate",note()))
            send(dlg,0x111,53013)
            @test readtext(child(dlg,53015))=="Room 2 / 2"
            send(dlg,0x111,53008)
            @test waitfor(()->isfile(file) && enabled(h))
            @test occursin("3020",read(file,String))
            @test action(section(h,"Level"),"Play Lumen Vault").enabled
            if renderer==12 && haskey(ENV,"BGE_GUIDE_DIR")
                cp(file,joinpath(ENV["BGE_GUIDE_DIR"],basename(file)),force=true)
            end
            picker=modal(h,"File","Open Level Game...")
            @test waitfor(()->child(picker,1148)!=C_NULL)
            settext(child(picker,1148),file)
            post(picker,0x111,1)
            @test waitfor(()->child(popup(h),53001)!=C_NULL)
            dlg=popup(h)
            @test readtext(child(dlg,53015))=="Room 1 / 2"
            post(dlg,0x111,1)
            pattern=r"level\] player pid=(\d+)"
            waitfor(()->occursin(pattern,logtext())) || error(last(logtext(),600))
            pid=parse(Int,match(pattern,logtext()).captures[1])
            @test waitfor(()->window(pid)!=C_NULL)
            player=window(pid)
            try
                @test bar(player)==C_NULL
                @test waitfor(()->occursin("PRESS ENTER TO START | DX$renderer",readtext(player)))
                key(player,13)
                @test waitfor(()->occursin("signal=0 PLAYING",logtext()))
                function move(n)
                    for i in 1:n
                        key(player,'D');sleep(.25)
                    end
                end
                move(2)
                @test occursin("cell=51 remaining=1 signal=0",logtext())
                @test !occursin("signal=1",logtext())
                key(player,'E')
                @test waitfor(()->occursin("cell=51 remaining=1 signal=1",logtext()))
                renderer==12 && capture(player,"level-play.png")
                move(7)
                @test occursin("cell=58 remaining=0 signal=0 ROOM CLEAR",logtext())
                key(player,13)
                @test waitfor(()->occursin("room=2 cell=49",logtext()))
                move(9)
                @test occursin("VAULT CLEARED",logtext())
            finally
                player!=C_NULL && post(player,0x10)
                @test waitfor(()->window(pid)==C_NULL)
            end
            dlg=modal(h,"Level","Level Designer...")
            write(file,"external change")
            send(dlg,0x111,53008)
            @test occursin("changed on disk",note())
            @test read(file,String)=="external change"
            post(dlg,0x111,2)
            @test waitfor(()->enabled(h))
        end
    end
end
