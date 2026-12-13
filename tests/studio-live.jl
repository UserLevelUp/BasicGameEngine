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
