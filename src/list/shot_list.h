#pragma once
#include "common.h"
#include "gfx/gfx.h"
#include "list/list_logic.h"
#include "ui/ui.h"

const UINT WM_LIST_THUMB = WM_APP + 50;   // to the app window; lParam: ShotList::ThumbMsg* (the receiver deletes it)

// Pictures the user chose to keep, oldest first, with a window to copy them all at once or clear them.
// Every item is a PNG in the list folder, so the list survives a restart. "Copy all" offers files, because the
// clipboard holds only one bitmap; the files offered are hard links in a folder of their own, so clearing the
// list afterwards does not break the paste.
class ShotList {
public:
    struct ThumbMsg {
        uint32_t id = 0;
        Image thumb;
        bool failed = false;   // the picture could not be written
    };

    void Init(HINSTANCE inst);     // picks up what earlier sessions left
    void Add(std::shared_ptr<Image> img);
    void Show();
    int CopyAll();                 // number of pictures put on the clipboard
    void Clear();
    void Remove(size_t i);
    size_t Count() const { return items_.size(); }
    void OnThumb(LPARAM l);
    void Retitle();                // after a language change
    void WaitForSaves();           // before exit

    // Test commands.
    void UseFolder(const std::wstring& dir);
    void MouseMove(int x, int y);
    void MouseDown(int x, int y);
    void MouseUp(int x, int y);
    bool Dump(const std::wstring& path);

private:
    struct Item {
        uint32_t id = 0;
        std::wstring path;
        std::shared_future<bool> saved;   // invalid for files found on disk
        std::shared_ptr<Image> thumb;
        com_ptr<ID2D1Bitmap1> bmp;
        bool loading = false;             // a thumbnail is on its way
    };
    static LRESULT CALLBACK WndProcS(HWND, UINT, WPARAM, LPARAM);
    LRESULT WndProc(UINT, WPARAM, LPARAM);
    bool EnsureWindow();
    std::wstring Folder(const wchar_t* sub) const;   // creates it
    void LoadFolder();
    void LoadThumbs();
    void PurgeCopies() const;      // file sets offered to the clipboard more than a day ago
    static void Discard(Item& it);
    void Changed();
    void Layout();
    void ScrollTo(float y);
    void Paint();
    void DrawScene(ID2D1DeviceContext* dc);
    D2D1_RECT_F RemoveBox(int i) const;
    int HitRemove(float x, float y) const;
    void Invalidate() {
        if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    }

    HINSTANCE inst_ = nullptr;
    HWND hwnd_ = nullptr;
    WindowTarget target_;
    uint32_t bmpGen_ = 0;          // device the item bitmaps belong to
    Toolbar bar_;
    ShotGrid grid_;
    std::vector<Item> items_;
    std::wstring root_;            // test override of the storage folder
    uint32_t nextId_ = 1;
    float scale_ = 1.f, scroll_ = 0;
    int hover_ = -1;
    bool hoverRemove_ = false;
    uint32_t pressedId_ = 0;       // item whose remove button is held down
};
