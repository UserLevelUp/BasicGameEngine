// defines: bge.ui.panels
// Included before the editor dialogs and workspace in BasicGameEngine.cpp.
namespace PanelStyle {
static constexpr COLORREF background = RGB(19, 28, 40), ink = RGB(237, 244, 251), muted = RGB(174, 196, 216),
                          accent = RGB(95, 226, 201), face = RGB(40, 58, 79), selected = RGB(29, 101, 103);
struct Resources {
    HFONT normal, strong, heading;
    HBRUSH backdrop;
    Resources() {
        auto font = [](int size, int weight) {
            return CreateFontW(-size, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                               L"Segoe UI");
        };
        normal = font(15, FW_NORMAL);
        strong = font(15, FW_SEMIBOLD);
        heading = font(23, FW_SEMIBOLD);
        backdrop = CreateSolidBrush(background);
    }
    ~Resources() {
        DeleteObject(normal);
        DeleteObject(strong);
        DeleteObject(heading);
        DeleteObject(backdrop);
    }
};
static Resources& theme() {
    static Resources t;
    return t;
}
static bool drawButton(const DRAWITEMSTRUCT& d, bool primary, bool chosen, bool mnemonics) {
    bool disabled = d.itemState & ODS_DISABLED;
    auto dc = d.hDC;
    int saved = SaveDC(dc);
    auto r = d.rcItem;
    auto fill = [&](RECT box, COLORREF c) {
        SetDCBrushColor(dc, c);
        FillRect(dc, &box, (HBRUSH)GetStockObject(DC_BRUSH));
    };
    fill(r, disabled                       ? RGB(30, 42, 56)
            : (d.itemState & ODS_SELECTED) ? RGB(45, 122, 126)
            : primary                      ? accent
            : chosen                       ? selected
                                           : face);
    if (chosen)
        fill({r.left, r.top, r.left + 4, r.bottom}, accent);
    wchar_t text[128]{};
    GetWindowTextW(d.hwndItem, text, int(std::size(text)));
    SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(d.hwndItem, WM_GETFONT, 0, 0)));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, disabled ? RGB(137, 156, 175) : primary && !(d.itemState & ODS_SELECTED) ? background : ink);
    InflateRect(&r, -4, -1);
    DrawTextW(dc, text, -1, &r,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS |
                  (mnemonics ? ((d.itemState & ODS_NOACCEL) ? DT_HIDEPREFIX : 0) : DT_NOPREFIX));
    if (d.itemState & ODS_FOCUS)
        DrawFocusRect(dc, &r);
    RestoreDC(dc, saved);
    return true;
}

// Keep the native edit controls, selection, tab order and dialog mnemonics.
// Preview buttons are drawn by each editor before it calls this fallback.
static INT_PTR dialogMessage(HWND h, UINT msg, WPARAM w, LPARAM l, int heading, int status, bool warning,
                             int preview = 0) {
    // BS_OWNERDRAW does not advertise DLGC_DEFPUSHBUTTON. Enter must still
    // activate the button reached with Tab, including Save without playing.
    if (msg == DM_GETDEFID) {
        auto focus = GetFocus();
        int action = IDOK;
        if (focus && GetParent(focus) == h && GetDlgCtrlID(focus) != preview &&
            (GetWindowLongPtrW(focus, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW &&
            (SendMessageW(focus, WM_GETDLGCODE, 0, 0) & DLGC_BUTTON))
            action = GetDlgCtrlID(focus);
        SetWindowLongPtrW(h, DWLP_MSGRESULT, MAKELONG(action, DC_HASDEFID));
        return TRUE;
    }
    if (msg == WM_DRAWITEM) {
        auto& d = *reinterpret_cast<DRAWITEMSTRUCT*>(l);
        return d.CtlType == ODT_BUTTON && drawButton(d, d.CtlID == IDOK, false, true);
    }
    if (msg == WM_CTLCOLORDLG)
        return reinterpret_cast<INT_PTR>(theme().backdrop);
    if (msg != WM_CTLCOLORSTATIC && msg != WM_CTLCOLORBTN && msg != WM_CTLCOLOREDIT && msg != WM_CTLCOLORLISTBOX)
        return FALSE;
    auto dc = reinterpret_cast<HDC>(w);
    auto child = reinterpret_cast<HWND>(l);
    const int id = GetDlgCtrlID(child);
    wchar_t kind[16]{};
    GetClassNameW(child, kind, int(std::size(kind)));
    const bool field = msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX || !_wcsicmp(kind, L"Edit");
    const auto color = field ? RGB(30, 45, 62) : background;
    SetTextColor(dc, id == status                                      ? (warning ? RGB(255, 193, 113) : accent)
                     : id == heading || field || msg == WM_CTLCOLORBTN ? ink
                                                                       : muted);
    SetBkColor(dc, color);
    SetDCBrushColor(dc, color);
    return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
}

static void selectText(HWND h, int id) {
    auto field = GetDlgItem(h, id);
    SendMessageW(h, WM_NEXTDLGCTL, reinterpret_cast<WPARAM>(field), TRUE);
    SendMessageW(field, EM_SETSEL, 0, -1);
}
} // namespace PanelStyle
