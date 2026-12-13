include("menu-helpers.jl")
post(h,msg,w=0,l=0)=ccall((:PostMessageW,"user32"),Cint,(HWND,UInt32,UInt,Int),h,msg,w,l)
popup(h)=ccall((:GetWindow,"user32"),HWND,(HWND,UInt32),h,6)
function key(h,k)
    post(h,0x100,UInt(k),1)
    post(h,0x101,UInt(k),1)
end
enabled(h)=ccall((:IsWindowEnabled,"user32"),Cint,(HWND,),h)!=0
function focused(h)
    info=zeros(UInt32,18)
    info[1]=sizeof(info)
    tid=ccall((:GetWindowThreadProcessId,"user32"),UInt32,(HWND,HWND),h,C_NULL)
    ok=ccall((:GetGUIThreadInfo,"user32"),Cint,(UInt32,Ptr{UInt32}),tid,info)
    ok!=0 && HWND(reinterpret(UInt,info)[3])==h
end
function modal(h,group,name)
    post(h,0x111,action(section(h,group),name).id)
    waitfor(()->!enabled(h) && popup(h)!=C_NULL && popup(h)!=h && ccall((:IsWindowVisible,"user32"),Cint,(HWND,),popup(h))!=0) || error("Missing $name")
    popup(h)
end
function editor(h)
    waitfor(()->child(popup(h),52001)!=C_NULL) || error("No layout editor")
    popup(h)
end
function settext(h,s)
    @assert ccall((:SendMessageW,"user32"),Int,(HWND,UInt32,UInt,Cwstring),h,12,0,s)!=0
end
function capture(h,file)
    haskey(ENV,"BGE_GUIDE_DIR") || return
    out=joinpath(ENV["BGE_GUIDE_DIR"],file)
    ccall((:SetWindowPos,"user32"),Cint,(HWND,HWND,Cint,Cint,Cint,Cint,UInt32),h,HWND(typemax(UInt)),10,10,0,0,1)
    sleep(.22)
    p=Ref((Int32(0),Int32(0)))
    rect=Ref{NTuple{4,Int32}}()
    @assert ccall((:GetClientRect,"user32"),Cint,(HWND,Ref{NTuple{4,Int32}}),h,rect)!=0
    ccall((:ClientToScreen,"user32"),Cint,(HWND,Ref{NTuple{2,Int32}}),h,p)
    x,y=p[]
    w,b=rect[][3:4]
    for pt in [(x+Int32(5),y+Int32(5)),(x+w-Int32(5),y+b-Int32(5)),(x+w÷Int32(2),y+b÷Int32(2))]
        @assert ccall((:GetAncestor,"user32"),HWND,(HWND,UInt32),ccall((:WindowFromPoint,"user32"),HWND,(NTuple{2,Int32},),pt),2)==h
    end
    ps = "Add-Type -AssemblyName System.Drawing; \$im=[Drawing.Bitmap]::new($w,$b); \$g=[Drawing.Graphics]::FromImage(\$im); \$g.CopyFromScreen($x,$y,0,0,\$im.Size); \$im.Save(\$env:BGE_SHOT, [Drawing.Imaging.ImageFormat]::Png); \$g.Dispose(); \$im.Dispose()"
    run(addenv(`pwsh -NoProfile -Command $ps`,"BGE_SHOT"=>out))
end
