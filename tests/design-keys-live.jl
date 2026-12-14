# trigger: bge.ui.shortcuts.channel
# trigger: bge.ui.shortcuts.actions
include("designer-helpers.jl")
function guide(logtext)
    seen=collect(eachmatch(r"\[bge\.ui\.shortcuts\] helper=(\d+)",logtext()))
    isempty(seen) && return HWND(0)
    pid=parse(UInt32,last(seen).captures[1])
    h=HWND(0)
    while true
        h=ccall((:FindWindowExW,"user32"),HWND,(HWND,HWND,Cwstring,HWND),C_NULL,h,"BgeDesignKeys",C_NULL)
        h==C_NULL && return h
        owner=Ref{UInt32}()
        ccall((:GetWindowThreadProcessId,"user32"),UInt32,(HWND,Ref{UInt32}),h,owner)
        owner[]==pid && return h
    end
end
valid(h)=ccall((:IsWindow,"user32"),Cint,(HWND,),h)!=0
front()=ccall((:GetForegroundWindow,"user32"),HWND,())
styles(h)=ccall((:GetWindowLongPtrW,"user32"),Int,(HWND,Cint),h,-20)
function check_window(h,logtext)
    @assert waitfor(()->guide(logtext)!=C_NULL)
    g=guide(logtext)
    @test g!=h
    @test waitfor(()->styles(g)&0x08000000!=0)
    @test front()!=g
    g
end
@testset "Design key display" begin
    for renderer in (12,11)
        previous=Ref(HWND(0))
        worker(renderer) do h,session,logtext,dir
            @test action(section(h,"View"),"Shortcut overlay").checked
            @test guide(logtext)==C_NULL
            @test sendcmd(h,"add ball")
            key(h,Int('1'))
            g=check_window(h,logtext)
            previous[]=g
            @test waitfor(()->occursin("Select object 1",readtext(g)))
            @test styles(g)&0x80020==0x80020 # Layered + click through
            @test sendcmd(h,"vector 40 0")
            send(h,0x201,1,194 | (180 << 16))
            send(h,0x202,0,180 | (215 << 16))
            @test waitfor(()->occursin("Left drag  |  Change direction and speed",readtext(g)))
            key(h,0x26)
            @test waitfor(()->occursin("Up  |  Resize",readtext(g)))
            key(h,Int('D'))
            @test waitfor(()->occursin("D  |  Grow",readtext(g)))
            @test sendcmd(h,"menu run shortcuts.float")
            @test waitfor(()->visible(g) && styles(g)&0x80020==0)
            @test front()!=g
            key(h,0x26)
            key(h,Int('W'))
            @test waitfor(()->occursin("Increase speed",readtext(g)))
            text=readtext(g)
            field=child(h,42300)
            @test field!=C_NULL
            settext(field,"private example")
            key(field,Int('A'))
            key(field,0x78)
            sleep(.18)
            @test readtext(g)==text
            @test action(section(h,"View"),"Float shortcut window").checked
            if renderer==12
                worker(11) do h2,s2,log2,dir2
                    @test session!=s2
                    @test sendcmd(h2,"menu run shortcuts.float")
                    g2=check_window(h2,log2)
                    @test g2!=g
                    key(h2,0x26)
                    @test waitfor(()->occursin("Resize",readtext(g2)))
                    @test readtext(g)==text
                end
            end
            key(h,0x78) # F9 switches floating to off
            @test waitfor(()->!visible(g))
            @test action(section(h,"View"),"Hide shortcuts").checked
            key(h,0x78)
            @test waitfor(()->occursin("Shortcut overlay",readtext(g)))
            @test waitfor(()->!visible(g))
            @test sendcmd(h,"menu run shortcuts.float")
            @test waitfor(()->visible(g))
            @test sendcmd(h,"plugin import bge.piece.vector-ship")
            @test sendcmd(h,"player-ship create --id player_ship --shape vector-ship --lives lives --input-profile arrows-space --fire shot --hyperspace H")
            @test waitfor(()->!visible(g))
            key(h,0x26)
            @test !sendcmd(h,"menu run shortcuts.float")
            @test !visible(g)
        end
        @test waitfor(()->!valid(previous[]))
        worker(renderer;extra=["--studio"]) do h,session,logtext,dir
            @test waitfor(()->occursin("id=studio.kinematics min=",logtext()))
            @test sendcmd(h,"menu run shortcuts.float")
            g=check_window(h,logtext)
            @test waitfor(()->visible(g) && occursin("Shortcut window",readtext(g)))
            studio_key(h,Int('P'),()->occursin("P  |  Add points",readtext(g)))
            @test sendcmd(h,"inti map node add start 0.25 0.25")
            studio_key(h,Int('S'),()->occursin("Ctrl+S  |  Save",readtext(g));ctrl=true)
            @test length(readdir(joinpath(dir,"authoring")))==1
            renderer==12 && capture(g,"bge.ui.shortcuts.png")
            studio_key(h,Int('K'),()->occursin("K  |  3D Kinematics",readtext(g)))
            @assert waitfor(()->popup(h)!=C_NULL && popup(h)!=h)
            panel=popup(h)
            @test waitfor(()->occursin("11 of 51",readtext(child(panel,55019))))
            view=child(panel,55001)
            send(view,0x201,1,25 | (28 << 16))
            send(view,0x202,0,77 | (40 << 16))
            @test waitfor(()->occursin("Left drag  |  Orbit camera",readtext(g)))
            key(child(panel,55003),0x76)
            @test waitfor(()->occursin("F7  |  Step pose",readtext(g)))
            @test waitfor(()->occursin("12 of 51",readtext(child(panel,55019))))
            key(child(panel,55003),0x75)
            @test waitfor(()->occursin("Play poses",readtext(g)))
            key(child(panel,55003),0x75)
            @test waitfor(()->occursin("Pause poses",readtext(g)))
            send(g,0x10,0)
            @test waitfor(()->!valid(g))
            @test sendcmd(h,"menu run shortcuts.float")
            @test waitfor(()->guide(logtext)!=C_NULL && guide(logtext)!=g)
        end
    end
end
