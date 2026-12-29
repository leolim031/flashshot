#pragma once
#include "common.h"
#include "gfx/gfx.h"

// WIC encode/decode. Safe on any thread that has COM initialised.
bool EncodeImage(const Image& img, IStream* stream, bool jpeg);
bool SaveImageFile(const Image& img, const std::wstring& path);   // format by extension (.jpg/.jpeg, otherwise PNG)
bool DecodeImageStream(IStream* stream, Image& out);
bool LoadImageFile(const std::wstring& path, Image& out);
bool ScaleToFit(const Image& src, int maxW, int maxH, Image& out);   // keeps the proportions, never enlarges

std::wstring ScreenshotDir(const std::wstring& configured);   // creates the folder
std::wstring TimestampName(const wchar_t* ext);
bool ShowSaveDialog(HWND owner, std::wstring& path, bool jpeg = false);   // jpeg: preselected type
void SaveImageAsync(std::shared_ptr<Image> img, const std::wstring& path);

// Image currently on the clipboard: PNG, DIB, or an image file copied in Explorer.
bool ReadClipboardImage(HWND owner, Image& out);
bool ShowOpenDialog(HWND owner, std::wstring& path);
bool SetClipboardText(HWND owner, const std::wstring& text);
bool SetClipboardFiles(HWND owner, const std::vector<std::wstring>& paths);   // as if copied in Explorer

// Owns the image offered on the clipboard: CF_DIB immediately, PNG rendered on demand.
class ClipboardOut {
public:
    bool Set(HWND owner, std::shared_ptr<Image> img);
    void OnRenderFormat(UINT fmt);
    void OnRenderAll(HWND owner);
    void OnDestroy();

private:
    std::shared_ptr<Image> img_;
    std::shared_future<std::vector<uint8_t>> png_;
    UINT fmtPng_ = 0;
};
