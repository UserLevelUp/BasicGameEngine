#include "../include/StatusBarMgr.h"
#include <CommCtrl.h>

StatusBarMgr::StatusBarMgr()
    : hStatusBar(NULL), instanceCount(0), currentText(L""), privilegeStatus(L"Unknown"), lastFrameTime(std::chrono::steady_clock::now())
{
    lastFrameTime = std::chrono::steady_clock::now();
}

StatusBarMgr::~StatusBarMgr()
{
}

void StatusBarMgr::Create(HWND hWndParent, HINSTANCE hInstance)
{
    hStatusBar = CreateWindowEx(0, STATUSCLASSNAME, NULL,
        WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0,
        hWndParent, (HMENU)101, hInstance, NULL);

    if (hStatusBar)
    {
        SendMessage(hStatusBar, SB_SETTEXT, 0, (LPARAM)L"FPS: 0.00 | Instances: 0 | Privilege: Unknown");
    }
}

// consumer: bge.ui.menu.status
// Only the window thread touches controls. Renderers publish a frame count.
void StatusBarMgr::Update()
{
    if (!hStatusBar) return;
    CalculateFramerate();
    wchar_t fps[48]{};
    swprintf_s(fps, L" | FPS: %.1f", statusBar.GetFramerate());
    auto text = currentText.empty() ? std::wstring(L"Ready") : currentText;
    text += fps;
    text += L" | Instances: " + std::to_wstring(instanceCount) + L" | Privilege: " + privilegeStatus;
    UpdateText(text.c_str());
}

void StatusBarMgr::CalculateFramerate()
{
    auto now = std::chrono::steady_clock::now();
    double seconds = std::chrono::duration<double>(now-lastFrameTime).count();
    if (seconds < 0.5) return;
    statusBar.SetFramerate(frames.exchange(0,std::memory_order_relaxed) / seconds);
    lastFrameTime = now;
}

void StatusBarMgr::Resize()
{
    if (hStatusBar)
    {
        SendMessage(hStatusBar, WM_SIZE, 0, 0);
    }
}

void StatusBarMgr::UpdateText(const wchar_t* text)
{
    if (hStatusBar)
    {
        SendMessage(hStatusBar, SB_SETTEXT, 0, (LPARAM)text);
    }
}

void StatusBarMgr::UpdateInstanceCount(int count)
{
    if (instanceCount == count) return;
    instanceCount = count;
    Update(); // Refresh the status bar text with the new count
}

HWND StatusBarMgr::GetHandle() const
{
    return hStatusBar;
}

void StatusBarMgr::SetStatusText(const std::wstring& text)
{
    currentText = text;
    Update();
}

std::wstring StatusBarMgr::GetStatusText() const
{
    return currentText; // Return the current text stored
}

void StatusBarMgr::UpdatePrivilegeStatus(const std::wstring& status)
{
    privilegeStatus = status; // Update the stored privilege status
    Update(); // Refresh the status bar text with the new privilege status
}
