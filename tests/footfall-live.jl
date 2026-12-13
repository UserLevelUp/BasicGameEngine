# trigger: bge.physics.fuzzball.footfall.demo
include("menu-helpers.jl")
function key(h,k,down)
    @assert ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),h,down ? 0x100 : 0x101,UInt(k),1)!=0
end
function tap(h,k)
    key(h,k,true)
    key(h,k,false)
end
function times(rows)
    v=sort([parse(Float64,row.captures[end]) for row in rows])
    isempty(v) && error("no timing samples")
    (v[cld(length(v),2)],v[ceil(Int,0.95*length(v))])
end
const fixture=readlines(joinpath(root,"docs","bge.physics.fuzzball.footfall.reference.events.csv"))[2:end]
const expected=[("heel-down",128,0),("plate-down",256,1),("heel-up",496,1),("plate-up",768,0)]
const tag="[bge.physics.fuzzball.footfall] "
const events=r"footfall\] (heel-down|heel-up|plate-down|plate-up) ms=(\d+) pose=\d+ door=(\d+)"
const results=["renderer,scene,raw,events,duplicates,mismatches,median_sense_us,p95_sense_us,median_view_us,p95_view_us"]
@testset "Footfall controls and published contacts" begin
    for renderer in (12,11)
        worker(renderer) do editor,session,logtext,dir
            @test action(section(editor,"Physics"),"Footfall - stone and switch").enabled
            @test !sendcmd(editor,"footfall replay")
            if renderer==12
                send(editor,0x111,action(section(editor,"Physics"),"Footfall - stone and switch").id)
                pid=parse(UInt32,match(r"footfall\] launched pid=(\d+)",logtext())[1])
                @test waitfor(()->window(pid)!=C_NULL)
                player=window(pid)
                try
                    @test waitfor(()->occursin("Footfall | DX12",readtext(player)))
                    @test bar(player)==C_NULL
                finally
                    ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),player,0x10,0,0)
                    @test waitfor(()->window(pid)==C_NULL)
                end
            end
        end
        worker(renderer;extra=["--footfall-demo"]) do h,session,logtext,dir
            @test occursin("DirectX$(renderer)BouncingBallRenderer] initialized",logtext())
            @test bar(h)==C_NULL
            @test waitfor(()->occursin(tag*"stone-sound",logtext()))
            for (scene,sweeps) in [("split",183),("seams",351),("dense",662),("stone",183),("gap",0)]
                @test sendcmd(h,"footfall "*scene)
                sleep(.13)
                offset=ncodeunits(logtext())
                recent=()->logtext()[offset+1:end]
                if scene=="split"
                    tap(h,0x20) # actual slow replay
                else
                    @test sendcmd(h,"footfall run")
                end
                waitfor(()->occursin(tag*"sample ms=800 ",recent())) || error(last(recent(),700))
                data=recent()
                edges=[(m[1],parse(Int,m[2]),parse(Int,m[3])) for m in eachmatch(events,data)]
                want=expected
                if scene in ("stone","gap")
                    want=[("heel-down",128,0),("heel-up",496,0)]
                end
                @test edges==want
                @test count(tag*"stone-sound",data)==1
                @test !occursin("sound-unavailable",data)
                samples=collect(eachmatch(r"sample ms=(\d+) heel=([\d.]+) plate=([\d.]+) raw=(\d+) us=([\d.]+)",data))
                @test length(samples)==50
                raw=sum(parse(Int,m[4]) for m in samples)
                @test scene=="gap" ? 0<raw<183 : raw==sweeps
                errors=0
                for (row,m) in zip(fixture,samples)
                    v=parse.(Float64,split(row,","))
                    plate=scene in ("stone","gap") ? 0. : v[4]
                    errors+=(v[2]!=parse(Int,m[1]) || abs(v[3]-parse(Float64,m[2]))>1e-5 ||
                            abs(plate-parse(Float64,m[3]))>1e-5)
                end
                @test errors==0
                views=collect(eachmatch(r"view vertices=(\d+) us=([\d.]+)",data))
                @test !isempty(views) && maximum(parse(Int,m[1]) for m in views)<=8192
                push!(results,join(("dx$renderer",scene,raw,length(edges),length(edges)-length(unique(edges)),
                    errors,times(samples)...,times(views)...),","))
            end
            @test sendcmd(h,"footfall split")
            tap(h,'R')
            @test waitfor(()->occursin("Door closed",readtext(h)))
            sleep(.8)
            offset=ncodeunits(logtext())
            recent=()->logtext()[offset+1:end]
            key(h,'D',true)
            @test waitfor(()->occursin("Door open",readtext(h)))
            sleep(1.4)
            key(h,'D',false)
            tap(h,'V')
            @test occursin(r"heel-up ms=\d+ pose=3\d door=1",recent())
            @test count(tag*"plate-down",recent())==1 && !occursin(tag*"plate-up",recent())
            tap(h,0x2e) # remove the plate between snapshot and publication
            @test waitfor(()->occursin(tag*"plate-up",recent()))
            @test count(tag*"stale-discard",recent())>=1
            @test count(tag*"plate-up",recent())==1
            @test waitfor(()->occursin("Door closed",readtext(h)))
            offset=ncodeunits(logtext())
            @test sendcmd(h,"footfall moving")
            @test waitfor(()->occursin(tag*"plate-down",recent()))
            @test waitfor(()->occursin(tag*"plate-up",recent()))
            @test occursin(r"plate-down ms=\d+ pose=36 door=1",recent())
            @test occursin(r"plate-up ms=\d+ pose=36 door=0",recent())
            tap(h,'W')
            @test waitfor(()->begin
                sendcmd(h,"footfall status")
                occursin("MOVING pose=50 heel=0 door=0 support=0",recent())
            end)
            @test occursin("DX$renderer",readtext(h))
            @test !sendcmd(h,"footfall nonexistent")
        end
    end
end
println(join(results,"\n"))
if haskey(ENV,"BGE_FOOTFALL_CSV")
    write(ENV["BGE_FOOTFALL_CSV"],join(results,"\n")*"\n")
end
