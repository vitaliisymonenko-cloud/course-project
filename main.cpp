#include <windows.h>
#include <d3d11.h>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "SystemMonitor.h"

static ID3D11Device* g_pd3dDevice = nullptr;
static ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
static IDXGISwapChain* g_pSwapChain = nullptr;
static ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

void CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer = nullptr;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    if (pBackBuffer) {
        g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
        pBackBuffer->Release();
    }
}

void CleanupRenderTarget() {
    if (g_mainRenderTargetView) {
        g_mainRenderTargetView->Release();
        g_mainRenderTargetView = nullptr;
    }
}

bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };

    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        featureLevelArray, 2, D3D11_SDK_VERSION,
        &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext
    );

    if (res != S_OK) return false;
    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;

    switch (msg) {
    case WM_SIZE:
        if (g_pd3dDevice != nullptr && wParam != SIZE_MINIMIZED) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
            CreateRenderTarget();
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static ImVec4 GetLoadColor(float percent) {
    if (percent < 50.0f) return ImVec4(0.20f, 0.75f, 0.35f, 1.0f);
    if (percent < 80.0f) return ImVec4(0.95f, 0.75f, 0.15f, 1.0f);
    return ImVec4(0.90f, 0.25f, 0.25f, 1.0f);
}

static bool ContainsIgnoreCase(const std::string& text, const char* filter) {
    if (!filter || filter[0] == '\0') return true;
    std::string a = text, b = filter;
    std::transform(a.begin(), a.end(), a.begin(), [](unsigned char c) { return std::tolower(c); });
    std::transform(b.begin(), b.end(), b.begin(), [](unsigned char c) { return std::tolower(c); });
    return a.find(b) != std::string::npos;
}

int WINAPI WinMain(_In_ HINSTANCE hInstance, _In_opt_ HINSTANCE, _In_ LPSTR, _In_ int) {
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInstance, nullptr, nullptr, nullptr, nullptr, L"MonitorRClass", nullptr };
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowW(
        wc.lpszClassName, L"MonitorR — Моніторинг продуктивності",
        WS_OVERLAPPEDWINDOW, 100, 100, 960, 640,
        nullptr, nullptr, wc.hInstance, nullptr
    );

    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 18.0f, nullptr, io.Fonts->GetGlyphRangesCyrillic());

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.FrameRounding = 5.0f;
    style.GrabRounding = 5.0f;
    style.WindowPadding = ImVec2(14.0f, 14.0f);
    style.ItemSpacing = ImVec2(10.0f, 8.0f);

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    SystemMonitor monitor;
    SystemMetrics metrics;
    std::vector<float> cpuHistory(60, 0.0f);
    std::vector<float> ramHistory(60, 0.0f);
    std::vector<ProcessInfo> processes = monitor.GetProcesses();

    ULONGLONG lastUpdate = 0;
    char searchBuf[128] = "";
    DWORD selectedPid = 0;
    std::string statusMsg;

    const float clearColor[4] = { 0.10f, 0.10f, 0.12f, 1.0f };
    bool done = false;

    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;

        // Обновление метрик раз в 1 секунду
        ULONGLONG now = GetTickCount64();
        if (now - lastUpdate >= 1000) {
            metrics = monitor.GetMetrics();
            cpuHistory.erase(cpuHistory.begin());
            cpuHistory.push_back(metrics.cpuUsage);
            ramHistory.erase(ramHistory.begin());
            ramHistory.push_back(metrics.ramUsage);

            processes = monitor.GetProcesses();
            lastUpdate = now;
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("Main", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);

        if (ImGui::BeginTabBar("MainTabs")) {
            if (ImGui::BeginTabItem("Продуктивність")) {
                ImGui::Spacing();
                ImGui::Text("Процесор (CPU): %.1f%%", metrics.cpuUsage);
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, GetLoadColor(metrics.cpuUsage));
                ImGui::ProgressBar(metrics.cpuUsage / 100.0f, ImVec2(-1.0f, 22.0f));
                ImGui::PopStyleColor();
                ImGui::PlotLines("##cpu_plot", cpuHistory.data(), (int)cpuHistory.size(), 0, "Останні 60 сек", 0.0f, 100.0f, ImVec2(-1.0f, 130.0f));

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::Text("Оперативна пам'ять (RAM): %.2f / %.2f ГБ (%.1f%%)", metrics.ramUsedGB, metrics.ramTotalGB, metrics.ramUsage);
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, GetLoadColor(metrics.ramUsage));
                ImGui::ProgressBar(metrics.ramUsage / 100.0f, ImVec2(-1.0f, 22.0f));
                ImGui::PopStyleColor();
                ImGui::PlotLines("##ram_plot", ramHistory.data(), (int)ramHistory.size(), 0, "Останні 60 сек", 0.0f, 100.0f, ImVec2(-1.0f, 130.0f));

                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Процеси")) {
                ImGui::InputTextWithHint("##search", "Пошук процесу за назвою...", searchBuf, sizeof(searchBuf));
                ImGui::SameLine();
                ImGui::Text("Всього: %zu", processes.size());

                float tableHeight = ImGui::GetContentRegionAvail().y - 42.0f;
                if (ImGui::BeginTable("ProcTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable, ImVec2(0.0f, tableHeight))) {
                    ImGui::TableSetupScrollFreeze(0, 1);
                    ImGui::TableSetupColumn("PID", ImGuiTableColumnFlags_WidthFixed, 80.0f);
                    ImGui::TableSetupColumn("Назва процесу", ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableSetupColumn("Пам'ять (МБ)", ImGuiTableColumnFlags_WidthFixed, 120.0f);
                    ImGui::TableSetupColumn("Потоки", ImGuiTableColumnFlags_WidthFixed, 80.0f);
                    ImGui::TableHeadersRow();

                    for (const auto& p : processes) {
                        if (!ContainsIgnoreCase(p.name, searchBuf)) continue;

                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(0);

                        bool isSelected = (selectedPid == p.pid);
                        char pidLabel[32];
                        snprintf(pidLabel, sizeof(pidLabel), "%lu", p.pid);
                        if (ImGui::Selectable(pidLabel, isSelected, ImGuiSelectableFlags_SpanAllColumns)) {
                            selectedPid = p.pid;
                            statusMsg.clear();
                        }

                        ImGui::TableSetColumnIndex(1);
                        ImGui::TextUnformatted(p.name.c_str());

                        ImGui::TableSetColumnIndex(2);
                        ImGui::Text("%.1f", p.memoryMB);

                        ImGui::TableSetColumnIndex(3);
                        ImGui::Text("%lu", p.threads);
                    }
                    ImGui::EndTable();
                }

                ImGui::Spacing();
                ImGui::BeginDisabled(selectedPid == 0);
                if (ImGui::Button("Завершити процес")) {
                    if (monitor.KillProcess(selectedPid)) {
                        statusMsg = "Процес завершено (PID " + std::to_string(selectedPid) + ")";
                        selectedPid = 0;
                        processes = monitor.GetProcesses();
                    }
                    else {
                        statusMsg = "Немає прав для завершення процесу (потрібен запуск від адміністратора).";
                    }
                }
                ImGui::EndDisabled();

                if (!statusMsg.empty()) {
                    ImGui::SameLine();
                    ImGui::TextUnformatted(statusMsg.c_str());
                }

                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        ImGui::End();

        ImGui::Render();
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clearColor);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        g_pSwapChain->Present(1, 0);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);

    return 0;
}