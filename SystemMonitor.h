#pragma once
#include <windows.h>
#include <string>
#include <vector>

struct ProcessInfo {
    DWORD pid;
    std::string name;
    DWORD threads;
    float memoryMB;
};

struct SystemMetrics {
    float cpuUsage = 0.0f;
    float ramUsage = 0.0f;
    float ramUsedGB = 0.0f;
    float ramTotalGB = 0.0f;
};

class SystemMonitor {
public:
    SystemMonitor();
    SystemMetrics GetMetrics();
    std::vector<ProcessInfo> GetProcesses();
    bool KillProcess(DWORD pid);

private:
    ULONGLONG prevIdleTime = 0;
    ULONGLONG prevKernelTime = 0;
    ULONGLONG prevUserTime = 0;
    bool firstCpuCall = true;

    static ULONGLONG FileTimeToUInt64(const FILETIME& ft);
    static std::string WideToUtf8(const std::wstring& wstr);
};