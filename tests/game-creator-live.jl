# trigger: bge.ui.menu.new-game
include("menu-helpers.jl")
post(h,msg,w=0,l=0)=ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),h,msg,w,l)
popup(h)=ccall((:GetWindow,"user32"),HWND,(HWND,UInt32),h,6)
function key(h,k)
    post(h,0x100,UInt(k),1)
    post(h,0x101,UInt(k),1)
end
enabled(h)=ccall((:IsWindowEnabled,"user32"),Cint,(HWND,),h)!=0
function focused(h)
    info=zeros(UInt32,18)
    info[1]=sizeof(info)
    tid=ccall((:GetWindowThreadProcessId,"user32"),UInt32,(HWND,HWND),h,C_NULL)
    ok=ccall((:GetGUIThreadInfo,"user32"),Cint,(UInt32,Ptr{UInt32}),tid,info)
    ok!=0 && HWND(reinterpret(UInt,info)[3])==h
end
function modal(h,group,name)
    post(h,0x111,action(section(h,group),name).id)
    waitfor(()->!enabled(h) && popup(h)!=C_NULL && popup(h)!=h && ccall((:IsWindowVisible,"user32"),Cint,(HWND,),popup(h))!=0) || error("Missing $name")
    popup(h)
end
function editor(h)
    waitfor(()->child(popup(h),52001)!=C_NULL) || error("No layout editor")
    popup(h)
end
function settext(h,s)
    @assert ccall((:SendMessageW,"user32"),Int,(HWND,UInt32,UInt,Cwstring),h,12,0,s)!=0
end
function capture(h,file)
    haskey(ENV,"BGE_GUIDE_DIR") || return
    out=joinpath(ENV["BGE_GUIDE_DIR"],file)
    ccall((:SetWindowPos,"user32"),Cint,(HWND,HWND,Cint,Cint,Cint,Cint,UInt32),h,HWND(typemax(UInt)),10,10,0,0,1)
    sleep(.22)
    p=Ref((Int32(0),Int32(0)))
    rect=Ref{NTuple{4,Int32}}()
    @assert ccall((:GetClientRect,"user32"),Cint,(HWND,Ref{NTuple{4,Int32}}),h,rect)!=0
    ccall((:ClientToScreen,"user32"),Cint,(HWND,Ref{NTuple{2,Int32}}),h,p)
    x,y=p[]
    w,b=rect[][3:4]
    for pt in [(x+Int32(5),y+Int32(5)),(x+w-Int32(5),y+b-Int32(5)),(x+w÷Int32(2),y+b÷Int32(2))]
        @assert ccall((:GetAncestor,"user32"),HWND,(HWND,UInt32),ccall((:WindowFromPoint,"user32"),HWND,(NTuple{2,Int32},),pt),2)==h
    end
    ps = "Add-Type -AssemblyName System.Drawing; \$im=[Drawing.Bitmap]::new($w,$b); \$g=[Drawing.Graphics]::FromImage(\$im); \$g.CopyFromScreen($x,$y,0,0,\$im.Size); \$im.Save(\$env:BGE_SHOT, [Drawing.Imaging.ImageFormat]::Png); \$g.Dispose(); \$im.Dispose()"
    run(addenv(`pwsh -NoProfile -Command $ps`,"BGE_SHOT"=>out))
end

@testset "Create, fly and edit" begin
    for renderer in (12,11)
        worker(renderer) do h,session,logtext,dir
            file=joinpath(dir,"Games","Game-Orbit-Rush.commands")
            @test !("Edit Layout..." in labels(section(h,"Game")))
            modal(h,"File","New Game...")
            dlg=editor(h)
            title=child(dlg,52002)
            @test readtext(title)=="Orbit Rush"
            settext(title,"../bad")
            send(dlg,0x111,52007)
            @test occursin("title",readtext(child(dlg,52008)))
            @test !isfile(file)
            settext(title,"Orbit Rush")
            send(child(dlg,52004),0xf5,0)
            # Exercise the dialog mnemonic (Alt+L) without stealing system keyboard input.
            post(title,0x106,UInt('l'),1<<29)
            map=child(dlg,52001)
            @test waitfor(()->focused(map))
            for k in ('D','D','S',0x20)
                key(map,k)
            end
            @test waitfor(()->occursin("updated",readtext(child(dlg,52008))))
            renderer==12 && capture(dlg,"orbit-layout.png")
            key(map,13)
            pidpattern=r"\[bge.ui.menu.new-game\] player pid=(\d+) layout=NQTWC"
            waitfor(()->occursin(pidpattern,logtext())) || error(last(logtext(),1800))
            pid=parse(UInt32,match(pidpattern,logtext())[1])
            player=HWND(0)
            try
                @test isfile(file)
                @test startswith(read(file,String),"# BGE-ORBIT-1 1 1 1 NQTWC Orbit Rush")
                @test waitfor(()->window(pid)!=C_NULL)
                player=window(pid)
                @test bar(player)==C_NULL
                waitfor(()->occursin("BgePlayerRuntime] script=",logtext())) || error(last(logtext(),1800))
                @test !occursin("BgePlayerRuntime] command-failed",logtext())
                @test count("DirectX$(renderer)BouncingBallRenderer] initialized",logtext())>=2
                @test visible(child(h,101))
                @test occursin("Orbit Rush opened | Enter to play | Players: 1 | DX$renderer",statusline(h))
                @test all(s->occursin(s,statusline(h)),("FPS:","Instances:","Privilege:"))
                @test timedwait(()->occursin("Orbit Rush | Ready - Enter to play | DX$renderer",readtext(player)),4)==:ok
                key(player,13)
                waitfor(()->occursin("wave=1 layout=NQTWC spawned=5",logtext())) || error(last(logtext(),1800))
                @test timedwait(()->occursin("Playing | Wave 1 | DX$renderer",readtext(player)),4)==:ok
                renderer==12 && capture(player,"orbit-play.png")
                for k in ('D','W','S','A',0x20)
                    key(player,k)
                    sleep(.06)
                end
                @test waitfor(()->occursin("ShipInput] DOWN key=87",logtext()))
                @test occursin("ShipInput] DOWN key=68",logtext())
                @test occursin("fire shot object",logtext())
                if renderer==12 && haskey(ENV,"BGE_GUIDE_DIR")
                    cp(file,joinpath(ENV["BGE_GUIDE_DIR"],basename(file));force=true)
                end
            finally
                player!=C_NULL && post(player,0x10)
                @test waitfor(()->window(pid)==C_NULL)
            end
            @test timedwait(()->occursin("Orbit Rush closed | DX$renderer",statusline(h)),4)==:ok
            @test "Play Orbit Rush" in labels(section(h,"Game"))
            modal(h,"Game","Edit Layout...")
            dlg=editor(h)
            map=child(dlg,52001)
            @test waitfor(()->focused(map))
            for k in (0x27,0x27,0x28,0x20)
                key(map,k)
            end
            @test waitfor(()->occursin("updated",readtext(child(dlg,52008))))
            post(dlg,0x111,52007)
            # ReplaceFileW holds the destination until the modal save finishes.
            @test waitfor(()->enabled(h))
            @test occursin("--layout NQTW ",read(file,String))
            @test waitfor(()->occursin("Saved Game-Orbit-Rush.commands",statusline(h)))
            send(h,0x111,action(section(h,"Game"),"Play Orbit Rush").id)
            again=r"player pid=(\d+) layout=NQTW\s"
            waitfor(()->occursin(again,logtext())) || error(last(logtext(),1000))
            pid=parse(UInt32,match(again,logtext())[1])
            @test waitfor(()->window(pid)!=C_NULL)
            player=window(pid)
            try
                @test waitfor(()->count("BgePlayerRuntime] script=",logtext())>=2)
                key(player,13)
                @test waitfor(()->occursin("wave=1 layout=NQTW spawned=4",logtext()))
            finally
                post(player,0x10)
                @test waitfor(()->window(pid)==C_NULL)
            end
            modal(h,"File","New Game...")
            post(editor(h),0x111,52007)
            @test waitfor(()->isfile(joinpath(dir,"Games","Game-Orbit-Rush-2.commands")))
            @test waitfor(()->enabled(h))
            picker=modal(h,"File","Open Game...")
            @test waitfor(()->child(picker,1148)!=C_NULL)
            settext(child(picker,1148),file)
            post(picker,0x111,1)
            dlg=editor(h)
            @test readtext(child(dlg,52009))==file
            send(child(dlg,52005),0xf5,0)
            post(dlg,0x111,52007)
            # ReplaceFileW holds the destination until the modal save finishes.
            @test waitfor(()->enabled(h))
            @test !occursin("ufo create",read(file,String))
            modal(h,"Game","Game Settings...")
            dlg=editor(h)
            open(io->println(io,"# external change"),file,"a")
            send(dlg,0x111,52007)
            @test occursin("changed on disk",readtext(child(dlg,52008)))
            @test occursin("external change",read(file,String))
            post(dlg,0x111,2)
            @test waitfor(()->enabled(h))
        end
    end
end
