# Fault injection only against a fresh session created by studio-live.jl.
session = only(ARGS)
@assert occursin(r"^studio-[0-9]+$",session)
name = "Local\\BGE.Material.v1." * session
ptr = Ptr{Cvoid}
h = ccall((:OpenMutexW,"kernel32"),Ptr{Cvoid},(UInt32,Cint,Cwstring),0x100001,0,name*".Lock")
@assert h != C_NULL
mapping = ccall((:OpenFileMappingW,"kernel32"),Ptr{Cvoid},(UInt32,Cint,Cwstring),2,0,name)
view = ccall((:MapViewOfFile,"kernel32"),Ptr{UInt32},(Ptr{Cvoid},UInt32,UInt32,UInt32,UInt),mapping,2,0,0,48)
@assert view != C_NULL
@assert ccall((:WaitForSingleObject,"kernel32"),UInt32,(Ptr{Cvoid},UInt32),h,2000) == 0
@assert unsafe_load(view,1) == 0x31454742 && unsafe_load(view,3) == 16
active = Int(unsafe_load(view,4))
@assert active in (0,1)
@assert unsafe_load(view,7 + 4active) == 0x112233
unsafe_store!(view,UInt32(0),5 + 4(1-active))
# Exit without publishing or releasing the mutex.
