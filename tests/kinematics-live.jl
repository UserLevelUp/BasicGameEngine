# trigger: bge.studio.kinematics.owner
# trigger: bge.studio.kinematics.workspace
include("designer-helpers.jl")
function inspect_pose(h,logtext)
    value=""
    @assert waitfor() do
        sendcmd(h,"opnode kinematics inspect") || return false
        rows=collect(eachmatch(r"\{\"actor\":\"[0-9.]+\"[^\r\n]*\}",logtext()))
        isempty(rows) && return false
        value=last(rows).match
        occursin("\"ready\":true",value)
    end
    value
end
token(s)=join(match(r"\"actor\":\"([0-9.]+)\",\"rev\":(\d+)",s).captures," ")
function lift_ankle(dlg)
    # Side view locks Z. Drag the inside of the gold ring 70px upwards.
    canvas=child(dlg,55001)
    r=Ref{NTuple{4,Int32}}()
    @assert ccall((:GetClientRect,"user32"),Cint,(HWND,Ref{NTuple{4,Int32}}),canvas,r)!=0
    w,h=r[][3:4]
    k=min(w/720,h/1080)
    x=round(Int,w/2+(parse(Float64,readtext(child(dlg,55009)))-100)*k)
    y=round(Int,h/2-(parse(Float64,readtext(child(dlg,55010)))-410)*k)
    send(canvas,0x201,1,x+(y<<16))
    send(canvas,0x200,1,x+((y-70)<<16))
    send(canvas,0x202,0,x+((y-70)<<16))
end
@testset "Kinematics" begin
    for renderer in (12,11)
        worker(renderer;extra=["--studio"]) do h,session,logtext,dir
            kin(s)=sendcmd(h,"opnode kinematics $s")
            snap()=inspect_pose(h,logtext)
            @test !kin("inspect")
            @test waitfor(()->occursin("id=studio.kinematics min=",logtext()))
            @test sendcmd(h,"opnode studio points")
            for cmd in ("node add start 0.25 0.25","node add middle 0.75 0.25","node add finish 0.75 0.75","path add start middle","path add middle finish","save before.intimap")
                @test sendcmd(h,"inti map $cmd")
            end
            key(h,Int('K'))
            @test waitfor(()->popup(h)!=h && popup(h)!=C_NULL)
            dlg=popup(h)
            click(id)=send(child(dlg,id),0xf5,0)
            txt(id)=readtext(child(dlg,id))
            @assert dlg!=h && visible(child(dlg,55001))
            @test waitfor(()->occursin("11 of 51",txt(55019)))
            @test txt(55006)=="Path 1 / 2"
            a=snap()
            @test occursin("\"root\":[3500,0,2500]",a)
            @test kin("describe")
            for view in ("side","front","top","orbit")
                @test kin("view $view")
                @test snap()==a
            end
            @test !kin("view nowhere")
            @test !kin("transport seek 52")
            @test !kin("transport edge 3")
            @test !kin("pose $(token(a)) fk 0 155 0")
            @test !kin("pose $(token(a)) ik 0 NaN 0")
            @test snap()==a
            @test kin("transport seek 25")
            b=snap()
            @test occursin("\"root\":[4900,0,2500]",b)
            @test !kin("pose $(token(a)) ik 20 90 0")
            @test waitfor(()->occursin("25 of 51",txt(55019)))
            @test !occursin("0/8 pads",txt(55014))
            if renderer==12
                capture(dlg,"kinematics.png")
            end
            @test kin("view side")
            sleep(.12)
            lift_ankle(dlg)
            @test waitfor(()->startswith(txt(55013),"IK"))
            @test parse(Float64,txt(55010))>170 && txt(55011)=="0.00"
            @test occursin("0/8 pads",txt(55014))
            click(55012)
            @test waitfor(()->startswith(txt(55013),"Recorded"))
            b=snap()
            @test kin("pose $(token(b)) ik 45 210 20")
            c=snap()
            @test occursin("\"ankle\":[45,210,20]",c) && occursin("\"depth\":[0,0,0,0,0,0,0,0]",c)
            @test !kin("pose $(token(b)) reset")
            @test waitfor(()->txt(55010)=="210.00")
            settext(child(dlg,55010),"190")
            click(1)
            @test occursin("\"ankle\":[45,190,20]",snap())
            @test kin("pose $(token(snap())) fk 25 48 12")
            @test occursin("\"angles\":[25,48,12]",snap())
            @test waitfor(()->startswith(txt(55013),"FK"))
            click(55012)
            @test last(split(snap(),"ready"))==last(split(b,"ready"))
            @test waitfor(()->startswith(txt(55013),"Recorded"))
            click(55005)
            @test occursin("\"root\":[7500,0,4900]",snap())
            click(55016)
            @test waitfor(()->occursin("31 of 51",txt(55019)))
            click(55039)
            @test waitfor(()->occursin("40 of 51",txt(55019)))
            click(55018)
            @test waitfor(()->occursin("41 of 51",txt(55019)))
            click(55016)
            @test waitfor(()->occursin("51 of 51",txt(55019)))
            @test !enabled(child(dlg,55031))
            click(55017)
            @test waitfor(()->!occursin("51 of 51",txt(55019)))
            @test !enabled(child(dlg,55009))
            @test !kin("pose $(token(snap())) reset")
            click(55017)
            @test waitfor(()->enabled(child(dlg,55009)))
            d=snap()
            settext(child(dlg,55009),"21")
            @test kin("transport step")
            @test waitfor(()->txt(55012)=="Reload")
            @test !enabled(child(dlg,1))
            click(55012)
            @test waitfor(()->txt(55012)=="Reset pose")
            @test !kin("pose $(token(d)) reset")
            send(dlg,0x10,0)
            @test !kin("inspect")
            @test sendcmd(h,"opnode studio advanced")
            @test "3D Kinematics..." in labels(section(h,"View"))
            @test sendcmd(h,"inti map save after.intimap")
            @test read(joinpath(dir,"before.intimap"))==read(joinpath(dir,"after.intimap"))
            @test sendcmd(h,"menu run kinematics.open")
            @test !kin("pose $(token(d)) reset")
            old=token(snap())
            @test sendcmd(h,"inti map node add extra 0.2 0.2")
            @test !kin("pose $old ik 50 200 0")
            @test old!=token(snap())
            @test sendcmd(h,"menu run features.kinematics")
            @test !kin("inspect")
            @test !sendcmd(h,"menu run kinematics.open")
            @test waitfor(()->!("3D Kinematics..." in labels(section(h,"View"))))
            @test waitfor(()->popup(h)==h || popup(h)==C_NULL)
        end
    end
end
