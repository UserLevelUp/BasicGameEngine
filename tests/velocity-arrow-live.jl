# trigger: bge.ui.menu.velocity
include("menu-helpers.jl")

# Each fresh Basic Balls worker starts slot 1 at (180, 180), radius 28.
# Route client coordinates through the worker's own message handler.
function pointer_event(h, msg, x, y)
    send(h, msg, msg == 0x202 ? 0 : 1, x | (y << 16))
end
down(h,x,y) = pointer_event(h,0x201,x,y)
move_tip(h,x,y) = pointer_event(h,0x200,x,y)
up(h,x,y) = pointer_event(h,0x202,x,y)
velocity(h) = (parse(Int,readtext(child(h,42004))), parse(Int,readtext(child(h,42005))))

@testset "Selected ball velocity arrow" begin
    for renderer in (12,11)
        @testset "DX$renderer" begin
            worker(renderer) do h,session,logtext,dir
                @test sendcmd(h,"add ball 1")
                @test sendcmd(h,"vector 40 0")  # tip 14 px from center
                down(h,194,180)
                up(h,195,181)                  # click jitter keeps the vector
                @test velocity(h)==(40,0)
                @test !occursin("drag-vector",logtext())

                down(h,194,180)
                send(h,0x200,0,310 | (330 << 16))  # hover without left button
                @test velocity(h)==(40,0)
                move_tip(h,180,215)
                @test velocity(h)==(0,100)
                move_tip(h,110,180)           # same press, new angle and speed
                @test velocity(h)==(-200,0)
                up(h,180,187)
                @test velocity(h)==(0,20)
                @test count("drag-vector",logtext())==1

                @test sendcmd(h,"vector 0 0")
                down(h,180,180)
                up(h,250,180)
                @test velocity(h)==(200,0)
                @test sendcmd(h,"vector 200 0")
                down(h,250,180)               # ordinary external tip
                up(h,180,250)
                @test velocity(h)==(0,200)

                @test sendcmd(h,"vector 40 0")
                down(h,156,180)               # body away from the tip
                up(h,100,180)
                @test velocity(h)==(40,0)
                down(h,194,180)
                @test sendcmd(h,"add ball 1") # replaced under capture
                up(h,250,180)
                @test velocity(h)==(40,0)

                down(h,194,180)
                send(h,0x1f,0)                 # WM_CANCELMODE
                move_tip(h,270,180)
                up(h,270,180)
                @test velocity(h)==(40,0)
                down(h,194,180)
                @test sendcmd(h,"select none")
                up(h,250,180)
                @test sendcmd(h,"select 1")
                @test velocity(h)==(40,0)

                # Mouse selection restores keyboard focus. Only the Rotate
                # mode changes velocity with WASD. The arrows choose mode/rate.
                down(h,194,180)
                up(h,194,180)
                send(h,0x100,0x26)             # Up
                @test readtext(child(h,42014))=="Resize 1x"
                send(h,0x100,0x26)
                send(h,0x100,0x27)             # Right
                @test readtext(child(h,42014))=="Rotate 2x"
                @test velocity(h)==(40,0)
                send(h,0x100,Int('W'))
                @test velocity(h)==(80,0)
                send(h,0x100,Int('D'))
                @test velocity(h)==(79,14)
                send(h,0x100,0x25)             # Left
                send(h,0x100,0x28)             # Down
                @test readtext(child(h,42014))=="Resize 1x"

                @test sendcmd(h,"add ball 2")
                @test sendcmd(h,"vector 1 40 0")
                down(h,204,190)               # another ball overlaps the tip
                up(h,250,200)
                @test occursin("mouse-select slot=2",logtext())
                @test velocity(h)==(170,-122)
            end

            worker(renderer) do h,session,logtext,dir
                @test sendcmd(h,"add ball 1")
                @test sendcmd(h,"vector 0 0")
                @test sendcmd(h,"menu run scene.play")
                down(h,180,180)
                up(h,250,215)
                @test occursin("drag-vector slot=1 vx=200 vy=100",logtext())
                @test !action(section(h,"Animation"),"Step one frame").enabled
                @test sendcmd(h,"menu run scene.stop")
            end
        end
    end
end
