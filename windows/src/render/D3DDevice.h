#pragma once
#include <Windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <wrl/client.h>
#include <stdexcept>
#include <string>
#include <array>
namespace visual_spc {
inline void checkGpu(HRESULT hr) {
    if (FAILED(hr)) throw std::runtime_error("Direct3D failure: " + std::to_string(static_cast<unsigned long>(hr)));
}
class D3DDevice {
    Microsoft::WRL::ComPtr<IDXGISwapChain2> swap_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> backBuffer_;
    HANDLE latency_ = nullptr;
    bool smooth_ = false;
    struct TimingSlot {
        Microsoft::WRL::ComPtr<ID3D11Query> frequency, start, end;
        bool pending = false, discard = false;
    };
    std::array<TimingSlot, 3> timers_{};
    unsigned timerIndex_ = 0;
    bool measuring_ = false, timingUnavailable_ = false;
    void makeBackBuffer();
public:
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    bool software = false;
    std::wstring adapterName;
    explicit D3DDevice(HWND window, bool warp = false);
    ~D3DDevice();
    HANDLE latencyHandle() const noexcept { return latency_; }
    void resize(unsigned width, unsigned height);
    bool smooth() const noexcept { return smooth_; }
    [[nodiscard]] bool setSmooth(bool smooth);
    unsigned bufferCount() const;
    unsigned frameLatency() const;
    void resetTiming() noexcept;
    double beginTiming() noexcept;
    void endTiming() noexcept;
    void begin();
    HRESULT present(unsigned syncInterval) noexcept;
};
}
