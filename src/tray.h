// Icon next to the Windows clock while a DAW has the driver open.
//
// Everything runs on the thread that opened the driver, the only one allowed to
// touch the devices' settings windows. The icon is added by a posted message, so
// it never appears in a program that would not answer to clicks.
#pragma once
#include <windows.h>
#include <shellapi.h>

#include <string>

namespace dad {

class DualDriver;

class TrayIcon {
public:
    TrayIcon() = default;
    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;
    ~TrayIcon() { hide(); }

    void show(DualDriver* driver);
    void hide();

private:
    static LRESULT CALLBACK proc(HWND h, UINT message, WPARAM w, LPARAM l);
    NOTIFYICONDATAW data(UINT flags) const;
    void add();
    void remove();
    void refreshTip();
    std::wstring tipText() const;
    void menu(int x, int y);

    DualDriver* driver_ = nullptr;
    HWND window_ = nullptr;
    HICON icon_ = nullptr;
    std::wstring tip_;
    bool added_ = false;
};

}  // namespace dad
