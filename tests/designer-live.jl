# trigger: bge.ui.menu.designer
include("designer-helpers.jl")
function token(h,logtext)
    @test sendcmd(h,"opnode designer inspect")
    obj=last(collect(eachmatch(r"\"id\":\"([0-9.]+)\",\"rev\":\"(\d+)\",\"slot\":1",logtext())))
    join(obj.captures," ")
end
@testset "Scene and Inspector" begin
    for renderer in (12,11)
        worker(renderer) do h,session,logtext,dir
            @test sendcmd(h,"opnode designer describe")
            @test occursin("field=value",logtext())
            @test sendcmd(h,"menu run designer.open")
            dlg=popup(h)
            @test dlg!=h && visible(child(dlg,54001))
            @test !enabled(child(dlg,54010))
            send(child(dlg,54002),0xf5,0)
            @test enabled(child(dlg,54010))
            @test readtext(child(dlg,54010))=="180"
            a=token(h,logtext)
            @test !sendcmd(h,"opnode designer set $a x=225 radius=1")
            @test !sendcmd(h,"opnode designer set $a vx=NaN")
            @test !sendcmd(h,"opnode designer set $a x=220 x=230")
            @test !sendcmd(h,"opnode designer set $a rgb=FF33")
            @test sendcmd(h,"opnode designer set $a x=230 y=260 vx=40 vy=0 radius=30 rgb=DD4411 arrow=steer")
            @test !sendcmd(h,"opnode designer set $a x=245")
            @test waitfor(()->readtext(child(dlg,54010))=="230")
            @test readtext(child(dlg,54015))=="DD4411"
            settext(child(dlg,54011),"285")
            @test endswith(readtext(child(dlg,54019))," y=285")
            send(child(dlg,1),0xf5,0)
            @test occursin("Applied to object 1",readtext(child(dlg,54018)))
            @test sendcmd(h,"scene status")
            @test occursin("slot=1 x=230 y=285 vx=40 vy=0",logtext())
            settext(child(dlg,54013),"65")
            @test sendcmd(h,"vector 10 0")
            @test waitfor(()->!enabled(child(dlg,1)))
            @test readtext(child(dlg,54013))=="65"
            send(child(dlg,54017),0xf5,0)
            @test readtext(child(dlg,54013))=="10"
            b=token(h,logtext)
            @test sendcmd(h,"add ball 2")
            @test !sendcmd(h,"opnode designer set $b vy=50")
            @test sendcmd(h,"opnode designer select "*first(split(b)))
            @test sendcmd(h,"add ball 1")
            @test !sendcmd(h,"opnode designer select "*first(split(b)))
            @test waitfor(()->enabled(child(dlg,54003)))
            send(child(dlg,54003),0xf5,0)
            @test !enabled(child(dlg,54010))
            @test !sendcmd(h,"opnode designer set $b vx=77")
            send(child(dlg,54003),0xf5,0)
            @test enabled(child(dlg,54010))
            @test sendcmd(h,"menu run features.designer")
            @test !sendcmd(h,"menu run designer.open")
            @test !sendcmd(h,"opnode designer inspect")
            @test waitfor(()->!visible(dlg))
        end
    end
end
