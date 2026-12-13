using Test
const root = normpath(joinpath(@__DIR__, ".."))
const exe = joinpath(root, "BasicGameEngine", "x64", "Debug", "BasicGameEngine.exe")
const HWND = Ptr{Cvoid}
function window(pid)
    h = HWND(0)
    while true
        h = ccall((:FindWindowExW,"user32"),HWND,(HWND,HWND,HWND,HWND),C_NULL,h,C_NULL,C_NULL)
        h == C_NULL && return h
        owner = Ref{UInt32}()
        ccall((:GetWindowThreadProcessId,"user32"),UInt32,(HWND,Ref{UInt32}),h,owner)
        if owner[] == pid && ccall((:IsWindowVisible,"user32"),Cint,(HWND,),h) != 0
            return h
        end
    end
end
struct Packet
    kind::UInt
    bytes::UInt32
    data::Ptr{UInt16}
end
function sendcmd(h,cmd)
    data = transcode(UInt16,cmd*"\0")
    reply = Ref{UInt}(0)
    GC.@preserve data begin
        packet = Packet(0xb6e00001, sizeof(data), pointer(data))
        ok = ccall((:SendMessageTimeoutW,"user32"),Int,
            (HWND,UInt32,UInt,Ref{Packet},UInt32,UInt32,Ref{UInt}),h,0x4a,0,packet,2,3000,reply)
        ok != 0 || error("Timeout sending $cmd")
    end
    reply[] == 1
end
function instance_count(session)
    handle = ccall((:OpenFileMappingW,"kernel32"),HWND,(UInt32,Cint,Cwstring),4,0,"Local\\BasicGameEngineSharedMemory_"*session)
    handle == C_NULL && return -1
    view = ccall((:MapViewOfFile,"kernel32"),Ptr{Int32},(HWND,UInt32,UInt32,UInt32,UInt),handle,4,0,0,4)
    try
        view == C_NULL ? -1 : unsafe_load(view)
    finally
        ccall((:UnmapViewOfFile,"kernel32"),Cint,(HWND,),view)
        ccall((:CloseHandle,"kernel32"),Cint,(HWND,),handle)
    end
end
waitfor(f) = timedwait(f,15;pollint=0.05) == :ok
function worker(test,renderer; extra=String[])
    mktempdir() do dir
        session = "studio-$(time_ns())"
        logpath = joinpath(dir,"BasicGameEngine.log")
        logtext() = isfile(logpath) ? read(logpath,String) : ""
        cmd = Cmd(`$exe --worker bge.game-loop --session $session --renderer $renderer $extra`;dir=dir)
        p = run(pipeline(addenv(cmd,"BGE_SETTINGS_PATH"=>joinpath(dir,"settings.ini"));stdout=devnull,stderr=devnull);wait=false)
        h = HWND(0)
        try
            waitfor(() -> occursin("Renderer] initialized",logtext())) || error(logtext())
            h = window(getpid(p))
            @assert h != C_NULL
            test(h,session,logtext,dir)
        finally
            h != C_NULL && ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),h,0x10,0,0)
            if timedwait(() -> !process_running(p),4) != :ok
                kill(p)
            end
            wait(p)
            @test success(p)
        end
    end
end
@testset "Studio worker isolation and fixed steps" begin
    worker("dx11") do h,a,logtext,dir
        worker("dx12") do other,b,otherlog,otherdir
            @test sendcmd(h,"opnode bge.game-loop inspect bge.worker.name")
            @test occursin("[BgeOpNode] ok bge.game-loop",logtext())
            @test !sendcmd(h,"opnode bge.sound inspect bge.worker.name")
            @test instance_count(a) == instance_count(b) == 1
            for cmd in ["animation stop","add ball","vector 60 0","scene status","animation step","animation step"]
                @test sendcmd(h,cmd)
            end
            @test waitfor(() -> count("step-animation ticks=1",logtext()) == 2)
            @test sendcmd(h,"scene status")
            positions = [parse(Float64,m.captures[1]) for m in eachmatch(r"object slot=\d+ x=([\d.]+).*vx=60 ", logtext())]
            @test length(positions) == 2 && positions[2] ≈ positions[1] + 2
            @test !occursin("step-animation",otherlog())
            @test sendcmd(other,"resolution set 800 600")
            @test sendcmd(h,"plugin import bge.piece.audio")
            @test sendcmd(h,"sound define --id test --kind tone --freq 440 --duration 0.10 --volume 0.01")
            for i in 1:3
                @test sendcmd(h,"sound play test")
            end
        end
    end
end

function click(h,x,y)
    previous = Ref{NTuple{2,Int32}}()
    ccall((:GetCursorPos,"user32"),Cint,(Ref{NTuple{2,Int32}},),previous)
    ccall((:SetWindowPos,"user32"),Cint,(HWND,HWND,Cint,Cint,Cint,Cint,UInt32),h,HWND(typemax(UInt)),10,10,0,0,1)
    ccall((:SetForegroundWindow,"user32"),Cint,(HWND,),h)
    point = Ref((Int32(x),Int32(y)))
    ccall((:ClientToScreen,"user32"),Cint,(HWND,Ref{NTuple{2,Int32}}),h,point)
    ccall((:SetCursorPos,"user32"),Cint,(Cint,Cint),point[][1],point[][2])
    sleep(0.2)
    try
        if y < 140
            top = ccall((:WindowFromPoint,"user32"),HWND,(NTuple{2,Int32},),point[])
            @assert top == h "Studio is obscured"
        end
        for (msg,buttons) in [(0x200,0),(0x201,1),(0x202,0)]
            ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),h,msg,buttons,x+(y<<16))
            sleep(0.12)
        end
    finally
        ccall((:SetWindowPos,"user32"),Cint,(HWND,HWND,Cint,Cint,Cint,Cint,UInt32),h,HWND(typemax(UInt)-1),0,0,0,0,3)
        ccall((:SetCursorPos,"user32"),Cint,(Cint,Cint),previous[][1],previous[][2])
    end
end
@testset "Studio path and independent player" begin
    worker("dx11";extra=["--studio"]) do h,session,logtext,dir
        @test waitfor(() -> occursin("id=studio.points min=",logtext()))
        @test !sendcmd(h,"opnode studio link")
        bounds = match(r"id=studio.points min=(\d+),(\d+) max=(\d+),(\d+)",logtext())
        x,y,x2,y2 = parse.(Int,bounds.captures)
        click(h,(x+x2)÷2,(y+y2)÷2)
        @test occursin("id=points command=opnode studio points result=ok",logtext())
        click(h,230,300)
        click(h,640,430)
        @test occursin("bge.event.map.node.added point-2",logtext())
        @test sendcmd(h,"opnode studio link")
        click(h,230,300)
        click(h,640,430)
        @test occursin("bge.event.map.path.added point-1 point-2",logtext())
        @test sendcmd(h,"opnode studio points")
        click(h,400,500)
        @test sendcmd(h,"opnode studio save")
        map = read(only(filter(p->endswith(p,".intimap"),readdir(joinpath(dir,"authoring");join=true))),String)
        @test occursin("path point-1 point-2",map) && occursin("point-3",map)
        @test sendcmd(h,"opnode studio rocks")
        pid = parse(UInt32,match(r"\[Studio\] player pid=(\d+)",logtext()).captures[1])
        try
            @test waitfor(() -> occursin("title-screen create --text ASTEROIDS",logtext()) && window(pid) != C_NULL)
            @test !occursin("[BgePlayerRuntime] command-failed",logtext())
            ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),window(pid),0x100,13,0)
            @test waitfor(() -> occursin("StartOrRestartSpaceRocksGameLocked",logtext()))
            @test instance_count(session) == 1
        finally
            player = window(pid)
            player != C_NULL && ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),player,0x10,0,0)
            @test waitfor(() -> window(pid) == C_NULL)
        end
        @test sendcmd(h,"opnode studio advanced")
        if !occursin("bge.event.map.path.added",logtext())
            println(last(logtext(),1600))
        end
    end
end

@testset "Timeline cell boundaries" begin
    worker("dx11";extra=["--studio"]) do h,session,logtext,dir
        @test sendcmd(h,"opnode studio sample")
        @test sendcmd(h,"actor animation seek --id studio-runner --frame 11")
        @test waitfor(() -> occursin("id=studio.seek.12 min=",logtext()))
        @test occursin("frame 11/14 sprite 4 paused",logtext())
        @test !sendcmd(h,"actor animation seek --id studio-runner --sequence stale --frame 1")
        for n in [1,10,11,23]
            frames = join([i%8 for i in 1:n],"|")
            @test sendcmd(h,"animation-sequence create --id clip$n --sheet studio-sheet --frames $frames --fps 8 --loop")
            @test sendcmd(h,"actor animation bind --id studio-runner --map 0:clip$n")
            @test sendcmd(h,"actor animation seek --id studio-runner --frame $n")
            @test occursin("frame $n/$n sprite $(n%8) paused",logtext())
            @test !sendcmd(h,"actor animation seek --id studio-runner --frame $(n+1)")
        end
        @test sendcmd(h,"actor animation play --id studio-runner")
        sleep(.35)
        @test sendcmd(h,"actor animation pause --id studio-runner")
        @test !occursin("frame 23/23",last(filter(l->startswith(l,"[Timeline]"),split(logtext(),'\n'))))
    end
end

@testset "Studio exchange" begin
    worker("dx11";extra=["--studio"]) do h,a,logtext,dir
        worker("dx12";extra=["--studio"]) do other,b,otherlog,otherdir
            @test sendcmd(h,"opnode studio.material state 1 112233 45")
            @test !sendcmd(h,"opnode studio.material state 1 ffffff 90")
            @test !sendcmd(h,"opnode studio.material state 2 ffffff 400")
            @test sendcmd(other,"opnode studio.material state")
            @test occursin("revision 1 #38bdb0",otherlog())
            run(`$(Base.julia_cmd()) --startup-file=no $(joinpath(@__DIR__,"abandon-material.jl")) $a`)
            @test sendcmd(h,"opnode studio.material state")
            @test count("revision 2 #112233 spin 45",logtext()) == 2
            @test sendcmd(h,"opnode studio.material state 2 445566 0")
            @test occursin("revision 3 #445566 spin 0",logtext())
        end
    end
end

function panel_in(h)
    ccall((:FindWindowExW,"user32"),HWND,(HWND,HWND,Cwstring,HWND),h,C_NULL,"Bge.MaterialPanel",C_NULL)
end
function press(h,id)
    child = ccall((:GetDlgItem,"user32"),HWND,(HWND,Cint),h,id)
    @assert child != C_NULL
    ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),child,0xf5,0,0)
end
@testset "Studio exchange through detached panel" begin
    worker("dx11";extra=["--studio"]) do h,a,logtext,dir
        @test sendcmd(h,"opnode studio material")
        panel = panel_in(h)
        @test panel != C_NULL
        press(panel,2)
        sleep(.2)
        @test sendcmd(h,"opnode studio.material state")
        @test occursin("revision 2 #fa9747",logtext())
        for i in 1:2
            press(panel,6)
            @test waitfor(() -> count("[Studio] material pid=",logtext()) == i)
            pid = parse(UInt32,last(collect(eachmatch(r"\[Studio\] material pid=(\d+)",logtext()))).captures[1])
            @test waitfor(() -> window(pid) != C_NULL)
            detached = window(pid)
            @test detached != h
            if i == 1
                press(detached,3)
                sleep(.2)
                press(detached,6)
            else
                ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),detached,0x10,0,0)
            end
            @test waitfor(() -> count("[Studio] material docked",logtext()) == i)
            @test ccall((:IsWindowVisible,"user32"),Cint,(HWND,),panel) != 0
            @test sendcmd(h,"opnode studio.material state")
            @test count("revision 3 #9382ff",logtext()) == i
            @test count("[Studio] focus restored",logtext()) == i
        end
    end
end

function read_surface(h)
    rect = Ref{NTuple{4,Int32}}()
    ccall((:GetClientRect,"user32"),Cint,(HWND,Ref{NTuple{4,Int32}}),h,rect)
    x = round(Int,rect[][3]*.375)
    y = rect[][4]÷2 + 70
    # Flip-model swapchains present to the desktop, not the window's GDI backing store.
    point = Ref((Int32(x),Int32(y)))
    ccall((:ClientToScreen,"user32"),Cint,(HWND,Ref{NTuple{2,Int32}}),h,point)
    x,y = point[]
    @assert ccall((:WindowFromPoint,"user32"),HWND,(NTuple{2,Int32},),point[]) == h
    dc = ccall((:GetDC,"user32"),HWND,(HWND,),C_NULL)
    try
        [ccall((:GetPixel,"gdi32"),UInt32,(HWND,Cint,Cint),dc,x+i,y+j)
            for i in -36:12:36, j in -36:12:36]
    finally
        ccall((:ReleaseDC,"user32"),Cint,(HWND,HWND),C_NULL,dc)
    end
end
@testset "Studio cube" begin
    for renderer in ["dx11","dx12"]
        worker(renderer;extra=["--studio"]) do h,session,logtext,dir
            ccall((:SetWindowPos,"user32"),Cint,(HWND,HWND,Cint,Cint,Cint,Cint,UInt32),h,HWND(typemax(UInt)),10,10,0,0,1)
            @test sendcmd(h,"opnode studio.material state 1 ff0000 0")
            @test sendcmd(h,"opnode studio material")
            sleep(.6)
            red = read_surface(h)
            @show renderer red[4,4]
            @test 140 <= red[4,4] <= 200 # front lit face, far face would be <= 87
            @test count(c -> c & 0xff > 72 && c >> 8 == 0,red) > 35
            @test length(unique(red)) > 1
            @test sendcmd(h,"opnode studio.material state 2 00ff00 60")
            sleep(.35)
            green = read_surface(h)
            @test count(c -> c & 0xff00 >= 68*256 && c & 0xff00ff == 0,green) > 35
            sleep(.25)
            @test green != read_surface(h)
            @test sendcmd(h,"resolution set 800 600")
            sleep(.4)
            @test count(c -> c & 0xff00 >= 68*256,read_surface(h)) > 30
            @test sendcmd(h,"opnode studio material")
        end
    end
end

function keypress(h,vk; repeated=false)
    post(msg,bits) = ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),h,msg,vk,bits)
    post(0x100,1)
    if repeated
        post(0x100,1|(1<<30))
    end
    post(0x101,1|(3<<30))
    sleep(.2)
end
@testset "Studio keys" begin
    worker("dx11";extra=["--studio"]) do h,a,logtext,dir
        keypress(h,Int('M');repeated=true)
        @test panel_in(h) != C_NULL
        keypress(h,Int('2'))
        @test occursin("revision 2 #fa9747",logtext())
        keypress(h,32;repeated=true)
        @test occursin("revision 3 #fa9747 spin 0",logtext())
        keypress(h,Int('P'))
        @test occursin("bge.event.map.created studio-path",logtext())
        keypress(h,0x75)
        @test sendcmd(h,"actor animation seek --id studio-runner --frame 11")
        sleep(.2)
        keypress(h,37)
        @test occursin("frame 10/14 sprite 5 paused",logtext())
        keypress(h,39)
        @test count("frame 11/14 sprite 4 paused",logtext()) == 2
        keypress(h,32)
        @test occursin("frame 11/14 sprite 4 playing",logtext())
    end
end
