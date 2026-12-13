#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include <set>
#include <map>

#include "DirectXIncludes.h"
#include "BgeUiWindowMgr.h"

class BgeDearImGuiAdapter {
public:
    using CommandCallback = std::function<BgeUiActionResult(const std::wstring& actionId, const std::wstring& command)>;
    using DiagnosticCallback = std::function<void(const std::wstring& message)>;

    BgeDearImGuiAdapter() = default;
    ~BgeDearImGuiAdapter();

    BgeDearImGuiAdapter(const BgeDearImGuiAdapter&) = delete;
    BgeDearImGuiAdapter& operator=(const BgeDearImGuiAdapter&) = delete;

    bool Initialize(HWND hWnd, bool studio = false);
    void Shutdown();
    void AttachDirectX11(ID3D11Device* device, ID3D11DeviceContext* context);
    void AttachDirectX12(ID3D12Device* device, ID3D12CommandQueue* commandQueue, DXGI_FORMAT renderTargetFormat);
    void DetachRenderer();
    bool HandleWin32Message(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
    void SetVisible(bool visible);
    bool IsVisible() const;
    bool IsInitialized() const;
    void SetWindowManager(std::shared_ptr<BgeUiWindowMgr> manager);
    void AddWindowManager(std::shared_ptr<BgeUiWindowMgr> manager);
    void SetCommandCallback(CommandCallback callback);
    void SetDiagnosticCallback(DiagnosticCallback callback);
    void RenderDirectX11();
    void RenderDirectX12(ID3D12GraphicsCommandList* commandList);
    // Host calls this only after its renderer has submitted/presented the frame.
    void PublishSubmittedActions();
    void DispatchSubmittedActions();
    void DispatchPendingCommands() { PublishSubmittedActions(); DispatchSubmittedActions(); }

private:
    enum class RendererBackend {
        None,
        DirectX11,
        DirectX12,
    };

    void AllocateDx12Descriptor(D3D12_CPU_DESCRIPTOR_HANDLE* cpuHandle, D3D12_GPU_DESCRIPTOR_HANDLE* gpuHandle);
    void DetachRendererLocked();
    void BeginFrame();
    void DrawSpikeSurface();
    struct PendingAction {
        std::shared_ptr<BgeUiWindowMgr> owner;
        BgeUiActionRequest request;
    };
    void DispatchActions(const std::vector<PendingAction>& actions, const CommandCallback& callback);

    std::shared_ptr<BgeUiWindowMgr> windowManager_;
    void ActivateItem(const std::shared_ptr<BgeUiWindowMgr>& owner, const std::string& id);
    void DrawWindowSurface(const std::shared_ptr<BgeUiWindowMgr>& owner, float offset);
    std::vector<std::shared_ptr<BgeUiWindowMgr>> additionalWindows_;
    void ReportItemBounds(const std::string& id);
    std::set<std::string> reportedBounds_;
    std::map<std::string, std::pair<int,int>> reportedWindowPositions_;
    HWND hWnd_ = nullptr;
    mutable std::mutex mutex_;
    bool initialized_ = false;
    bool visible_ = false;
    bool compact_ = false;
    RendererBackend rendererBackend_ = RendererBackend::None;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dx12SrvHeap_;
    UINT dx12DescriptorSize_ = 0;
    UINT dx12NextDescriptor_ = 0;
    bool buttonBoundsReported_ = false;
    CommandCallback commandCallback_;
    DiagnosticCallback diagnosticCallback_;
    std::vector<PendingAction> pendingActions_;
    std::vector<PendingAction> submittedActions_;
    float lastMouseX_ = -1.0f;
    float lastMouseY_ = -1.0f;
};
