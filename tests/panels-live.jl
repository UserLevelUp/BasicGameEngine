# trigger: bge.ui.panels.inspector
# trigger: bge.ui.panels.projects
include("designer-helpers.jl")

# Exercise dialog routing without sending keystrokes to the desktop.
function press_enter(dlg,id)
    control=child(dlg,id)
    send(dlg,0x28,UInt(control),1) # WM_NEXTDLGCTL
    @test focused(control)
    key(control,13)
end

@testset "Object and project panels" begin
    for renderer in (12,11)
        worker(renderer) do h,session,logtext,dir
            @test sendcmd(h,"menu run designer.open")
            dlg=popup(h)
            field(id)=child(dlg,id)
            note()=readtext(field(54018))
            @test !visible(field(54019)) && visible(field(54022))
            @test !enabled(field(54017))
            send(field(54002),0xf5,0)
            @test occursin("1 object ",readtext(field(54000)))
            @test occursin("Object 1",readtext(field(54005)))
            @test visible(field(54021))
            settext(field(54012),"1")
            @test occursin("8 to 160",note()) && !enabled(field(1))
            settext(field(54012),"30")
            settext(field(54015),"12XX34")
            @test occursin("six hex",note()) && !enabled(field(1))
            settext(field(54015),"4DE2C9")
            @test enabled(field(1)) && !enabled(field(54001))
            press_enter(dlg,54020)
            @test waitfor(()->visible(field(54019)))
            @test !visible(field(54022))
            @test endswith(readtext(field(54019)),"radius=30 rgb=4DE2C9")
            @test occursin("Unsaved",note())
            press_enter(dlg,54012)
            @test waitfor(()->occursin("Applied to object 1",note()))
            @test !enabled(field(1)) && enabled(field(54001))
            send(field(54020),0xf5,0)
            @test !visible(field(54019))
            settext(field(54013),"99")
            @test sendcmd(h,"vector 10 0")
            @test waitfor(()->occursin("Object changed",note()))
            settext(field(54013),"98")
            @test !enabled(field(1))
            send(dlg,0x111,1) # A stale draft cannot force Apply.
            @test readtext(field(54013))=="98"
            send(field(54017),0xf5,0)
            @test readtext(field(54013))=="10"
            settext(field(54013),"99")
            send(dlg,0x10,0)
            @test visible(dlg) && occursin("Discard",note())
            @test readtext(field(54013))=="99"
            settext(field(54013),"88")
            @test !occursin("Discard",readtext(field(54017)))
            send(dlg,0x111,2)
            send(field(54017),0xf5,0)
            @test !visible(dlg)
            @test sendcmd(h,"menu run designer.open")
            dlg=popup(h)
            @test readtext(field(54013))=="10"
            send(dlg,0x10,0)

            dlg=modal(h,"File","New Level Game...")
            @test waitfor(()->visible(field(53003)))
            for tool in (2,4,8,0,1,5,6,7,3)
                send(field(53003),0x14e,tool) # CB_SETCURSEL
                send(dlg,0x111,0x10000+53003)
                @test all(id->visible(field(id))==(tool in (3,4,8)),(53004,53024))
                @test all(id->visible(field(id))==(tool in (3,8)),(53005,53006,53025))
                @test !isempty(readtext(field(53026)))
            end
            settext(field(53002),"")
            send(dlg,0x111,53008)
            @test focused(field(53002)) && occursin("title",readtext(field(53007)))
            settext(field(53002),"Panel Test")
            press_enter(dlg,53008)
            @test waitfor(()->enabled(h))
            @test isfile(joinpath(dir,"Games","Game-Panel-Test.bgelevel"))
            @test !occursin("player pid=",logtext())

            dlg=modal(h,"File","New Game...")
            @test waitfor(()->readtext(field(52002))=="Orbit Rush")
            settext(field(52002),"bad/name")
            send(dlg,0x111,52007)
            @test focused(field(52002)) && occursin("title",readtext(field(52008)))
            settext(field(52002),"Rocks Test")
            press_enter(dlg,52007)
            @test waitfor(()->enabled(h))
            @test isfile(joinpath(dir,"Games","Game-Rocks-Test.commands"))
            @test !occursin("player pid=",logtext())
        end
    end
end
