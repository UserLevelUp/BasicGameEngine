#pragma once
#include "BgeMaterialExchange.h"
#include <string>
#include <array>

// Both hosts paint the same tool. Only the detached host has a separate message pump.
class BgeMaterialPanel {
public:
    static constexpr UINT Toggle = WM_APP + 51;
    HWND window = nullptr;
    HWND owner = nullptr;
    BgeMaterialExchange* channel = nullptr;
    HWND Create(HWND host, BgeMaterialExchange& exchange) {
        owner = host;
        channel = &exchange;
        WNDCLASSW wc{};
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursor(nullptr,IDC_ARROW);
        wc.lpfnWndProc = Procedure;
        wc.lpszClassName = L"Bge.MaterialPanel";
        RegisterClassW(&wc);
        return CreateWindowExW(0,wc.lpszClassName,L"BGE Studio  /  Material",
            host ? WS_CHILD | WS_CLIPCHILDREN : WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
            host ? 0 : CW_USEDEFAULT,0,340,260,host,nullptr,wc.hInstance,this);
    }
    void Layout(HWND host) {
        RECT rc{};
        GetClientRect(host,&rc);
        int w = (std::min)(static_cast<int>(rc.right),Scale(290));
        SetWindowPos(window,HWND_TOP,rc.right-w,140,w,(std::max)(1,(std::min)(int(rc.bottom)-140,Scale(186))),SWP_NOACTIVATE);
    }
private:
    BgeMaterial shown{};
    bool valid = false;
    HFONT font = nullptr;
    std::array<HWND,6> buttons{};
    int Scale(int value) const { return MulDiv(value, GetDpiForWindow(window),96); }
    void Arrange() {
        RECT rc{};
        GetClientRect(window,&rc);
        int gap = Scale(7), w = (rc.right-4*gap)/3;
        for (int i=0;i<6;++i) {
            int cols = i<3 ? 3 : i<5 ? 2 : 1;
            int col = i<3 ? i : i<5 ? i-3 : 0;
            int row = i<3 ? 0 : i<5 ? 1 : 2;
            w = (rc.right-(cols+1)*gap)/cols;
            MoveWindow(buttons[i],gap+col*(w+gap),Scale(46+41*row),w,Scale(34),TRUE);
        }
    }
    void RefreshFont() {
        auto previous = font;
        font = CreateFontW(-Scale(14),0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        for (auto button : buttons) SendMessageW(button,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
        if (previous) DeleteObject(previous);
    }
    void Refresh() {
        BgeMaterial latest;
        if (!channel->Read(latest) || (valid && shown.revision == latest.revision)) return;
        shown = latest;
        valid = true;
        InvalidateRect(window,nullptr,FALSE);
    }
    void Click(int id) {
        if (id == 6) {
            if (owner) PostMessageW(owner,Toggle,0,0);
            else PostMessageW(window,WM_CLOSE,0,0);
            return;
        }
        if (!valid || id < 1 || id > 5) return;
        auto edit = shown;
        constexpr uint32_t colors[] = {0x38bdb0,0xfa9747,0x9382ff};
        if (id <= 3) edit.rgb = colors[id-1];
        else edit.spin = id == 4 ? 0 : 45;
        if (channel->Commit(edit) != BgeMaterialExchange::Update::Ok) MessageBeep(MB_ICONWARNING);
        Refresh();
    }
    void Paint() {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(window,&ps);
        RECT r{}; GetClientRect(window,&r);
        SetDCBrushColor(dc,RGB(23,36,53));
        FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        RECT sample{Scale(10),Scale(10),Scale(34),Scale(34)};
        SetDCBrushColor(dc,RGB(shown.rgb>>16,(shown.rgb>>8)&255,shown.rgb&255));
        FillRect(dc,&sample,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(222,234,248));
        auto old = SelectObject(dc,font);
        wchar_t label[80];
        swprintf_s(label,L"Material   #%06X    %u deg/s",shown.rgb,shown.spin);
        TextOutW(dc,Scale(44),Scale(13),label,static_cast<int>(wcslen(label)));
        SelectObject(dc,old);
        EndPaint(window,&ps);
    }
    static LRESULT CALLBACK Procedure(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto self = reinterpret_cast<BgeMaterialPanel*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<BgeMaterialPanel*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            self->window = h;
            SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(h,msg,w,l);
        switch(msg) {
        case WM_CREATE: {
            const wchar_t* labels[] = {L"Teal",L"Amber",L"Violet",L"Still",L"Spin",self->owner ? L"Detach" : L"Dock"};
            for (int i=0;i<6;++i) {
                self->buttons[i] = CreateWindowW(L"BUTTON",labels[i],WS_CHILD|WS_VISIBLE|WS_TABSTOP,
                    0,0,0,0,h,reinterpret_cast<HMENU>(static_cast<INT_PTR>(i+1)),GetModuleHandleW(nullptr),nullptr);
            }
            self->RefreshFont(); self->Refresh(); self->Arrange();
            SetTimer(h,1,100,nullptr);
            return 0;
        }
        case WM_TIMER: self->Refresh(); return 0;
        case WM_PAINT: self->Paint(); return 0;
        case WM_SIZE: self->Arrange(); return 0;
        case WM_DPICHANGED: {
            auto r = reinterpret_cast<RECT*>(l);
            SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
            self->RefreshFont(); self->Arrange(); return 0;
        }
        case WM_DPICHANGED_AFTERPARENT: self->RefreshFont(); self->Arrange(); return 0;
        case WM_COMMAND:
            if (HIWORD(w)==BN_CLICKED && l) {
                self->Click(LOWORD(w));
                if (self->owner) SetFocus(self->owner);
            }
            return 0;
        case WM_DESTROY:
            KillTimer(h,1);
            if (self->font) DeleteObject(self->font);
            self->font = nullptr;
            if (!self->owner) PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(h,msg,w,l);
    }
};
