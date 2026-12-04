#include "uwp_xb1_host.h"

#include <windows.h>
#include <d3d11_1.h>
#include <dxgi1_3.h>
#include <wrl/client.h>

#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.System.Profile.h>
#include <winrt/Windows.UI.Core.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#if defined(UWP_XB1_USE_SDL3)
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#endif

namespace {

using Microsoft::WRL::ComPtr;
using namespace winrt;
using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::System;
using namespace winrt::Windows::System::Profile;
using namespace winrt::Windows::UI::Core;

std::mutex g_log_mutex;
FILE *g_log_file = nullptr;
int g_backbuffer_width = 1920;
int g_backbuffer_height = 1080;

std::string wide_to_utf8(const std::wstring &text)
{
    if (text.empty()) {
        return {};
    }
    int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                   nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                        out.data(), size, nullptr, nullptr);
    return out;
}

void open_log_file(const std::filesystem::path &root)
{
    std::lock_guard<std::mutex> guard(g_log_mutex);
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    const auto log_path = root / L"chupathingyce_xb1.log";
    FILE *fp = nullptr;
    if (_wfopen_s(&fp, log_path.c_str(), L"a") == 0 && fp) {
        setvbuf(fp, nullptr, _IONBF, 0);
        if (g_log_file) {
            fclose(g_log_file);
        }
        g_log_file = fp;
        fprintf(g_log_file, "\n=== ChupathingyCE XB1 UWP D3D11 (FL 10_1) log opened ===\n");
    }
}

bool directory_writable(const std::filesystem::path &root)
{
    std::error_code ec;
    if (!std::filesystem::is_directory(root.parent_path(), ec)) {
        return false;
    }
    std::filesystem::create_directories(root, ec);
    if (ec) {
        return false;
    }
    const auto probe = root / (L".xb1-write-probe-" + std::to_wstring(GetCurrentProcessId()));
    std::ofstream out(probe, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out.put('1');
    out.close();
    if (!out) {
        return false;
    }
    std::filesystem::remove(probe, ec);
    return !ec;
}

bool has_ui_map(const std::filesystem::path &root)
{
    std::error_code ec;
    return std::filesystem::is_regular_file(root / L"maps" / L"ui.map", ec);
}

void copy_cstr(char *dst, size_t dst_size, const std::string &src)
{
    if (!dst || dst_size == 0) {
        return;
    }
    strncpy_s(dst, dst_size, src.c_str(), _TRUNCATE);
}

} // namespace

extern "C" void uwp_xb1_logf(const char *format, ...)
{
    char buffer[2048];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    std::lock_guard<std::mutex> guard(g_log_mutex);
    OutputDebugStringA(buffer);
    OutputDebugStringA("\n");
    if (g_log_file) {
        fprintf(g_log_file, "%s\n", buffer);
        fflush(g_log_file);
    }
}

extern "C" void uwp_xb1_get_backbuffer_size(int *width, int *height)
{
    if (width) {
        *width = g_backbuffer_width;
    }
    if (height) {
        *height = g_backbuffer_height;
    }
}

extern "C" void *uwp_xb1_get_core_window_from_sdl(void *sdl_window)
{
#if defined(UWP_XB1_USE_SDL3)
    if (!sdl_window) {
        return nullptr;
    }
    /*
     * Verified against XboxEmulationHub/SDL3-uwp (include/SDL3/SDL_video.h):
     * SDL_PROP_WINDOW_WINRT_WINDOW_POINTER returns the IInspectable* CoreWindow,
     * which bgfx's dxgi.cpp passes directly to CreateSwapChainForCoreWindow when
     * bgfx::PlatformData::ndt == NULL.
     */
    return SDL_GetPointerProperty(SDL_GetWindowProperties(static_cast<SDL_Window *>(sdl_window)),
                                  SDL_PROP_WINDOW_WINRT_WINDOW_POINTER, nullptr);
#else
    (void)sdl_window;
    if (auto cw = CoreWindow::GetForCurrentThread()) {
        return winrt::get_unknown(cw);
    }
    return nullptr;
#endif
}

extern "C" int uwp_xb1_probe_storage(char *data_root, size_t data_root_size,
                                     char *save_root, size_t save_root_size,
                                     int *out_has_ui_map)
{
    const auto local_folder = ApplicationData::Current().LocalFolder().Path();
    const std::filesystem::path legacy_internal = std::filesystem::path(local_folder.c_str()) / L"Warthog";
    std::filesystem::path writable_root = legacy_internal;
    open_log_file(legacy_internal);

    const bool is_xbox = AnalyticsInfo::VersionInfo().DeviceFamily() == L"Windows.Xbox";
    const std::filesystem::path dev_files_root = LR"(D:\DevelopmentFiles\Warthog)";
    if (is_xbox && directory_writable(dev_files_root)) {
        writable_root = dev_files_root;
        open_log_file(writable_root);
        uwp_xb1_logf("storage: using Xbox internal development root %s", wide_to_utf8(writable_root.wstring()).c_str());
    } else {
        uwp_xb1_logf("storage: using LocalState root %s", wide_to_utf8(writable_root.wstring()).c_str());
    }

    std::vector<std::filesystem::path> candidates{writable_root};
    if (writable_root != legacy_internal) {
        candidates.push_back(legacy_internal);
    }
    for (wchar_t drive = L'D'; drive <= L'Z'; ++drive) {
        if (is_xbox && drive == L'D') {
            continue;
        }
        std::wstring root_str{drive, L':', L'\\'};
        std::filesystem::path usb_root = std::filesystem::path(root_str) / L"Warthog";
        std::error_code ec;
        if (std::filesystem::is_directory(usb_root, ec)) {
            candidates.push_back(usb_root);
        }
    }

    std::filesystem::path selected = writable_root;
    int found_maps = 0;
    for (const auto &candidate : candidates) {
        if (has_ui_map(candidate)) {
            selected = candidate;
            found_maps = 1;
            break;
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(writable_root / L"save", ec);
    std::filesystem::create_directories(writable_root / L"custom_maps", ec);

    copy_cstr(data_root, data_root_size, wide_to_utf8(selected.wstring()));
    copy_cstr(save_root, save_root_size, wide_to_utf8((writable_root / L"save").wstring()));
    if (out_has_ui_map) {
        *out_has_ui_map = found_maps;
    }
    uwp_xb1_logf("storage: data_root=%s save_root=%s has_ui_map=%d",
                 data_root ? data_root : "", save_root ? save_root : "", found_maps);
    return 1;
}

#if defined(UWP_XB1_STANDALONE_SMOKE)

namespace {

struct D3D11Context {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain1> swap_chain;
    ComPtr<ID3D11RenderTargetView> rtv;
    D3D_FEATURE_LEVEL feature_level = D3D_FEATURE_LEVEL_10_0;
    std::string adapter_name;
};

bool init_d3d11_fl10_1(IUnknown *core_window, int width, int height, D3D11Context &out)
{
    /*
     * Explicitly target D3D_FEATURE_LEVEL_10_1 first to match the 2013 launch Xbox One
     * (Jaguar APU / GCN 1.1) UWP Direct3D 11 cap.
     */
    const D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        flags,
        levels,
        ARRAYSIZE(levels),
        D3D11_SDK_VERSION,
        out.device.GetAddressOf(),
        &out.feature_level,
        out.context.GetAddressOf());

    if (FAILED(hr)) {
        uwp_xb1_logf("d3d11: D3D11CreateDevice(FL 10_1) failed hr=0x%08lx", static_cast<unsigned long>(hr));
        return false;
    }

    ComPtr<IDXGIDevice3> dxgi_device;
    hr = out.device.As(&dxgi_device);
    if (FAILED(hr)) {
        uwp_xb1_logf("d3d11: QueryInterface(IDXGIDevice3) failed hr=0x%08lx", static_cast<unsigned long>(hr));
        return false;
    }

    ComPtr<IDXGIAdapter> adapter;
    if (SUCCEEDED(dxgi_device->GetAdapter(adapter.GetAddressOf())) && adapter) {
        DXGI_ADAPTER_DESC desc{};
        if (SUCCEEDED(adapter->GetDesc(&desc))) {
            out.adapter_name = wide_to_utf8(desc.Description);
        }
    }

    ComPtr<IDXGIFactory2> factory;
    hr = adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(hr)) {
        uwp_xb1_logf("d3d11: GetParent(IDXGIFactory2) failed hr=0x%08lx", static_cast<unsigned long>(hr));
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 scd{};
    scd.Width = static_cast<UINT>(width);
    scd.Height = static_cast<UINT>(height);
    scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scd.Stereo = FALSE;
    scd.SampleDesc.Count = 1;
    scd.SampleDesc.Quality = 0;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.BufferCount = 2;
    scd.Scaling = DXGI_SCALING_ASPECT_RATIO_STRETCH;
    scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    scd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    hr = factory->CreateSwapChainForCoreWindow(
        out.device.Get(), core_window, &scd, nullptr, out.swap_chain.GetAddressOf());
    if (FAILED(hr)) {
        scd.Scaling = DXGI_SCALING_NONE;
        hr = factory->CreateSwapChainForCoreWindow(
            out.device.Get(), core_window, &scd, nullptr, out.swap_chain.GetAddressOf());
    }
    if (FAILED(hr)) {
        uwp_xb1_logf("d3d11: CreateSwapChainForCoreWindow failed hr=0x%08lx", static_cast<unsigned long>(hr));
        return false;
    }

    ComPtr<ID3D11Texture2D> backbuffer;
    hr = out.swap_chain->GetBuffer(0, IID_PPV_ARGS(backbuffer.GetAddressOf()));
    if (FAILED(hr)) {
        uwp_xb1_logf("d3d11: GetBuffer(0) failed hr=0x%08lx", static_cast<unsigned long>(hr));
        return false;
    }

    hr = out.device->CreateRenderTargetView(backbuffer.Get(), nullptr, out.rtv.GetAddressOf());
    if (FAILED(hr)) {
        uwp_xb1_logf("d3d11: CreateRenderTargetView failed hr=0x%08lx", static_cast<unsigned long>(hr));
        return false;
    }

    uwp_xb1_logf("d3d11: initialized adapter=\"%s\" feature_level=0x%x backbuffer=%dx%d",
                 out.adapter_name.c_str(), static_cast<unsigned>(out.feature_level), width, height);
    return true;
}

void run_hardware_bringup_probes(uwp_xb1_runtime_info &info, uwp_xb1_memory_probe &mem_probe)
{
    memset(&info, 0, sizeof(info));
    copy_cstr(info.device_family, sizeof(info.device_family),
              wide_to_utf8(AnalyticsInfo::VersionInfo().DeviceFamily().c_str()));
    info.memory_usage_limit_bytes = MemoryManager::AppMemoryUsageLimit();
    /* On Xbox One, App Mode caps RAM near 1 GB; Game Mode unlocks ~5 GB. */
    info.game_mode_likely = info.memory_usage_limit_bytes >= (2ULL * 1024ULL * 1024ULL * 1024ULL) ? 1 : 0;
    info.backbuffer_width = g_backbuffer_width;
    info.backbuffer_height = g_backbuffer_height;

    uwp_xb1_probe_storage(info.data_root, sizeof(info.data_root),
                          info.save_root, sizeof(info.save_root),
                          &info.has_ui_map);

    uwp_xb1_logf("probe: device_family=%s memory_limit=%.2f GiB game_mode=%s",
                 info.device_family,
                 static_cast<double>(info.memory_usage_limit_bytes) / (1024.0 * 1024.0 * 1024.0),
                 info.game_mode_likely ? "YES" : "NO (switch App type -> Game in Dev Home)");

    /* Probe chupathingyce's 4 GB contiguous Xbox RAM window at 1 TB (0x10000000000). */
    const uintptr_t one_tb = static_cast<uintptr_t>(1ULL << 40);
    const size_t four_gb = static_cast<size_t>(4ULL * 1024ULL * 1024ULL * 1024ULL);
    if (uwp_xb1_reserve_guest_window(one_tb, four_gb, &mem_probe)) {
        uwp_xb1_release_guest_window(mem_probe.reserved_base);
    }
}

#if !defined(UWP_XB1_USE_SDL3)

struct BringupView : winrt::implements<BringupView, IFrameworkViewSource, IFrameworkView> {
    CoreWindow m_window{nullptr};
    D3D11Context m_d3d;
    bool m_closed = false;
    bool m_ready = false;

    IFrameworkView CreateView() { return *this; }
    void Initialize(CoreApplicationView const &) {}
    void Load(hstring const &) {}
    void Uninitialize() {}

    void SetWindow(CoreWindow const &window)
    {
        m_window = window;
        m_window.Closed([this](CoreWindow const &, CoreWindowEventArgs const &) { m_closed = true; });

        uwp_xb1_runtime_info info{};
        uwp_xb1_memory_probe mem_probe{};
        run_hardware_bringup_probes(info, mem_probe);

        m_ready = init_d3d11_fl10_1(static_cast<IUnknown *>(winrt::get_unknown(m_window)),
                                    g_backbuffer_width, g_backbuffer_height, m_d3d);
        if (m_ready) {
            info.feature_level = static_cast<unsigned int>(m_d3d.feature_level);
            copy_cstr(info.adapter_name, sizeof(info.adapter_name), m_d3d.adapter_name);
        }
    }

    void Run()
    {
        m_window.Activate();
        float t = 0.0f;
        while (!m_closed) {
            m_window.Dispatcher().ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
            if (m_ready && m_d3d.context && m_d3d.rtv && m_d3d.swap_chain) {
                /* Subtle Halo-green pulse confirms live 60 Hz D3D11 FL 10_1 present on Xbox One */
                const float green = 0.16f + 0.06f * (t < 1.0f ? t : 2.0f - t);
                const float clear_color[4] = {0.02f, green, 0.05f, 1.0f};
                m_d3d.context->OMSetRenderTargets(1, m_d3d.rtv.GetAddressOf(), nullptr);
                m_d3d.context->ClearRenderTargetView(m_d3d.rtv.Get(), clear_color);
                m_d3d.swap_chain->Present(1, 0);
                t += 0.016f;
                if (t >= 2.0f) {
                    t = 0.0f;
                }
            } else {
                Sleep(16);
            }
        }
    }
};

} // namespace

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    winrt::init_apartment();
    CoreApplication::Run(winrt::make<BringupView>());
    return 0;
}

#else

} // namespace

extern "C" int SDL_main(int, char **)
{
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "1");
    SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "0");

    uwp_xb1_runtime_info info{};
    uwp_xb1_memory_probe mem_probe{};
    run_hardware_bringup_probes(info, mem_probe);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMEPAD)) {
        uwp_xb1_logf("sdl3: SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_Window *window = SDL_CreateWindow("ChupathingyCE XB1 D3D11", g_backbuffer_width, g_backbuffer_height, 0);
    if (!window) {
        uwp_xb1_logf("sdl3: SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    auto *core_window = static_cast<IUnknown *>(uwp_xb1_get_core_window_from_sdl(window));
    D3D11Context d3d{};
    const bool ready = core_window && init_d3d11_fl10_1(core_window, g_backbuffer_width, g_backbuffer_height, d3d);

    bool running = true;
    float t = 0.0f;
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                running = false;
            }
        }
        if (ready) {
            const float green = 0.16f + 0.06f * (t < 1.0f ? t : 2.0f - t);
            const float clear_color[4] = {0.02f, green, 0.05f, 1.0f};
            d3d.context->OMSetRenderTargets(1, d3d.rtv.GetAddressOf(), nullptr);
            d3d.context->ClearRenderTargetView(d3d.rtv.Get(), clear_color);
            d3d.swap_chain->Present(1, 0);
            t += 0.016f;
            if (t >= 2.0f) {
                t = 0.0f;
            }
        } else {
            SDL_Delay(16);
        }
    }

    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

#endif
#endif
