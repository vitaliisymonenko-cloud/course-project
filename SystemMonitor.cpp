#include "SystemMonitor.h"
#include <tlhelp32.h>
#include <psapi.h>
#include <algorithm>

SystemMonitor::SystemMonitor() {
    GetMetrics();
}

ULONGLONG SystemMonitor::FileTimeToUInt64(const FILETIME& ft) {
    ULARGE_INTEGER uli;
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    return uli.QuadPart;
}

std::string SystemMonitor::WideToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string result(size - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, &result[0], size, nullptr, nullptr);
    return result;
}

SystemMetrics SystemMonitor::GetMetrics() {
    SystemMetrics m;

    // 1. Загрузка CPU через GetSystemTimes
    FILETIME idleTime, kernelTime, userTime;
    if (GetSystemTimes(&idleTime, &kernelTime, &userTime)) {
        ULONGLONG idle = FileTimeToUInt64(idleTime);
        ULONGLONG kernel = FileTimeToUInt64(kernelTime);
        ULONGLONG user = FileTimeToUInt64(userTime);

        if (!firstCpuCall) {
            ULONGLONG idleDiff = idle - prevIdleTime;
            ULONGLONG kernelDiff = kernel - prevKernelTime;
            ULONGLONG userDiff = user - prevUserTime;
            ULONGLONG total = kernelDiff + userDiff;

            if (total > 0) {
                m.cpuUsage = static_cast<float>((total - idleDiff) * 100.0 / total);
                m.cpuUsage = std::clamp(m.cpuUsage, 0.0f, 100.0f);
            }
        }
        prevIdleTime = idle;
        prevKernelTime = kernel;
        prevUserTime = user;
        firstCpuCall = false;
    }

    // 2. Состояние RAM через GlobalMemoryStatusEx
    MEMORYSTATUSEX memInfo = {};
    memInfo.dwLength = sizeof(memInfo);
    if (GlobalMemoryStatusEx(&memInfo)) {
        const float gb = 1024.0f * 1024.0f * 1024.0f;
        m.ramTotalGB = memInfo.ullTotalPhys / gb;
        m.ramUsedGB = (memInfo.ullTotalPhys - memInfo.ullAvailPhys) / gb;
        m.ramUsage = static_cast<float>(memInfo.dwMemoryLoad);
    }

    return m;
}

std::vector<ProcessInfo> SystemMonitor::GetProcesses() {
    std::vector<ProcessInfo> list;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return list;
    }

    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);

    if (Process32FirstW(snapshot, &pe)) {
        do {
            ProcessInfo info;
            info.pid = pe.th32ProcessID;
            info.name = WideToUtf8(pe.szExeFile);
            info.threads = pe.cntThreads;
            info.memoryMB = 0.0f;

            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
            if (hProc) {
                PROCESS_MEMORY_COUNTERS pmc = {};
                if (GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc))) {
                    info.memoryMB = pmc.WorkingSetSize / (1024.0f * 1024.0f);
                }
                CloseHandle(hProc);
            }

            list.push_back(std::move(info));
        } while (Process32NextW(snapshot, &pe));
    }

    CloseHandle(snapshot);

    // Сортировка по убыванию памяти (самые тяжёлые процессы сверху)
    std::sort(list.begin(), list.end(), [](const ProcessInfo& a, const ProcessInfo& b) {
        return a.memoryMB > b.memoryMB;
        });

    return list;
}

bool SystemMonitor::KillProcess(DWORD pid) {
    HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!hProc) {
        return false;
    }
    BOOL ok = TerminateProcess(hProc, 1);
    CloseHandle(hProc);
    return ok != FALSE;
}