#include "tray.h"

#include "driver.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace dad {
namespace {

constexpr wchar_t kClass[] = L"DualitoTrayIcon";
constexpr int kIconResource = 1;  // see version.rc
constexpr UINT kIconId = 1;
constexpr UINT kAdd = WM_APP + 1, kNotify = WM_APP + 2;
constexpr UINT kTipMilliseconds = 2000;
constexpr UINT_PTR kSettingsItem = 1, kDeviceItem = 10;

UINT taskbarCreated() {
    static const UINT message = RegisterWindowMessageW(L"TaskbarCreated");
    return message;
}

// A single & in a menu underlines the next letter.
std::wstring menuText(const std::wstring& text) {
    std::wstring out;
    for (const wchar_t c : text) out.append(c == L'&' ? 2 : 1, c);
    return out;
}

}  // namespace

void TrayIcon::show(DualDriver* driver) {
    if (window_) return;
    const auto instance = reinterpret_cast<HINSTANCE>(&__ImageBase);
    WNDCLASSEXW cls{};
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = proc;
    cls.hInstance = instance;
    cls.lpszClassName = kClass;
    RegisterClassExW(&cls);  // fails harmlessly when another instance registered it
    driver_ = driver;
    // Hidden but top level: message-only windows are not told when Explorer restarts.
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, L"Dualito", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
    if (!window_) return logLine("tray icon: no window (%lu)", GetLastError());
    ChangeWindowMessageFilterEx(window_, taskbarCreated(), MSGFLT_ALLOW, nullptr);
    PostMessageW(window_, kAdd, 0, 0);
}

void TrayIcon::hide() {
    if (!window_) return;
    remove();
    SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
    // Only its own thread may destroy a window; from another one, ask it to.
    if (GetWindowThreadProcessId(window_, nullptr) == GetCurrentThreadId()) DestroyWindow(window_);
    else PostMessageW(window_, WM_CLOSE, 0, 0);
    window_ = nullptr;
    UnregisterClassW(kClass, reinterpret_cast<HINSTANCE>(&__ImageBase));  // refused while still in use
}

NOTIFYICONDATAW TrayIcon::data(UINT flags) const {
    NOTIFYICONDATAW d{};
    d.cbSize = sizeof(d);
    d.hWnd = window_;
    d.uID = kIconId;
    d.uFlags = flags;
    d.uCallbackMessage = kNotify;
    d.hIcon = icon_;
    wcsncpy_s(d.szTip, tip_.c_str(), _TRUNCATE);
    return d;
}

void TrayIcon::add() {
    if (!icon_) {
        const UINT dpi = GetDpiForSystem();
        icon_ = static_cast<HICON>(LoadImageW(reinterpret_cast<HINSTANCE>(&__ImageBase), MAKEINTRESOURCEW(kIconResource), IMAGE_ICON,
                                              GetSystemMetricsForDpi(SM_CXSMICON, dpi), GetSystemMetricsForDpi(SM_CYSMICON, dpi), LR_DEFAULTCOLOR));
    }
    tip_ = tipText();
    NOTIFYICONDATAW d = data(NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP);
    added_ = Shell_NotifyIconW(NIM_ADD, &d) != FALSE;
    if (added_) {
        d.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &d);
    }
    SetTimer(window_, 1, kTipMilliseconds, nullptr);  // also retries when Explorer was not ready
}

void TrayIcon::remove() {
    if (added_) {
        NOTIFYICONDATAW d = data(0);
        Shell_NotifyIconW(NIM_DELETE, &d);
        added_ = false;
    }
    if (icon_) DestroyIcon(icon_);
    icon_ = nullptr;
}

void TrayIcon::refreshTip() {
    if (!added_) return add();
    const std::wstring text = tipText();
    if (text == tip_) return;
    tip_ = text;
    NOTIFYICONDATAW d = data(NIF_TIP | NIF_SHOWTIP);
    Shell_NotifyIconW(NIM_MODIFY, &d);
}

std::wstring TrayIcon::tipText() const {
    const DriverStatus s = driver_->status();
    std::wstring text = L"Dualito";
    for (int i = 0; i < 2; ++i)
        if (s.present[i]) text += (i == 0 || !s.present[0] ? L"\n" : L" + ") + driver_->config().device[i].name.substr(0, 32);
    if (s.running && s.master >= 0) {
        wchar_t line[64];
        swprintf_s(line, tr(L"\nIn %.1f ms, out %.1f ms", L"\nEntrada %.1f ms, salida %.1f ms"), s.inputMs, s.outputMs);
        text += line;
    }
    return text;
}

void TrayIcon::menu(int x, int y) {
    const DriverStatus s = driver_->status();
    const HMENU m = CreatePopupMenu();
    if (!m) return;
    AppendMenuW(m, MF_STRING, kSettingsItem, tr(L"Dualito settings…", L"Ajustes de Dualito…"));
    SetMenuDefaultItem(m, static_cast<UINT>(kSettingsItem), FALSE);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    for (int i = 0; i < 2; ++i)
        if (s.present[i]) AppendMenuW(m, MF_STRING, kDeviceItem + i, (tr(L"Settings of ", L"Ajustes de ") + menuText(driver_->config().device[i].name) + L"…").c_str());

    DualDriver* const driver = driver_;
    driver->AddRef();                // the DAW may drop it while the menu is open
    DualDriver::holdReloads(true);
    SetForegroundWindow(window_);    // else the menu stays when clicking elsewhere
    const UINT_PTR choice = static_cast<UINT_PTR>(TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, x, y, window_, nullptr));
    PostMessageW(window_, WM_NULL, 0, 0);  // documented workaround: else the next menu may close at once
    DestroyMenu(m);
    if (choice == kSettingsItem) driver->controlPanel();
    else if (choice >= kDeviceItem) driver->devicePanel(static_cast<int>(choice - kDeviceItem));
    DualDriver::holdReloads(false);
    driver->Release();  // may delete this object: nothing after it
}

LRESULT CALLBACK TrayIcon::proc(HWND h, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self = reinterpret_cast<TrayIcon*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    // During creation window_ is not set yet.
    if (!self || !self->window_) return DefWindowProcW(h, message, w, l);
    if (message == taskbarCreated()) {
        // Also sent when the screen scale changes, with the old icon still there.
        self->remove();
        self->add();
        return 0;
    }
    switch (message) {
        case kAdd: self->add(); return 0;
        case WM_TIMER: self->refreshTip(); return 0;
        case WM_CLOSE: return 0;  // belongs to the driver
        case kNotify:
            if (LOWORD(l) == NIN_SELECT || LOWORD(l) == NIN_KEYSELECT) self->driver_->controlPanel();
            else if (LOWORD(l) == WM_CONTEXTMENU) self->menu(static_cast<short>(LOWORD(w)), static_cast<short>(HIWORD(w)));
            return 0;
    }
    return DefWindowProcW(h, message, w, l);
}

}  // namespace dad
