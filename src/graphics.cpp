#include "graphics.h"
#include "hooks.h"
#include "runtime.h"
#include <cstring>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

namespace fp {
namespace {
// These slots belong to the Windows DXGI interfaces.
constexpr size_t presentSlot = 8;
constexpr size_t present1Slot = 22;
constexpr size_t createSwapChainForHwndSlot = 15;
} // namespace

using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn =
    HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
static PresentFn nativePresent;
static Present1Fn nativePresent1;

// The renderer uses the present counter to keep textures alive through a frame.
static HRESULT STDMETHODCALLTYPE hookedPresent(IDXGISwapChain* chain, UINT sync, UINT flags) {
    ++runtime.presentedFrames;
    return nativePresent(chain, sync, flags);
}
static HRESULT STDMETHODCALLTYPE hookedPresent1(
    IDXGISwapChain1* chain, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* parameters) {
    ++runtime.presentedFrames;
    return nativePresent1(chain, sync, flags, parameters);
}

using CreateSwapChainFn = HRESULT(STDMETHODCALLTYPE*)(
    IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*,
    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*, IDXGISwapChain1**);
static CreateSwapChainFn nativeCreateSwapChain;
static HRESULT STDMETHODCALLTYPE hookedCreateSwapChain(
    IDXGIFactory2* factory, IUnknown* device, HWND window, const DXGI_SWAP_CHAIN_DESC1* description,
    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen, IDXGIOutput* output,
    IDXGISwapChain1** chain) {
    HRESULT result =
        nativeCreateSwapChain(factory, device, window, description, fullscreen, output, chain);
    if (FAILED(result) || !chain || !*chain)
        return result;

    auto vtable = *reinterpret_cast<void***>(*chain);
    auto& present = vtable[presentSlot];
    auto& present1 = vtable[present1Slot];
    if (present != reinterpret_cast<void*>(hookedPresent))
        nativePresent = reinterpret_cast<PresentFn>(
            replacePointer(&present, reinterpret_cast<void*>(hookedPresent)));
    if (present1 != reinterpret_cast<void*>(hookedPresent1))
        nativePresent1 = reinterpret_cast<Present1Fn>(
            replacePointer(&present1, reinterpret_cast<void*>(hookedPresent1)));
    return result;
}

// The device's DXGI factory creates the swap chain whose Present calls we track.
static void observeSwapChainCreation(ID3D11Device* device) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(dxgi.GetAddressOf()))) ||
        FAILED(dxgi->GetAdapter(adapter.GetAddressOf())))
        return;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))
        return;

    void** vtable = *reinterpret_cast<void***>(factory.Get());
    auto& createSwapChain = vtable[createSwapChainForHwndSlot];
    if (createSwapChain != reinterpret_cast<void*>(hookedCreateSwapChain))
        nativeCreateSwapChain = reinterpret_cast<CreateSwapChainFn>(
            replacePointer(&createSwapChain, reinterpret_cast<void*>(hookedCreateSwapChain)));
}

using CreateDeviceFn = decltype(&D3D11CreateDevice);
static CreateDeviceFn nativeCreateDevice;
static HRESULT WINAPI hookedCreateDevice(
    IDXGIAdapter* adapter, D3D_DRIVER_TYPE driverType, HMODULE software, UINT flags,
    const D3D_FEATURE_LEVEL* featureLevels, UINT featureLevelCount, UINT sdkVersion,
    ID3D11Device** device, D3D_FEATURE_LEVEL* selectedLevel, ID3D11DeviceContext** context) {
    HRESULT result = nativeCreateDevice(
        adapter, driverType, software, flags, featureLevels, featureLevelCount, sdkVersion, device,
        selectedLevel, context);
    if (SUCCEEDED(result) && device && *device) {
        runtime.d3dDeviceCreated = true;
        observeSwapChainCreation(*device);
    }
    return result;
}

static void visitGraphicsImport(const char* name, void** slot) {
    if (!strcmp(name, "D3D11CreateDevice"))
        nativeCreateDevice = reinterpret_cast<CreateDeviceFn>(
            replacePointer(slot, reinterpret_cast<void*>(hookedCreateDevice)));
}

void installGraphicsImports() {
    visitImports(visitGraphicsImport);
}

} // namespace fp
