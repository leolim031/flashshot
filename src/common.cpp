#include "common.h"

double NowMs() {
    static const double freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (double)f.QuadPart; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / freq;
}

static std::wstring VFormat(const wchar_t* fmt, va_list ap) {
    va_list ap2;
    va_copy(ap2, ap);
    int n = _vscwprintf(fmt, ap2);
    va_end(ap2);
    if (n <= 0) return {};
    std::wstring s((size_t)n, L'\0');
    vswprintf_s(s.data(), (size_t)n + 1, fmt, ap);
    return s;
}

std::wstring Format(const wchar_t* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::wstring s = VFormat(fmt, ap);
    va_end(ap);
    return s;
}

std::string ToUtf8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string o((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), o.data(), n, nullptr, nullptr);
    return o;
}

static std::wstring g_logPath;

void SetLogFile(const std::wstring& path) { g_logPath = path; }

void Log(const wchar_t* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::wstring s = VFormat(fmt, ap);
    va_end(ap);
    s += L"\n";
    OutputDebugStringW(s.c_str());
    if (g_logPath.empty()) return;
    HANDLE f = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    std::string u = ToUtf8(s);
    DWORD wr;
    WriteFile(f, u.data(), (DWORD)u.size(), &wr, nullptr);
    CloseHandle(f);
}
