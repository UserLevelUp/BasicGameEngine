#include "../include/DirectX12BouncingBallRenderer.h"
#include "../include/BgeDearImGuiAdapter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <sstream>

namespace {
constexpr int kBallSegments = 48;
constexpr int kBackgroundVertexCapacity = BGE_BACKGROUND_MAX_VERTEX_COUNT;
constexpr int kSceneGeometryVertexCapacity = 8192;
constexpr int kArrowVertexCapacity = 9;
constexpr int kOverlayTextVertexCapacity = 32000;
constexpr int kBallVertexCount = kBallSegments * 3 * BGE_OBJECT_SLOT_COUNT;
constexpr int kRingVertexCount = kBallSegments * 6 * ((BGE_OBJECT_SLOT_COUNT * 2) + 1);
constexpr int kMaxVertexCount = kBackgroundVertexCapacity + kSceneGeometryVertexCapacity + (kBallVertexCount * 2) + kRingVertexCount + kArrowVertexCapacity + kOverlayTextVertexCapacity;
constexpr float kPi = 3.14159265358979323846f;

const char* kVertexShaderSource = R"(
struct VSInput {
    float2 position : POSITION;
    float4 color : COLOR;
};

struct PSInput {
    float4 position : SV_POSITION;
    float4 color : COLOR;
};

PSInput VSMain(VSInput input) {
    PSInput output;
    output.position = float4(input.position, 0.0f, 1.0f);
    output.color = input.color;
    return output;
}
)";

const char* kPixelShaderSource = R"(
struct PSInput {
    float4 position : SV_POSITION;
    float4 color : COLOR;
};

float4 PSMain(PSInput input) : SV_TARGET {
    return input.color;
}
)";
}

DirectX12BouncingBallRenderer::~DirectX12BouncingBallRenderer()
{
    Shutdown();
}

bool DirectX12BouncingBallRenderer::Initialize(HWND hWnd)
{
    hWnd_ = hWnd;
    if (!hWnd_) {
        lastError_ = L"DirectX 12 renderer has no window handle";
        return false;
    }

    if (!CreateDeviceAndSwapChain()) return false;
    if (!CreateRenderTargets()) return false;
    if (!CreateShadersAndPipeline()) return false;
    if (!CreateCommandObjects()) return false;
    if (!CreateVertexBuffer()) return false;
    if (!CreateFenceObjects()) return false;

    initialized_ = true;
    return true;
}

void DirectX12BouncingBallRenderer::Shutdown()
{
    if (initialized_) {
        WaitForGpu();
    }
    initialized_ = false;
    if (dearImGuiAdapter_) {
        dearImGuiAdapter_->DetachRenderer();
        dearImGuiAdapter_ = nullptr;
    }

    if (vertexBuffer_ && vertexBufferData_) {
        vertexBuffer_->Unmap(0, nullptr);
    }
    vertexBufferData_ = nullptr;

    if (fenceEvent_) {
        CloseHandle(fenceEvent_);
        fenceEvent_ = nullptr;
    }

    fence_.Reset();
    previewDepth_.Reset();
    previewPipeline_.Reset(); previewHeap_.Reset();
    vertexBuffer_.Reset();
    commandList_.Reset();
    pipelineState_.Reset();
    rootSignature_.Reset();
    for (auto& allocator : commandAllocators_) allocator.Reset();
    for (auto& target : renderTargets_) target.Reset();
    renderTargetHeap_.Reset();
    swapChain_.Reset();
    commandQueue_.Reset();
    device_.Reset();
    hWnd_ = nullptr;
}

void DirectX12BouncingBallRenderer::Resize()
{
    if (!initialized_ || !swapChain_) {
        return;
    }

    UINT width = ClientWidth();
    UINT height = ClientHeight();
    if (width == 0 || height == 0) {
        return;
    }

    WaitForGpu();
    const bool reattachDearImGui = dearImGuiAdapter_ && dearImGuiAdapter_->IsVisible();
    if (reattachDearImGui) {
        dearImGuiAdapter_->DetachRenderer();
    }
    for (auto& target : renderTargets_) target.Reset();

    previewDepth_.Reset();
    HRESULT result = swapChain_->ResizeBuffers(FrameCount, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, 0);
    if (FAILED(result)) {
        SetError(L"IDXGISwapChain3::ResizeBuffers", result);
        return;
    }

    frameIndex_ = swapChain_->GetCurrentBackBufferIndex();
    CreateRenderTargets();
    if (reattachDearImGui) {
        dearImGuiAdapter_->AttachDirectX12(device_.Get(), commandQueue_.Get(), DXGI_FORMAT_R8G8B8A8_UNORM);
    }
}

void DirectX12BouncingBallRenderer::Tick(double deltaMilliseconds)
{
    if (!initialized_ || !animationRunning_) {
        return;
    }

    UINT width = (std::max)(ClientWidth(), 1u);
    UINT height = (std::max)(ClientHeight(), 1u);
    float seconds = static_cast<float>(deltaMilliseconds / 1000.0);

    BgeEdgePolicy edgePolicy = BgeCurrentEdgePolicy();
    for (auto& slot : slots_) {
        if (!slot.visible || slot.isDeleted) {
            continue;
        }

        slot.x += slot.velocityX * seconds;
        slot.y += slot.velocityY * seconds;

        BgeObjectExtent extent{
            slot.radius,
            (std::max)(slot.radius, static_cast<float>(width) - slot.radius),
            BgeRenderTopInset() + slot.radius,
            (std::max)(BgeRenderTopInset() + slot.radius, static_cast<float>(height) - slot.radius),
        };

        if (slot.kind != BgeObjectKind::Ufo) {
            BgeApplyEdgePolicy(slot, extent, edgePolicy);
        }
    }

    BgeUpdateCollisionFlags(slots_);
}

void DirectX12BouncingBallRenderer::Render(const BgeMeshPreview* preview)
{
    if (!initialized_ || !commandList_ || !vertexBufferData_) {
        return;
    }

    int vertexCount = 0;
    BgeColorVertex* vertices = reinterpret_cast<BgeColorVertex*>(vertexBufferData_);
    const bool drawPreview = preview && PreparePreview();
    if (drawPreview) {
        static_assert(sizeof(BgeMeshPreview) <= sizeof(BgeColorVertex) * kMaxVertexCount);
        std::memcpy(vertices, preview, sizeof(*preview));
    } else {
        for (const auto& vertex : backgroundVertices_) {
            if (vertexCount >= kMaxVertexCount) break;
            vertices[vertexCount++] = vertex;
        }

        // Module-emitted 2D scene geometry (paths, trail dots, etc.).
        // Drawn after the background mesh and before object slots so the
        // 10 object slots stay on top. Engine-neutral channel: any module
        // can paint arbitrary 2D geometry without consuming object slots.
        for (const auto& vertex : sceneGeometryVertices_) {
            if (vertexCount >= kMaxVertexCount) break;
            vertices[vertexCount++] = vertex;
        }

        int ballVertexCount = 0;
        BuildBallVertices(vertices + vertexCount, ballVertexCount);
        vertexCount += ballVertexCount;
    }

    HRESULT result = commandAllocators_[frameIndex_]->Reset();
    if (FAILED(result)) {
        SetError(L"ID3D12CommandAllocator::Reset", result);
        return;
    }

    result = commandList_->Reset(commandAllocators_[frameIndex_].Get(), pipelineState_.Get());
    if (FAILED(result)) {
        SetError(L"ID3D12GraphicsCommandList::Reset", result);
        return;
    }

    commandList_->SetGraphicsRootSignature(rootSignature_.Get());
    commandList_->RSSetViewports(1, &viewport_);
    commandList_->RSSetScissorRects(1, &scissorRect_);

    D3D12_RESOURCE_BARRIER toRenderTarget{};
    toRenderTarget.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    toRenderTarget.Transition.pResource = renderTargets_[frameIndex_].Get();
    toRenderTarget.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    toRenderTarget.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    toRenderTarget.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    commandList_->ResourceBarrier(1, &toRenderTarget);

    D3D12_CPU_DESCRIPTOR_HANDLE renderTargetHandle = renderTargetHeap_->GetCPUDescriptorHandleForHeapStart();
    renderTargetHandle.ptr += static_cast<SIZE_T>(frameIndex_) * renderTargetDescriptorSize_;

    std::array<float, 4> clearColor{ 0.04f, 0.05f, 0.08f, 1.0f };
    commandList_->OMSetRenderTargets(1, &renderTargetHandle, FALSE, nullptr);
    commandList_->ClearRenderTargetView(renderTargetHandle, clearColor.data(), 0, nullptr);

    commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commandList_->IASetVertexBuffers(0, 1, &vertexBufferView_);
    if (drawPreview) {
        auto depth = previewHeap_->GetCPUDescriptorHandleForHeapStart();
        commandList_->OMSetRenderTargets(1,&renderTargetHandle,FALSE,&depth);
        commandList_->ClearDepthStencilView(depth,D3D12_CLEAR_FLAG_DEPTH,1.f,0,0,nullptr);
        auto vb = vertexBufferView_;
        vb.StrideInBytes = sizeof(BgeMeshPreview::Vertex);
        vb.SizeInBytes = sizeof(preview->vertices);
        D3D12_INDEX_BUFFER_VIEW ib{vb.BufferLocation+offsetof(BgeMeshPreview,indices),
                                   sizeof(preview->indices),DXGI_FORMAT_R16_UINT};
        commandList_->SetPipelineState(previewPipeline_.Get());
        commandList_->IASetVertexBuffers(0,1,&vb);
        commandList_->IASetIndexBuffer(&ib);
        commandList_->DrawIndexedInstanced(36,1,0,0,0);
        commandList_->OMSetRenderTargets(1,&renderTargetHandle,FALSE,nullptr);
    } else if (vertexCount > 0) {
        commandList_->DrawInstanced(static_cast<UINT>(vertexCount), 1, 0, 0);
    }

    if (dearImGuiAdapter_) {
        dearImGuiAdapter_->RenderDirectX12(commandList_.Get());
    }

    D3D12_RESOURCE_BARRIER toPresent = toRenderTarget;
    toPresent.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    toPresent.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    commandList_->ResourceBarrier(1, &toPresent);

    result = commandList_->Close();
    if (FAILED(result)) {
        SetError(L"ID3D12GraphicsCommandList::Close", result);
        return;
    }

    ID3D12CommandList* commandLists[] = { commandList_.Get() };
    commandQueue_->ExecuteCommandLists(1, commandLists);
    swapChain_->Present(1, 0);
    WaitForGpu();
    frameIndex_ = swapChain_->GetCurrentBackBufferIndex();
}

void DirectX12BouncingBallRenderer::SetDearImGuiAdapter(BgeDearImGuiAdapter* adapter)
{
    if (dearImGuiAdapter_ == adapter) {
        return;
    }
    if (dearImGuiAdapter_) {
        dearImGuiAdapter_->DetachRenderer();
    }
    dearImGuiAdapter_ = adapter;
    if (dearImGuiAdapter_ && initialized_) {
        dearImGuiAdapter_->AttachDirectX12(device_.Get(), commandQueue_.Get(), DXGI_FORMAT_R8G8B8A8_UNORM);
    }
}

void DirectX12BouncingBallRenderer::AddBall()
{
    BgeObjectSlotState& slot = slots_[selectedSlot_];
    slot.visible = true;
    ResetBallPosition(slot);
}

void DirectX12BouncingBallRenderer::SetAnimationRunning(bool running)
{
    animationRunning_ = running;
}

void DirectX12BouncingBallRenderer::SetInitialVelocity(float velocityX, float velocityY)
{
    slots_[selectedSlot_].velocityX = velocityX;
    slots_[selectedSlot_].velocityY = velocityY;
}

void DirectX12BouncingBallRenderer::SetBallColor(float red, float green, float blue)
{
    slots_[selectedSlot_].colorR = (std::max)(0.0f, (std::min)(1.0f, red));
    slots_[selectedSlot_].colorG = (std::max)(0.0f, (std::min)(1.0f, green));
    slots_[selectedSlot_].colorB = (std::max)(0.0f, (std::min)(1.0f, blue));
}

void DirectX12BouncingBallRenderer::SelectObjectSlot(int slotIndex)
{
    selectedSlot_ = (std::max)(0, (std::min)(BGE_OBJECT_SLOT_COUNT - 1, slotIndex));
}

void DirectX12BouncingBallRenderer::SetObjectSelectionActive(bool active)
{
    objectSelectionActive_ = active;
}

void DirectX12BouncingBallRenderer::SetObjectSlotState(int slotIndex, const BgeObjectSlotState& slot)
{
    if (slotIndex < 0 || slotIndex >= BGE_OBJECT_SLOT_COUNT) {
        return;
    }
    slots_[slotIndex] = slot;
}

void DirectX12BouncingBallRenderer::SetGhostObjectSlotState(int slotIndex, const BgeObjectSlotState& slot)
{
    if (slotIndex < 0 || slotIndex >= BGE_OBJECT_SLOT_COUNT) {
        return;
    }
    ghostSlots_[slotIndex] = slot;
}

void DirectX12BouncingBallRenderer::SetSceneOverlayText(const std::vector<BgeSceneOverlayText>& overlays)
{
    sceneOverlayText_ = overlays;
}

void DirectX12BouncingBallRenderer::SetSceneGeometry(const std::vector<BgeColorVertex>& vertices)
{
    sceneGeometryVertices_ = vertices;
}

bool DirectX12BouncingBallRenderer::LoadBackgroundImage(const std::wstring& path)
{
    return LoadBackgroundImageMesh(path, backgroundVertices_, lastError_);
}

bool DirectX12BouncingBallRenderer::HasBall() const
{
    return slots_[selectedSlot_].visible;
}

bool DirectX12BouncingBallRenderer::CreateDeviceAndSwapChain()
{
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    HRESULT result = CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(result)) {
        SetError(L"CreateDXGIFactory1", result);
        return false;
    }

    result = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(device_.GetAddressOf()));
    if (FAILED(result)) {
        Microsoft::WRL::ComPtr<IDXGIAdapter> warpAdapter;
        result = factory->EnumWarpAdapter(IID_PPV_ARGS(warpAdapter.GetAddressOf()));
        if (SUCCEEDED(result)) {
            result = D3D12CreateDevice(warpAdapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(device_.GetAddressOf()));
        }
    }

    if (FAILED(result)) {
        SetError(L"D3D12CreateDevice", result);
        return false;
    }

    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    result = device_->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(commandQueue_.GetAddressOf()));
    if (FAILED(result)) {
        SetError(L"ID3D12Device::CreateCommandQueue", result);
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};
    swapChainDesc.BufferCount = FrameCount;
    swapChainDesc.Width = ClientWidth();
    swapChainDesc.Height = ClientHeight();
    swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    swapChainDesc.SampleDesc.Count = 1;

    Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain;
    result = factory->CreateSwapChainForHwnd(commandQueue_.Get(), hWnd_, &swapChainDesc, nullptr, nullptr, swapChain.GetAddressOf());
    if (FAILED(result)) {
        SetError(L"IDXGIFactory4::CreateSwapChainForHwnd", result);
        return false;
    }

    factory->MakeWindowAssociation(hWnd_, DXGI_MWA_NO_ALT_ENTER);
    result = swapChain.As(&swapChain_);
    if (FAILED(result)) {
        SetError(L"IDXGISwapChain1::As IDXGISwapChain3", result);
        return false;
    }

    frameIndex_ = swapChain_->GetCurrentBackBufferIndex();
    return true;
}

bool DirectX12BouncingBallRenderer::CreateRenderTargets()
{
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.NumDescriptors = FrameCount;
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    HRESULT result = device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(renderTargetHeap_.GetAddressOf()));
    if (FAILED(result)) {
        SetError(L"ID3D12Device::CreateDescriptorHeap", result);
        return false;
    }

    renderTargetDescriptorSize_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE renderTargetHandle = renderTargetHeap_->GetCPUDescriptorHandleForHeapStart();

    for (UINT frame = 0; frame < FrameCount; ++frame) {
        result = swapChain_->GetBuffer(frame, IID_PPV_ARGS(renderTargets_[frame].GetAddressOf()));
        if (FAILED(result)) {
            SetError(L"IDXGISwapChain3::GetBuffer", result);
            return false;
        }

        device_->CreateRenderTargetView(renderTargets_[frame].Get(), nullptr, renderTargetHandle);
        renderTargetHandle.ptr += renderTargetDescriptorSize_;
    }

    viewport_.TopLeftX = 0.0f;
    viewport_.TopLeftY = 0.0f;
    viewport_.Width = static_cast<float>((std::max)(ClientWidth(), 1u));
    viewport_.Height = static_cast<float>((std::max)(ClientHeight(), 1u));
    viewport_.MinDepth = 0.0f;
    viewport_.MaxDepth = 1.0f;

    scissorRect_.left = 0;
    scissorRect_.top = 0;
    scissorRect_.right = static_cast<LONG>((std::max)(ClientWidth(), 1u));
    scissorRect_.bottom = static_cast<LONG>((std::max)(ClientHeight(), 1u));
    return true;
}

bool DirectX12BouncingBallRenderer::CreateShadersAndPipeline()
{
    D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc{};
    rootSignatureDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    Microsoft::WRL::ComPtr<ID3DBlob> signature;
    Microsoft::WRL::ComPtr<ID3DBlob> errors;
    HRESULT result = D3D12SerializeRootSignature(&rootSignatureDesc, D3D_ROOT_SIGNATURE_VERSION_1, signature.GetAddressOf(), errors.GetAddressOf());
    if (FAILED(result)) {
        SetError(L"D3D12SerializeRootSignature", result);
        return false;
    }

    result = device_->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(rootSignature_.GetAddressOf()));
    if (FAILED(result)) {
        SetError(L"ID3D12Device::CreateRootSignature", result);
        return false;
    }

    Microsoft::WRL::ComPtr<ID3DBlob> vertexShader;
    Microsoft::WRL::ComPtr<ID3DBlob> pixelShader;
    result = D3DCompile(kVertexShaderSource, strlen(kVertexShaderSource), nullptr, nullptr, nullptr, "VSMain", "vs_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, vertexShader.GetAddressOf(), errors.ReleaseAndGetAddressOf());
    if (FAILED(result)) {
        SetError(L"D3DCompile vertex shader", result);
        return false;
    }

    result = D3DCompile(kPixelShaderSource, strlen(kPixelShaderSource), nullptr, nullptr, nullptr, "PSMain", "ps_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, pixelShader.GetAddressOf(), errors.ReleaseAndGetAddressOf());
    if (FAILED(result)) {
        SetError(L"D3DCompile pixel shader", result);
        return false;
    }

    D3D12_INPUT_ELEMENT_DESC inputElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 8, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };

    D3D12_RASTERIZER_DESC rasterizerDesc{};
    rasterizerDesc.FillMode = D3D12_FILL_MODE_SOLID;
    rasterizerDesc.CullMode = D3D12_CULL_MODE_NONE;
    rasterizerDesc.DepthClipEnable = TRUE;
    rasterizerDesc.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
    rasterizerDesc.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
    rasterizerDesc.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;

    D3D12_RENDER_TARGET_BLEND_DESC renderTargetBlendDesc{};
    renderTargetBlendDesc.BlendEnable = TRUE;
    renderTargetBlendDesc.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    renderTargetBlendDesc.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    renderTargetBlendDesc.BlendOp = D3D12_BLEND_OP_ADD;
    renderTargetBlendDesc.SrcBlendAlpha = D3D12_BLEND_ONE;
    renderTargetBlendDesc.DestBlendAlpha = D3D12_BLEND_ZERO;
    renderTargetBlendDesc.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    renderTargetBlendDesc.LogicOp = D3D12_LOGIC_OP_NOOP;
    renderTargetBlendDesc.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

    D3D12_BLEND_DESC blendDesc{};
    blendDesc.RenderTarget[0] = renderTargetBlendDesc;

    D3D12_DEPTH_STENCIL_DESC depthStencilDesc{};
    depthStencilDesc.DepthEnable = FALSE;
    depthStencilDesc.StencilEnable = FALSE;

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc{};
    pipelineDesc.InputLayout = { inputElements, static_cast<UINT>(std::size(inputElements)) };
    pipelineDesc.pRootSignature = rootSignature_.Get();
    pipelineDesc.VS = { vertexShader->GetBufferPointer(), vertexShader->GetBufferSize() };
    pipelineDesc.PS = { pixelShader->GetBufferPointer(), pixelShader->GetBufferSize() };
    pipelineDesc.RasterizerState = rasterizerDesc;
    pipelineDesc.BlendState = blendDesc;
    pipelineDesc.DepthStencilState = depthStencilDesc;
    pipelineDesc.SampleMask = (std::numeric_limits<UINT>::max)();
    pipelineDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pipelineDesc.NumRenderTargets = 1;
    pipelineDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    pipelineDesc.SampleDesc.Count = 1;

    result = device_->CreateGraphicsPipelineState(&pipelineDesc, IID_PPV_ARGS(pipelineState_.GetAddressOf()));
    if (FAILED(result)) {
        SetError(L"ID3D12Device::CreateGraphicsPipelineState", result);
        return false;
    }

    return true;
}

bool DirectX12BouncingBallRenderer::CreateCommandObjects()
{
    for (auto& allocator : commandAllocators_) {
        HRESULT result = device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(allocator.GetAddressOf()));
        if (FAILED(result)) {
            SetError(L"ID3D12Device::CreateCommandAllocator", result);
            return false;
        }
    }

    HRESULT result = device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocators_[frameIndex_].Get(), pipelineState_.Get(), IID_PPV_ARGS(commandList_.GetAddressOf()));
    if (FAILED(result)) {
        SetError(L"ID3D12Device::CreateCommandList", result);
        return false;
    }

    commandList_->Close();
    return true;
}

bool DirectX12BouncingBallRenderer::CreateVertexBuffer()
{
    D3D12_HEAP_PROPERTIES heapProperties{};
    heapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC resourceDesc{};
    resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    resourceDesc.Width = sizeof(BgeColorVertex) * kMaxVertexCount;
    resourceDesc.Height = 1;
    resourceDesc.DepthOrArraySize = 1;
    resourceDesc.MipLevels = 1;
    resourceDesc.SampleDesc.Count = 1;
    resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    HRESULT result = device_->CreateCommittedResource(
        &heapProperties,
        D3D12_HEAP_FLAG_NONE,
        &resourceDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(vertexBuffer_.GetAddressOf()));
    if (FAILED(result)) {
        SetError(L"ID3D12Device::CreateCommittedResource vertex buffer", result);
        return false;
    }

    D3D12_RANGE readRange{ 0, 0 };
    result = vertexBuffer_->Map(0, &readRange, reinterpret_cast<void**>(&vertexBufferData_));
    if (FAILED(result)) {
        SetError(L"ID3D12Resource::Map vertex buffer", result);
        return false;
    }

    vertexBufferView_.BufferLocation = vertexBuffer_->GetGPUVirtualAddress();
    vertexBufferView_.StrideInBytes = sizeof(BgeColorVertex);
    vertexBufferView_.SizeInBytes = sizeof(BgeColorVertex) * kMaxVertexCount;
    return true;
}

bool DirectX12BouncingBallRenderer::CreateFenceObjects()
{
    HRESULT result = device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(fence_.GetAddressOf()));
    if (FAILED(result)) {
        SetError(L"ID3D12Device::CreateFence", result);
        return false;
    }

    fenceEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!fenceEvent_) {
        lastError_ = L"CreateEventW for DirectX 12 fence failed";
        return false;
    }

    return true;
}

void DirectX12BouncingBallRenderer::BuildBallVertices(BgeColorVertex* vertices, int& vertexCount) const
{
    UINT width = (std::max)(ClientWidth(), 1u);
    UINT height = (std::max)(ClientHeight(), 1u);

    auto toNdcX = [width](float x) {
        return (x / static_cast<float>(width)) * 2.0f - 1.0f;
    };
    auto toNdcY = [height](float y) {
        return 1.0f - (y / static_cast<float>(height)) * 2.0f;
    };

    vertexCount = 0;
    auto appendRoundSlot = [&](const BgeObjectSlotState& slot, bool ghost) {
        if (!slot.visible || slot.isDeleted) {
            return;
        }

        float radius = ghost ? slot.radius * 1.08f : slot.radius;
        float alpha = ghost ? (std::min)(0.42f, slot.colorA * 0.55f) : slot.colorA;
        float centerRed = ghost ? 0.16f + slot.colorR * 0.18f : (std::min)(1.0f, slot.colorR + 0.15f);
        float centerGreen = ghost ? 0.16f + slot.colorG * 0.18f : (std::min)(1.0f, slot.colorG + 0.15f);
        float centerBlue = ghost ? 0.18f + slot.colorB * 0.22f : (std::min)(1.0f, slot.colorB + 0.15f);
        float edgeRed = ghost ? 0.10f + slot.colorR * 0.16f : slot.colorR;
        float edgeGreen = ghost ? 0.10f + slot.colorG * 0.16f : slot.colorG;
        float edgeBlue = ghost ? 0.12f + slot.colorB * 0.20f : slot.colorB;

        BgeColorVertex center{
            toNdcX(slot.x),
            toNdcY(slot.y),
            centerRed,
            centerGreen,
            centerBlue,
            alpha,
        };

        for (int segment = 0; segment < kBallSegments; ++segment) {
            float angle0 = (static_cast<float>(segment) / kBallSegments) * 2.0f * kPi;
            float angle1 = (static_cast<float>(segment + 1) / kBallSegments) * 2.0f * kPi;

            BgeColorVertex edge0{
                toNdcX(slot.x + std::cos(angle0) * radius),
                toNdcY(slot.y + std::sin(angle0) * radius),
                edgeRed,
                edgeGreen,
                edgeBlue,
                alpha,
            };
            BgeColorVertex edge1{
                toNdcX(slot.x + std::cos(angle1) * radius),
                toNdcY(slot.y + std::sin(angle1) * radius),
                edgeRed,
                edgeGreen,
                edgeBlue,
                alpha,
            };

            vertices[vertexCount++] = center;
            vertices[vertexCount++] = edge0;
            vertices[vertexCount++] = edge1;
        }
    };

    auto appendAsteroidSlot = [&](const BgeObjectSlotState& slot, bool ghost) {
        if (!slot.visible || slot.isDeleted) {
            return;
        }

        float radius = ghost ? slot.radius * 1.10f : slot.radius;
        float alpha = ghost ? (std::min)(0.38f, slot.colorA * 0.50f) : slot.colorA;

        if (slot.renderStyle == BgeObjectRenderStyle::Outline) {
            float xs[BGE_ASTEROID_POINT_COUNT];
            float ys[BGE_ASTEROID_POINT_COUNT];
            for (int i = 0; i < BGE_ASTEROID_POINT_COUNT; ++i) {
                float angle = (static_cast<float>(i) / BGE_ASTEROID_POINT_COUNT) * 2.0f * kPi;
                float r = radius * BGE_ASTEROID_RADIUS_PROFILE[static_cast<size_t>(i)];
                xs[i] = slot.x + std::cos(angle) * r;
                ys[i] = slot.y + std::sin(angle) * r;
            }
            BgeAppendStrokedPolygon(vertices, vertexCount, kMaxVertexCount,
                                    xs, ys, BGE_ASTEROID_POINT_COUNT, true,
                                    slot.outlineThickness,
                                    slot.colorR, slot.colorG, slot.colorB, alpha,
                                    static_cast<float>(width), static_cast<float>(height));
            return;
        }

        float centerRed = ghost ? 0.16f + slot.colorR * 0.16f : (std::min)(1.0f, slot.colorR + 0.18f);
        float centerGreen = ghost ? 0.16f + slot.colorG * 0.16f : (std::min)(1.0f, slot.colorG + 0.16f);
        float centerBlue = ghost ? 0.18f + slot.colorB * 0.18f : (std::min)(1.0f, slot.colorB + 0.12f);
        float edgeRed = ghost ? 0.10f + slot.colorR * 0.14f : slot.colorR;
        float edgeGreen = ghost ? 0.10f + slot.colorG * 0.14f : slot.colorG;
        float edgeBlue = ghost ? 0.12f + slot.colorB * 0.16f : slot.colorB;

        BgeColorVertex center{ toNdcX(slot.x), toNdcY(slot.y), centerRed, centerGreen, centerBlue, alpha };
        for (int segment = 0; segment < BGE_ASTEROID_POINT_COUNT; ++segment) {
            int nextSegment = (segment + 1) % BGE_ASTEROID_POINT_COUNT;
            float angle0 = (static_cast<float>(segment) / BGE_ASTEROID_POINT_COUNT) * 2.0f * kPi;
            float angle1 = (static_cast<float>(nextSegment) / BGE_ASTEROID_POINT_COUNT) * 2.0f * kPi;
            float radius0 = radius * BGE_ASTEROID_RADIUS_PROFILE[static_cast<size_t>(segment)];
            float radius1 = radius * BGE_ASTEROID_RADIUS_PROFILE[static_cast<size_t>(nextSegment)];
            float shade0 = 0.80f + (segment % 3) * 0.07f;
            float shade1 = 0.80f + (nextSegment % 3) * 0.07f;

            BgeColorVertex edge0{
                toNdcX(slot.x + std::cos(angle0) * radius0),
                toNdcY(slot.y + std::sin(angle0) * radius0),
                (std::min)(1.0f, edgeRed * shade0),
                (std::min)(1.0f, edgeGreen * shade0),
                (std::min)(1.0f, edgeBlue * shade0),
                alpha,
            };
            BgeColorVertex edge1{
                toNdcX(slot.x + std::cos(angle1) * radius1),
                toNdcY(slot.y + std::sin(angle1) * radius1),
                (std::min)(1.0f, edgeRed * shade1),
                (std::min)(1.0f, edgeGreen * shade1),
                (std::min)(1.0f, edgeBlue * shade1),
                alpha,
            };

            vertices[vertexCount++] = center;
            vertices[vertexCount++] = edge0;
            vertices[vertexCount++] = edge1;
        }
    };

    auto appendVectorShipSlot = [&](const BgeObjectSlotState& slot, bool ghost) {
        if (!slot.visible || slot.isDeleted) {
            return;
        }

        float radius = ghost ? slot.radius * 1.12f : slot.radius;
        float alpha = ghost ? (std::min)(0.40f, slot.colorA * 0.52f) : slot.colorA;
        // Prefer authored heading so the ship can rotate while stationary.
        // Fall back to velocity for legacy slots that never set heading.
        float directionX = slot.headingX;
        float directionY = slot.headingY;
        float length = std::sqrt(directionX * directionX + directionY * directionY);
        if (length < 0.001f) {
            directionX = slot.velocityX;
            directionY = slot.velocityY;
            length = std::sqrt(directionX * directionX + directionY * directionY);
        }
        if (length < 1.0f) {
            // Default to "up" (screen Y+ is down, so up = -1) to match the
            // Asteroids spawn convention. Defaulting to (1,0) here caused
            // a one-frame flicker pointing right whenever the slot was
            // momentarily stationary with no authored heading (e.g. just
            // after a visibility-mode key press).
            directionX = 0.0f;
            directionY = -1.0f;
            length = 1.0f;
        }
        float unitX = directionX / length;
        float unitY = directionY / length;
        float perpendicularX = -unitY;
        float perpendicularY = unitX;

        float noseX = slot.x + unitX * radius * 1.45f;
        float noseY = slot.y + unitY * radius * 1.45f;
        float tailX = slot.x - unitX * radius * 0.78f;
        float tailY = slot.y - unitY * radius * 0.78f;
        float leftX = tailX + perpendicularX * radius * 0.72f;
        float leftY = tailY + perpendicularY * radius * 0.72f;
        float rightX = tailX - perpendicularX * radius * 0.72f;
        float rightY = tailY - perpendicularY * radius * 0.72f;
        float notchX = slot.x - unitX * radius * 0.10f;
        float notchY = slot.y - unitY * radius * 0.10f;

        if (slot.renderStyle == BgeObjectRenderStyle::Outline) {
            float xs[4] = { noseX, leftX, notchX, rightX };
            float ys[4] = { noseY, leftY, notchY, rightY };
            BgeAppendStrokedPolygon(vertices, vertexCount, kMaxVertexCount,
                                    xs, ys, 4, true,
                                    slot.outlineThickness,
                                    slot.colorR, slot.colorG, slot.colorB, alpha,
                                    static_cast<float>(width), static_cast<float>(height));
            return;
        }

        float red = ghost ? 0.12f + slot.colorR * 0.16f : slot.colorR;
        float green = ghost ? 0.14f + slot.colorG * 0.18f : slot.colorG;
        float blue = ghost ? 0.16f + slot.colorB * 0.20f : slot.colorB;
        auto makeVertex = [&](float x, float y, float shade) {
            return BgeColorVertex{ toNdcX(x), toNdcY(y), (std::min)(1.0f, red * shade), (std::min)(1.0f, green * shade), (std::min)(1.0f, blue * shade), alpha };
        };

        vertices[vertexCount++] = makeVertex(noseX, noseY, 1.22f);
        vertices[vertexCount++] = makeVertex(leftX, leftY, 0.92f);
        vertices[vertexCount++] = makeVertex(notchX, notchY, 0.62f);
        vertices[vertexCount++] = makeVertex(noseX, noseY, 1.22f);
        vertices[vertexCount++] = makeVertex(notchX, notchY, 0.62f);
        vertices[vertexCount++] = makeVertex(rightX, rightY, 0.92f);
    };

    auto appendLineSlot = [&](const BgeObjectSlotState& slot, bool ghost) {
        if (!slot.visible || slot.isDeleted) {
            return;
        }

        float directionX = slot.velocityX;
        float directionY = slot.velocityY;
        float length = std::sqrt(directionX * directionX + directionY * directionY);
        if (length < 1.0f) {
            directionX = 1.0f;
            directionY = 0.0f;
            length = 1.0f;
        }
        float unitX = directionX / length;
        float unitY = directionY / length;
        float perpendicularX = -unitY;
        float perpendicularY = unitX;
        float halfLength = (std::max)(12.0f, slot.radius * 3.2f) * (ghost ? 1.15f : 1.0f);
        float halfWidth = (std::max)(2.0f, slot.radius * 0.38f) * (ghost ? 1.2f : 1.0f);
        float alpha = ghost ? (std::min)(0.34f, slot.colorA * 0.45f) : slot.colorA;
        float red = ghost ? 0.18f + slot.colorR * 0.18f : slot.colorR;
        float green = ghost ? 0.16f + slot.colorG * 0.18f : slot.colorG;
        float blue = ghost ? 0.12f + slot.colorB * 0.16f : slot.colorB;
        auto makeVertex = [&](float x, float y, float shade) {
            return BgeColorVertex{ toNdcX(x), toNdcY(y), (std::min)(1.0f, red * shade), (std::min)(1.0f, green * shade), (std::min)(1.0f, blue * shade), alpha };
        };

        float headX = slot.x + unitX * halfLength;
        float headY = slot.y + unitY * halfLength;
        float tailX = slot.x - unitX * halfLength;
        float tailY = slot.y - unitY * halfLength;
        BgeColorVertex headLeft = makeVertex(headX + perpendicularX * halfWidth, headY + perpendicularY * halfWidth, 1.12f);
        BgeColorVertex headRight = makeVertex(headX - perpendicularX * halfWidth, headY - perpendicularY * halfWidth, 1.12f);
        BgeColorVertex tailLeft = makeVertex(tailX + perpendicularX * halfWidth, tailY + perpendicularY * halfWidth, 0.82f);
        BgeColorVertex tailRight = makeVertex(tailX - perpendicularX * halfWidth, tailY - perpendicularY * halfWidth, 0.82f);

        vertices[vertexCount++] = headLeft;
        vertices[vertexCount++] = tailLeft;
        vertices[vertexCount++] = tailRight;
        vertices[vertexCount++] = headLeft;
        vertices[vertexCount++] = tailRight;
        vertices[vertexCount++] = headRight;
    };

    auto appendUfoSlot = [&](const BgeObjectSlotState& slot, bool ghost) {
        if (!slot.visible || slot.isDeleted) {
            return;
        }

        float radius = ghost ? slot.radius * 1.10f : slot.radius;
        float alpha = ghost ? (std::min)(0.38f, slot.colorA * 0.50f) : slot.colorA;
        float halfWidth = radius * 1.65f;
        float hullTop = radius * 0.34f;
        float hullBottom = radius * 0.38f;
        float domeTop = radius * 0.82f;
        float domeHalf = radius * 0.62f;

        float hullX[6] = {
            slot.x - halfWidth,
            slot.x - radius * 0.78f,
            slot.x + radius * 0.78f,
            slot.x + halfWidth,
            slot.x + radius * 0.70f,
            slot.x - radius * 0.70f,
        };
        float hullY[6] = {
            slot.y,
            slot.y - hullTop,
            slot.y - hullTop,
            slot.y,
            slot.y + hullBottom,
            slot.y + hullBottom,
        };
        float domeX[4] = {
            slot.x - domeHalf,
            slot.x - radius * 0.30f,
            slot.x + radius * 0.30f,
            slot.x + domeHalf,
        };
        float domeY[4] = {
            slot.y - hullTop,
            slot.y - domeTop,
            slot.y - domeTop,
            slot.y - hullTop,
        };

        if (slot.renderStyle == BgeObjectRenderStyle::Outline) {
            BgeAppendStrokedPolygon(vertices, vertexCount, kMaxVertexCount,
                                    hullX, hullY, 6, true,
                                    slot.outlineThickness,
                                    slot.colorR, slot.colorG, slot.colorB, alpha,
                                    static_cast<float>(width), static_cast<float>(height));
            BgeAppendStrokedPolygon(vertices, vertexCount, kMaxVertexCount,
                                    domeX, domeY, 4, false,
                                    slot.outlineThickness,
                                    slot.colorR, slot.colorG, slot.colorB, alpha,
                                    static_cast<float>(width), static_cast<float>(height));
            return;
        }

        float red = ghost ? 0.14f + slot.colorR * 0.16f : slot.colorR;
        float green = ghost ? 0.16f + slot.colorG * 0.18f : slot.colorG;
        float blue = ghost ? 0.18f + slot.colorB * 0.20f : slot.colorB;
        auto makeVertex = [&](float x, float y, float shade) {
            return BgeColorVertex{ toNdcX(x), toNdcY(y), (std::min)(1.0f, red * shade), (std::min)(1.0f, green * shade), (std::min)(1.0f, blue * shade), alpha };
        };

        BgeColorVertex center = makeVertex(slot.x, slot.y, 1.12f);
        for (int index = 0; index < 6; ++index) {
            int next = (index + 1) % 6;
            vertices[vertexCount++] = center;
            vertices[vertexCount++] = makeVertex(hullX[index], hullY[index], index < 3 ? 1.18f : 0.82f);
            vertices[vertexCount++] = makeVertex(hullX[next], hullY[next], next < 3 ? 1.18f : 0.82f);
        }
        vertices[vertexCount++] = makeVertex(domeX[0], domeY[0], 0.92f);
        vertices[vertexCount++] = makeVertex(domeX[1], domeY[1], 1.24f);
        vertices[vertexCount++] = makeVertex(domeX[2], domeY[2], 1.24f);
        vertices[vertexCount++] = makeVertex(domeX[0], domeY[0], 0.92f);
        vertices[vertexCount++] = makeVertex(domeX[2], domeY[2], 1.24f);
        vertices[vertexCount++] = makeVertex(domeX[3], domeY[3], 0.92f);
    };

    auto appendObjectSlot = [&](const BgeObjectSlotState& slot, bool ghost) {
        if (slot.shape == BgeObjectShape::Line) {
            appendLineSlot(slot, ghost);
        }
        else if (slot.shape == BgeObjectShape::Ufo) {
            appendUfoSlot(slot, ghost);
        }
        else if (slot.shape == BgeObjectShape::Runner) {
            BgeAppendRunnerGlyph(vertices, vertexCount, kMaxVertexCount,
                                 slot, ghost, static_cast<float>(width), static_cast<float>(height));
        }
        else if (slot.shape == BgeObjectShape::Quipu) {
            BgeAppendQuipuGlyph(vertices, vertexCount, kMaxVertexCount,
                                slot, ghost, static_cast<float>(width), static_cast<float>(height));
        }
        else if (slot.shape == BgeObjectShape::VectorShip) {
            appendVectorShipSlot(slot, ghost);
        }
        else if (slot.shape == BgeObjectShape::Asteroid) {
            appendAsteroidSlot(slot, ghost);
        }
        else {
            appendRoundSlot(slot, ghost);
        }
    };

    auto appendRing = [&](const BgeObjectSlotState& slot, float innerRadius, float outerRadius, float red, float green, float blue) {
        if (!slot.visible || slot.isDeleted) {
            return;
        }

        for (int segment = 0; segment < kBallSegments; ++segment) {
            float angle0 = (static_cast<float>(segment) / kBallSegments) * 2.0f * kPi;
            float angle1 = (static_cast<float>(segment + 1) / kBallSegments) * 2.0f * kPi;

            BgeColorVertex inner0{ toNdcX(slot.x + std::cos(angle0) * innerRadius), toNdcY(slot.y + std::sin(angle0) * innerRadius), red, green, blue, 1.0f };
            BgeColorVertex outer0{ toNdcX(slot.x + std::cos(angle0) * outerRadius), toNdcY(slot.y + std::sin(angle0) * outerRadius), red, green, blue, 1.0f };
            BgeColorVertex inner1{ toNdcX(slot.x + std::cos(angle1) * innerRadius), toNdcY(slot.y + std::sin(angle1) * innerRadius), red, green, blue, 1.0f };
            BgeColorVertex outer1{ toNdcX(slot.x + std::cos(angle1) * outerRadius), toNdcY(slot.y + std::sin(angle1) * outerRadius), red, green, blue, 1.0f };

            vertices[vertexCount++] = inner0;
            vertices[vertexCount++] = outer0;
            vertices[vertexCount++] = outer1;
            vertices[vertexCount++] = inner0;
            vertices[vertexCount++] = outer1;
            vertices[vertexCount++] = inner1;
        }
    };

    for (const auto& slot : ghostSlots_) {
        appendObjectSlot(slot, true);
    }
    for (const auto& slot : slots_) {
        appendObjectSlot(slot, false);
    }

    for (const auto& slot : slots_) {
        if (slot.shape == BgeObjectShape::Runner) {
            continue;
        }
        if (slot.deleteMarked) {
            appendRing(slot, slot.radius + 3.0f, slot.radius + 6.0f, 1.0f, 0.08f, 0.08f);
        }
        if (slot.collisionDetected) {
            appendRing(slot, slot.radius + 6.0f, slot.radius + 9.0f, 1.0f, 0.86f, 0.12f);
        }
    }

    if (objectSelectionActive_ && selectedSlot_ >= 0 && selectedSlot_ < BGE_OBJECT_SLOT_COUNT) {
        const BgeObjectSlotState& selectedSlot = slots_[selectedSlot_];
        if (selectedSlot.shape != BgeObjectShape::Runner) {
            appendRing(selectedSlot, selectedSlot.radius + 8.0f, selectedSlot.radius + 11.0f, 0.25f, 1.0f, 0.45f);
        }
    }

    if (objectSelectionActive_ && slots_[selectedSlot_].visible && !slots_[selectedSlot_].isDeleted) {
        AddVectorArrow(vertices, vertexCount, slots_[selectedSlot_]);
    }

    for (const auto& overlay : sceneOverlayText_) {
        BgeAppendSceneOverlayText(vertices, vertexCount, kMaxVertexCount, overlay, static_cast<float>(width), static_cast<float>(height));
    }
}

void DirectX12BouncingBallRenderer::AddVectorArrow(BgeColorVertex* vertices, int& vertexCount, const BgeObjectSlotState& slot) const
{
    UINT width = (std::max)(ClientWidth(), 1u);
    UINT height = (std::max)(ClientHeight(), 1u);
    float tipX = slot.x + slot.velocityX * BGE_VELOCITY_ARROW_SCALE;
    float tipY = slot.y + slot.velocityY * BGE_VELOCITY_ARROW_SCALE;
    float dx = tipX - slot.x;
    float dy = tipY - slot.y;
    float length = std::sqrt(dx * dx + dy * dy);
    if (length < 1.0f) return;

    float ux = dx / length;
    float uy = dy / length;
    float px = -uy;
    float py = ux;
    float shaftWidth = 5.0f;
    float headLength = 18.0f;
    float baseX = tipX - ux * headLength;
    float baseY = tipY - uy * headLength;
    auto makeVertex = [width, height](float x, float y) {
        return BgeColorVertex{ (x / static_cast<float>(width)) * 2.0f - 1.0f, 1.0f - (y / static_cast<float>(height)) * 2.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    };

    BgeColorVertex s0 = makeVertex(slot.x + px * shaftWidth, slot.y + py * shaftWidth);
    BgeColorVertex s1 = makeVertex(slot.x - px * shaftWidth, slot.y - py * shaftWidth);
    BgeColorVertex s2 = makeVertex(baseX + px * shaftWidth, baseY + py * shaftWidth);
    BgeColorVertex s3 = makeVertex(baseX - px * shaftWidth, baseY - py * shaftWidth);
    BgeColorVertex h0 = makeVertex(tipX, tipY);
    BgeColorVertex h1 = makeVertex(baseX + px * headLength * 0.55f, baseY + py * headLength * 0.55f);
    BgeColorVertex h2 = makeVertex(baseX - px * headLength * 0.55f, baseY - py * headLength * 0.55f);

    vertices[vertexCount++] = s0;
    vertices[vertexCount++] = s1;
    vertices[vertexCount++] = s2;
    vertices[vertexCount++] = s2;
    vertices[vertexCount++] = s1;
    vertices[vertexCount++] = s3;
    vertices[vertexCount++] = h0;
    vertices[vertexCount++] = h1;
    vertices[vertexCount++] = h2;
}

void DirectX12BouncingBallRenderer::ResetBallPosition(BgeObjectSlotState& slot)
{
    float width = static_cast<float>((std::max)(ClientWidth(), 1u));
    float height = static_cast<float>((std::max)(ClientHeight(), 1u));
    float slotOffset = static_cast<float>(selectedSlot_) * 24.0f;
    slot.x = (std::min)(width - slot.radius, (std::max)(slot.radius, width * 0.28f + slotOffset));
    slot.y = (std::max)(BgeRenderTopInset() + slot.radius, height * 0.45f);
}

void DirectX12BouncingBallRenderer::WaitForGpu()
{
    if (!commandQueue_ || !fence_ || !fenceEvent_) {
        return;
    }

    UINT64 signalValue = fenceValue_++;
    HRESULT result = commandQueue_->Signal(fence_.Get(), signalValue);
    if (FAILED(result)) {
        SetError(L"ID3D12CommandQueue::Signal", result);
        return;
    }

    if (fence_->GetCompletedValue() < signalValue) {
        result = fence_->SetEventOnCompletion(signalValue, fenceEvent_);
        if (FAILED(result)) {
            SetError(L"ID3D12Fence::SetEventOnCompletion", result);
            return;
        }
        WaitForSingleObject(fenceEvent_, INFINITE);
    }
}

void DirectX12BouncingBallRenderer::SetError(const wchar_t* context, HRESULT result)
{
    std::wstringstream stream;
    stream << context << L" failed with HRESULT 0x" << std::hex << static_cast<unsigned long>(result);
    lastError_ = stream.str();
}

UINT DirectX12BouncingBallRenderer::ClientWidth() const
{
    RECT rect{};
    if (!hWnd_ || !GetClientRect(hWnd_, &rect)) {
        return 1;
    }
    return static_cast<UINT>((std::max)(rect.right - rect.left, 1L));
}

UINT DirectX12BouncingBallRenderer::ClientHeight() const
{
    RECT rect{};
    if (!hWnd_ || !GetClientRect(hWnd_, &rect)) {
        return 1;
    }
    return static_cast<UINT>((std::max)(rect.bottom - rect.top, 1L));
}
bool DirectX12BouncingBallRenderer::PreparePreview()
{
    if (!previewPipeline_) {
        Microsoft::WRL::ComPtr<ID3DBlob> vs,ps;
        if (!BgeCompilePreview(&vs,&ps)) return false;
        const D3D12_INPUT_ELEMENT_DESC layout[] = {
            {"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,16,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,28,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}
        };
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        p.InputLayout = {layout,3};
        p.pRootSignature = rootSignature_.Get();
        p.VS = {vs->GetBufferPointer(),vs->GetBufferSize()};
        p.PS = {ps->GetBufferPointer(),ps->GetBufferSize()};
        p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        p.RasterizerState.DepthClipEnable = TRUE;
        p.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        p.DepthStencilState.DepthEnable = TRUE;
        p.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        p.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        p.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        p.SampleMask = UINT_MAX;
        p.SampleDesc.Count = 1;
        p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.NumRenderTargets = 1;
        p.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        if (FAILED(device_->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&previewPipeline_)))) return false;
    }
    if (!previewDepth_) {
        D3D12_DESCRIPTOR_HEAP_DESC heap{};
        heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        heap.NumDescriptors = 1;
        if (!previewHeap_ && FAILED(device_->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&previewHeap_)))) return false;
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width = static_cast<UINT>(viewport_.Width);
        d.Height = static_cast<UINT>(viewport_.Height);
        d.MipLevels = d.DepthOrArraySize = d.SampleDesc.Count = 1;
        d.Format = DXGI_FORMAT_D32_FLOAT;
        d.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_HEAP_PROPERTIES props{};
        props.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_CLEAR_VALUE clear{};
        clear.Format = d.Format;
        clear.DepthStencil.Depth = 1.f;
        if (FAILED(device_->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&d,
                D3D12_RESOURCE_STATE_DEPTH_WRITE,&clear,IID_PPV_ARGS(&previewDepth_)))) return false;
        device_->CreateDepthStencilView(previewDepth_.Get(),nullptr,previewHeap_->GetCPUDescriptorHandleForHeapStart());
    }
    return true;
}
