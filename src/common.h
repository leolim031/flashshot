#pragma once
// Precompiled header: every .cpp includes this first.
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellscalingapi.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d2d1_1.h>
#include <d2d1_1helper.h>
#include <d2d1effects.h>
#include <dcomp.h>
#include <dwrite.h>
#include <wincodec.h>
#include <winrt/base.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using winrt::com_ptr;

struct RectI {
    int l = 0, t = 0, r = 0, b = 0;
    int w() const { return r - l; }
    int h() const { return b - t; }
    bool empty() const { return r <= l || b <= t; }
    bool contains(int x, int y) const { return x >= l && x < r && y >= t && y < b; }
    bool operator==(const RectI&) const = default;
};

inline RectI Intersect(const RectI& a, const RectI& b) {
    RectI r{ std::max(a.l, b.l), std::max(a.t, b.t), std::min(a.r, b.r), std::min(a.b, b.b) };
    if (r.empty()) return {};
    return r;
}
inline D2D1_RECT_F ToF(const RectI& r) { return D2D1::RectF((float)r.l, (float)r.t, (float)r.r, (float)r.b); }
inline RectI FromRECT(const RECT& r) { return { r.left, r.top, r.right, r.bottom }; }

double NowMs();
std::wstring Format(const wchar_t* fmt, ...);
void SetLogFile(const std::wstring& path);
void Log(const wchar_t* fmt, ...);
std::string ToUtf8(const std::wstring& s);
