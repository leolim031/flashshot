#pragma once
#include "common.h"

// Interface language. Every user-visible string is an entry of FS_STRINGS: id, Chinese, English.
// No window dependencies: unit tested.

enum class Lang { Zh = 0, En = 1 };

#define FS_STRINGS(X)                                                                                                                     \
    /* app, tray */                                                                                                                       \
    X(InitFailed, L"无法初始化 Direct2D / Direct3D。", L"Could not initialize Direct2D / Direct3D.")                                     \
    X(PrtScPrompt,                                                                                                                        \
      L"Windows 目前把 PrtSc 键分配给了系统自带的截图工具。\n\n"                                                                          \
      L"要关闭这个系统设置，让 Flashshot 使用 PrtSc 吗？\n"                                                                               \
      L"（等同于：设置 → 辅助功能 → 键盘 → 关闭“使用 Print Screen 键打开屏幕截图”）\n\n"                                                 \
      L"选“否”则保持系统设置不变，之后可以在托盘菜单的设置里换一个快捷键。",                                                             \
      L"Windows currently gives the PrtSc key to its own Snipping Tool.\n\n"                                                              \
      L"Turn that system setting off so Flashshot can use PrtSc?\n"                                                                       \
      L"(Same as Settings → Accessibility → Keyboard → turn off \"Use the Print screen key to open screen capture\")\n\n"                \
      L"Choose No to leave the system setting as it is. You can pick another hotkey later in Settings from the tray menu.")             \
    X(PrtScDone, L"已关闭。如果按 PrtSc 仍然打开系统截图工具，请注销并重新登录一次。",                                                   \
      L"Done. If PrtSc still opens the Snipping Tool, sign out and back in once.")                                                       \
    X(MenuCapture, L"截图", L"Capture")                                                                                                   \
    X(MenuDelaySec, L"%d 秒", L"%d seconds")                                                                                              \
    X(MenuDelay, L"延时截图", L"Delayed capture")                                                                                         \
    X(MenuEditor, L"打开编辑器（粘贴图片标注）", L"Open editor (annotate a pasted image)")                                                \
    X(MenuSettings, L"设置…", L"Settings…")                                                                                               \
    X(MenuAutostart, L"开机自启", L"Start with Windows")                                                                                  \
    X(MenuExit, L"退出", L"Exit")                                                                                                         \
    /* annotation tools */                                                                                                                \
    X(ToolPen, L"画笔", L"Pen")                                                                                                           \
    X(ToolHighlighter, L"荧光笔", L"Highlighter")                                                                                         \
    X(ToolRect, L"矩形", L"Rectangle")                                                                                                    \
    X(ToolEllipse, L"椭圆", L"Ellipse")                                                                                                   \
    X(ToolArrow, L"箭头", L"Arrow")                                                                                                       \
    X(ToolLine, L"直线", L"Line")                                                                                                         \
    X(ToolText, L"文字", L"Text")                                                                                                         \
    X(ToolMosaic, L"马赛克 / 模糊", L"Mosaic / blur")                                                                                     \
    X(ToolNumber, L"序号", L"Number")                                                                                                     \
    X(ToolCross, L"打叉（点击放置，滚轮缩放）", L"Cross (click to place, scroll to resize)")                                              \
    X(ToolCheck, L"打勾（点击放置，滚轮缩放）", L"Check mark (click to place, scroll to resize)")                                         \
    X(ToolEraser, L"橡皮", L"Eraser")                                                                                                     \
    X(ToolCrop, L"裁剪", L"Crop")                                                                                                         \
    X(ToolRuler, L"尺子（拖动移动，滚轮旋转，画笔贴边画直线）", L"Ruler (drag to move, scroll to rotate, draw along it for straight lines)") \
    X(ToolProtractor, L"量角器（拖动移动，滚轮缩放，画笔贴边画弧线）", L"Protractor (drag to move, scroll to resize, draw along it for arcs)") \
    X(Undo, L"撤销 (Ctrl+Z)", L"Undo (Ctrl+Z)")                                                                                           \
    X(Redo, L"重做 (Ctrl+Y)", L"Redo (Ctrl+Y)")                                                                                           \
    X(MosaicBrush, L"涂抹", L"Brush")                                                                                                     \
    X(MosaicBlur, L"模糊", L"Blur")                                                                                                       \
    X(FontSmaller, L"缩小字号", L"Smaller text")                                                                                          \
    X(FontSize, L"字号（输入时滚轮调节）", L"Font size (scroll while typing)")                                                            \
    X(FontLarger, L"放大字号", L"Larger text")                                                                                            \
    X(OutlineNone, L"无描边", L"No outline")                                                                                              \
    X(OutlineThin, L"细描边", L"Thin outline")                                                                                            \
    X(OutlineMedium, L"中描边", L"Medium outline")                                                                                        \
    X(OutlineThick, L"粗描边", L"Thick outline")                                                                                          \
    X(OutlineColor, L"描边颜色", L"Outline color")                                                                                        \
    X(AlignLeft, L"左对齐", L"Align left")                                                                                                \
    X(AlignCenter, L"水平居中", L"Center")                                                                                                \
    X(AlignRight, L"右对齐", L"Align right")                                                                                              \
    X(AlignTop, L"顶端对齐（文字框）", L"Align top (text box)")                                                                           \
    X(AlignMiddle, L"垂直居中（文字框）", L"Align middle (text box)")                                                                     \
    X(AlignBottom, L"底端对齐（文字框）", L"Align bottom (text box)")                                                                     \
    X(SizeThin, L"细", L"Thin")                                                                                                           \
    X(SizeMedium, L"中", L"Medium")                                                                                                       \
    X(SizeThick, L"粗", L"Thick")                                                                                                         \
    /* capture overlay */                                                                                                                 \
    X(ModeRect, L"矩形", L"Rectangle")                                                                                                    \
    X(ModeWindow, L"窗口", L"Window")                                                                                                     \
    X(ModeFull, L"全屏", L"Full screen")                                                                                                  \
    X(ModeFree, L"任意形状", L"Freeform")                                                                                                 \
    X(Delay, L"延时截图", L"Delayed capture")                                                                                             \
    X(Picker, L"放大镜取色", L"Magnifier and color picker")                                                                               \
    X(CancelEsc, L"取消 (Esc)", L"Cancel (Esc)")                                                                                          \
    X(CopyEnter, L"复制 (Enter)", L"Copy (Enter)")                                                                                        \
    X(PickerHint, L"C 复制颜色 · Shift 切换格式", L"C copy color · Shift switch format")                                                  \
    X(DelayIn, L"%d 秒后截图", L"Capture in %d seconds")                                                                                  \
    /* overlay and editor */                                                                                                              \
    X(Ocr, L"提取文字", L"Extract text")                                                                                                  \
    X(SaveCtrlS, L"保存 (Ctrl+S)", L"Save (Ctrl+S)")                                                                                      \
    X(OpenCtrlO, L"打开图片 (Ctrl+O)", L"Open image (Ctrl+O)")                                                                            \
    X(CopyCtrlC, L"复制 (Ctrl+C)", L"Copy (Ctrl+C)")                                                                                      \
    X(CantOpen, L"无法打开这个文件", L"Can't open this file")                                                                             \
    X(Copied, L"已复制", L"Copied")                                                                                                       \
    X(CopyFailed, L"复制失败", L"Copy failed")                                                                                            \
    X(Saved, L"已保存", L"Saved")                                                                                                         \
    X(CopiedLine, L"已复制这一行文字", L"Copied this line")                                                                               \
    X(CopiedAllText, L"已复制全部文字", L"Copied all text")                                                                               \
    X(NoClipboardImage, L"剪贴板里没有图片", L"No image on the clipboard")                                                                \
    X(EditorHint, L"Ctrl+V 粘贴图片，或把图片文件拖进来", L"Press Ctrl+V to paste an image, or drop an image file here")                  \
    /* capture list */                                                                                                                    \
    X(List, L"截图列表", L"Capture list")                                                                                                     \
    X(ListAdd, L"存入列表", L"Add to list")                                                                                                   \
    X(ListAdded, L"已存入列表 · 共 %d 张", L"Added to list · %d in total")                                                                       \
    X(ListAddFailed, L"存入列表失败", L"Couldn't add to the list")                                                                              \
    X(ListCopyAll, L"复制全部", L"Copy all")                                                                                                  \
    X(ListCopied, L"已复制 %d 张", L"Copied to clipboard: %d")                                                                                \
    X(ListClear, L"清空", L"Clear all")                                                                                                     \
    X(ListEmpty, L"截图后点工具条上的“存入列表”，图片会收集在这里", L"Capture something and click Add to list to collect it here")                              \
    /* text recognition */                                                                                                                \
    X(OcrTooBig, L"图片太大，无法识别", L"Image too large to recognize")                                                                  \
    X(OcrNoLanguage, L"系统没有安装 OCR 语言包", L"No OCR language pack is installed")                                                    \
    X(OcrRunning, L"正在识别…", L"Recognizing…")                                                                                          \
    X(OcrFailed, L"识别失败", L"Recognition failed")                                                                                      \
    X(OcrFailedWith, L"识别失败：%s", L"Recognition failed: %s")                                                                          \
    X(OcrNoTextNoZh, L"没有识别到文字（未安装中文 OCR 语言包）", L"No text found (Chinese OCR language pack not installed)")               \
    X(OcrNoText, L"没有识别到文字", L"No text found")                                                                                     \
    X(OcrCopyAll, L"复制全部文字", L"Copy all text")                                                                                      \
    X(OcrCopyAllTip, L"点击某一行只复制那一行 (Ctrl+C 复制全部)", L"Click a line to copy only that line (Ctrl+C copies all)")             \
    /* file dialogs */                                                                                                                    \
    X(FilterImages, L"图片", L"Images")                                                                                                   \
    X(FilterAll, L"所有文件", L"All files")                                                                                               \
    /* settings */                                                                                                                        \
    X(SettingsTitle, L"Flashshot 设置", L"Flashshot Settings")                                                                            \
    X(SetLanguage, L"界面语言", L"Language")                                                                                              \
    X(SetHkCapture, L"截图快捷键", L"Capture hotkey")                                                                                     \
    X(SetHkEditor, L"编辑器快捷键", L"Editor hotkey")                                                                                     \
    X(SetAutoSave, L"截图后自动保存到文件夹", L"Save every capture to this folder")                                                       \
    X(SetBrowse, L"浏览…", L"Browse…")                                                                                                    \
    X(SetFormat, L"保存格式", L"File format")                                                                                             \
    X(SetAutostart, L"开机时自动启动", L"Start with Windows")                                                                             \
    X(SetOk, L"确定", L"OK")                                                                                                              \
    X(SetCancel, L"取消", L"Cancel")                                                                                                      \
    X(SetPressKey, L"请按下快捷键…", L"Press a key…")                                                                                     \
    X(SetHotkeyFailed, L"快捷键 %s 无法注册（已被占用，或两个快捷键相同）。请换一个。",                                                  \
      L"The hotkey %s can't be registered (it is in use, or both hotkeys are the same). Please choose another one.")                    \
    X(HotkeyNone, L"（无）", L"(none)")

namespace i18n {
enum class S : int {
#define FS_ID(id, zh, en) id,
    FS_STRINGS(FS_ID)
#undef FS_ID
        Count
};

void SetLang(Lang l);
Lang Current();
const wchar_t* T(S s);
const wchar_t* Get(S s, Lang l);
const wchar_t* LangName(Lang l);   // always in that language itself: 简体中文 / English
Lang SystemDefault();              // Chinese when the Windows display language is Chinese, otherwise English
Lang FromConfig(int v);            // config value -> language; anything unknown -> English
}   // namespace i18n

using i18n::S;
using i18n::T;
