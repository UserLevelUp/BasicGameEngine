# trigger: bge.physics.fuzzball.render
using Test
const root = normpath(joinpath(@__DIR__, ".."))
const exe = joinpath(root, "BasicGameEngine", "x64", "Debug", "BasicGameEngine.exe")
const HWND = Ptr{Cvoid}
function window(pid)
    h = HWND(0)
    while true
        h = ccall((:FindWindowExW,"user32"),HWND,(HWND,HWND,Cwstring,HWND),C_NULL,h,"BASICGAMEENGINE",C_NULL)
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
waitfor(f) = timedwait(f,15;pollint=0.05) == :ok
function worker(test,renderer; extra=String[])
    mktempdir() do dir
        session = "fuzz-$(time_ns())"
        logpath = joinpath(dir,"BasicGameEngine.log")
        logtext() = isfile(logpath) ? read(logpath,String) : ""
        args = renderer==12 ? String[] : ["--renderer","dx11"]
        cmd = Cmd(`$exe --fuzzball-demo --session $session $args $extra`;dir=dir)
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
@testset "Fuzzball DX12 default and DX11 override" begin
    for renderer in (12,11)
        worker(renderer) do h,session,logtext,dir
            @test occursin("DirectX$(renderer)BouncingBallRenderer] initialized",logtext())
            @test waitfor(() -> occursin(r"fuzzball\] contacts=\d+ responses=[1-9]",logtext()))
            @test occursin("renderer=directx$renderer",logtext())
            for cmd in ("stop","animation step","fuzzball debug off","fuzzball cell 23","fuzzball debug on","start")
                @test sendcmd(h,cmd)
            end
            @test !sendcmd(h,"fuzzball cell 0")
            @test sendcmd(h,"fuzzball off")
            @test sendcmd(h,"fuzzball on")
            @test sendcmd(h,"fuzzball wall 490 275 5 270 0.6")
            @test !sendcmd(h,"fuzzball wall 0 0 0 1 0.6")
            @test sendcmd(h,"fuzzball wall off")
        end
    end
end
