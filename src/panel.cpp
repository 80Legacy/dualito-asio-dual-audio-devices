// Settings window, opened from the DAW's "Control Panel" button or the Start menu.
#define ISOLATION_AWARE_ENABLED 1
#include <windows.h>
#include <commctrl.h>
#include <windowsx.h>

#include "driver.h"

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace dad {
namespace {

enum Id { kDevice = 100, kInputs = 110, kOutputs = 120, kSettings = 130, kSwap = 140, kClock, kMargin, kAlign, kStatus };

struct Panel {
    HWND window = nullptr, owner = nullptr;
    DualDriver* driver = nullptr;
    std::vector<InstalledDriver> drivers;
    Config config;
    HFONT font = nullptr, bold = nullptr;
    int dpi = 96;
    bool saved = false, done = false;

    int px(int v) const { return MulDiv(v, dpi, 96); }
    HWND item(int id) const { return GetDlgItem(window, id); }

    HWND add(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id = -1, bool strong = false) const {
        const HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h), window,
                                       reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), reinterpret_cast<HINSTANCE>(&__ImageBase), nullptr);
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(strong ? bold : font), TRUE);
        return c;
    }

    void build() {
        const DWORD combo = CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, check = BS_AUTOCHECKBOX | WS_TABSTOP, button = BS_PUSHBUTTON | WS_TABSTOP;
        for (int i = 0; i < 2; ++i) {
            const int y = 16 + i * 92;
            add(L"STATIC", i == 0 ? L"Equipo 1" : L"Equipo 2", 0, 20, y, 200, 20, -1, true);
            const HWND list = add(L"COMBOBOX", L"", combo, 20, y + 24, 330, 300, kDevice + i);
            ComboBox_AddString(list, L"(ninguno)");
            for (const auto& d : drivers) ComboBox_AddString(list, d.name.c_str());
            add(L"BUTTON", L"Ajustes del equipo…", button, 360, y + 23, 140, 27, kSettings + i);
            add(L"BUTTON", L"Usar sus entradas (grabar)", check, 20, y + 56, 210, 22, kInputs + i);
            add(L"BUTTON", L"Usar sus salidas (escuchar)", check, 240, y + 56, 230, 22, kOutputs + i);
        }
        add(L"BUTTON", L"Intercambiar entradas y salidas", button, 20, 204, 240, 28, kSwap);

        add(L"STATIC", L"Reloj principal", 0, 20, 252, 130, 20);
        const HWND clock = add(L"COMBOBOX", L"", combo, 160, 248, 340, 200, kClock);
        for (const wchar_t* t : {L"Automático: el equipo que graba", L"Equipo 1", L"Equipo 2"}) ComboBox_AddString(clock, t);
        add(L"STATIC", L"Margen de seguridad", 0, 20, 284, 135, 20);
        const HWND margin = add(L"COMBOBOX", L"", combo, 160, 280, 340, 200, kMargin);
        for (const wchar_t* t : {L"Mínimo: menos latencia, más exigente", L"Equilibrado (recomendado)", L"Alto: para proyectos muy cargados"}) ComboBox_AddString(margin, t);
        add(L"BUTTON", L"Alinear los dos equipos cuando se graben o suenen a la vez", check, 20, 314, 480, 22, kAlign);

        add(L"STATIC", L"Estado", 0, 20, 348, 200, 20, -1, true);
        add(L"STATIC", L"", SS_NOPREFIX, 20, 370, 480, 80, kStatus);
        add(L"BUTTON", L"Guardar", BS_DEFPUSHBUTTON | WS_TABSTOP, 290, 460, 100, 30, IDOK);
        add(L"BUTTON", L"Cancelar", button, 400, 460, 100, 30, IDCANCEL);
        show(config);
        refreshStatus();
        SetTimer(window, 1, 500, nullptr);
    }

    void show(const Config& c) const {
        for (int i = 0; i < 2; ++i) {
            int selected = 0;
            for (size_t k = 0; k < drivers.size(); ++k)
                if (c.device[i].isSet() && IsEqualCLSID(drivers[k].clsid, c.device[i].clsid)) selected = static_cast<int>(k) + 1;
            ComboBox_SetCurSel(item(kDevice + i), selected);
            Button_SetCheck(item(kInputs + i), c.device[i].useInputs);
            Button_SetCheck(item(kOutputs + i), c.device[i].useOutputs);
        }
        ComboBox_SetCurSel(item(kClock), c.clockDevice + 1);
        ComboBox_SetCurSel(item(kMargin), static_cast<int>(c.margin));
        Button_SetCheck(item(kAlign), c.align);
    }

    Config collect() const {
        Config c;
        for (int i = 0; i < 2; ++i) {
            const int k = ComboBox_GetCurSel(item(kDevice + i)) - 1;
            if (k < 0) continue;
            c.device[i] = {drivers[k].name, drivers[k].clsid, Button_GetCheck(item(kInputs + i)) == BST_CHECKED, Button_GetCheck(item(kOutputs + i)) == BST_CHECKED};
        }
        c.clockDevice = ComboBox_GetCurSel(item(kClock)) - 1;
        c.margin = static_cast<Margin>(ComboBox_GetCurSel(item(kMargin)));
        c.align = Button_GetCheck(item(kAlign)) == BST_CHECKED;
        return c;
    }

    void warn(const wchar_t* text) const { MessageBoxW(window, text, L"Dual Audio Devices", MB_OK | MB_ICONWARNING); }

    void save() {
        const Config c = collect();
        if (c.device[0].isSet() && c.device[1].isSet() && IsEqualCLSID(c.device[0].clsid, c.device[1].clsid)) return warn(L"Elige dos equipos distintos.");
        if (!(c.device[0].isSet() && c.device[0].useOutputs) && !(c.device[1].isSet() && c.device[1].useOutputs))
            return warn(L"Marca las salidas de al menos un equipo. Studio Pro no acepta un dispositivo sin salidas.");
        if (!saveConfig(c)) return warn(L"No se pudo guardar la configuración.");
        saved = true;
        close();
    }

    void openSettings(int i) const {
        const int k = ComboBox_GetCurSel(item(kDevice + i)) - 1;
        if (k < 0) return;
        if (driver && driver->openDevicePanel(drivers[k].clsid)) return;
        SubDevice device;
        std::string error;
        if (device.open(drivers[k].clsid, window, error)) device.asio()->controlPanel();
        else warn(L"Ese equipo no responde. Comprueba que esté encendido y conectado.");
    }

    void refreshStatus() const {
        wchar_t text[512] = L"Abre el dispositivo en Studio Pro para ver aquí la latencia y la sincronización.";
        if (driver) {
            const DriverStatus s = driver->status();
            std::wstring missing;
            for (int i = 0; i < 2; ++i)
                if (config.device[i].isSet() && (config.device[i].useInputs || config.device[i].useOutputs) && !s.present[i]) missing += L"No conectado: " + config.device[i].name + L". ";
            if (s.master >= 0 && s.buffer[s.master] > 0) {
                const int other = 1 - s.master;
                wchar_t sync[160] = L"";
                if (s.hasBridge)
                    swprintf_s(sync, L"\n%s. Diferencia entre relojes: %.1f ppm. Cortes: %d", s.locked ? L"Sincronizado" : s.running ? L"Sincronizando" : L"Detenido", s.driftPpm, s.glitches);
                swprintf_s(text, L"Latencia de entrada %.1f ms, de salida %.1f ms\nReloj: %s, %.0f Hz, %d muestras%s", s.inputMs, s.outputMs,
                           config.device[s.master].name.c_str(), s.rate[s.master], s.buffer[s.master], sync);
                if (s.hasBridge && s.rate[other] != s.rate[s.master]) {
                    wchar_t extra[96];
                    swprintf_s(extra, L"\nEl otro equipo trabaja a %.0f Hz; se convierte.", s.rate[other]);
                    wcscat_s(text, extra);
                }
            }
            if (!missing.empty()) wcsncat_s(text, (L"\n" + missing).c_str(), _TRUNCATE);
        }
        wchar_t old[512];
        GetWindowTextW(item(kStatus), old, 512);
        if (wcscmp(old, text) != 0) SetWindowTextW(item(kStatus), text);
    }

    void close() {
        if (owner) EnableWindow(owner, TRUE);  // before destroying, so focus returns to it
        DestroyWindow(window);
    }

    void command(int id) {
        if (id == IDOK) save();
        else if (id == IDCANCEL) close();
        else if (id == kSettings || id == kSettings + 1) openSettings(id - kSettings);
        else if (id == kSwap) {
            Config c = collect();
            std::swap(c.device[0].useInputs, c.device[1].useInputs);
            std::swap(c.device[0].useOutputs, c.device[1].useOutputs);
            show(c);
        }
    }

    static LRESULT CALLBACK proc(HWND h, UINT message, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<Panel*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            self = static_cast<Panel*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            self->window = h;
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (self) switch (message) {
            case WM_COMMAND: if (HIWORD(w) == BN_CLICKED) self->command(LOWORD(w)); return 0;
            case WM_TIMER: self->refreshStatus(); return 0;
            case WM_CLOSE: self->close(); return 0;
            case WM_CTLCOLORSTATIC: SetBkMode(reinterpret_cast<HDC>(w), TRANSPARENT); return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
            case WM_DESTROY: self->done = true; return 0;
        }
        return DefWindowProcW(h, message, w, l);
    }
};

}  // namespace

bool showPanel(HWND owner, DualDriver* driver) {
    static bool open = false;
    if (open) return false;
    open = true;
    Panel p;
    p.driver = driver;
    p.drivers = listInstalledDrivers();
    loadConfig(p.config);
    p.owner = owner && IsWindow(owner) ? GetAncestor(owner, GA_ROOT) : nullptr;
    p.dpi = p.owner ? GetDpiForWindow(p.owner) : GetDpiForSystem();

    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, p.dpi);
    p.font = CreateFontIndirectW(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfWeight = FW_SEMIBOLD;
    p.bold = CreateFontIndirectW(&metrics.lfMessageFont);

    const auto instance = reinterpret_cast<HINSTANCE>(&__ImageBase);
    WNDCLASSEXW cls{};
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = Panel::proc;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    cls.lpszClassName = L"DualAudioDevicesPanel";
    RegisterClassExW(&cls);

    RECT r{0, 0, p.px(520), p.px(506)};
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, p.dpi);
    RECT at{};
    if (p.owner && !IsIconic(p.owner)) GetWindowRect(p.owner, &at);
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &at, 0);
    const int w = r.right - r.left, h = r.bottom - r.top;
    const HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME, cls.lpszClassName, L"Dual Audio Devices", style, at.left + (at.right - at.left - w) / 2,
                                        at.top + (at.bottom - at.top - h) / 2, w, h, p.owner, nullptr, instance, &p);
    if (window) {
        p.build();
        if (p.owner) EnableWindow(p.owner, FALSE);
        ShowWindow(window, SW_SHOW);
        SetForegroundWindow(window);
        MSG m;
        while (!p.done) {
            const BOOL got = GetMessageW(&m, nullptr, 0, 0);
            if (got <= 0) {
                if (got == 0) PostQuitMessage(static_cast<int>(m.wParam));
                break;
            }
            if (!IsDialogMessageW(window, &m)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
        }
        if (!p.done) DestroyWindow(window);
    }
    DeleteObject(p.font);
    DeleteObject(p.bold);
    UnregisterClassW(cls.lpszClassName, instance);
    open = false;
    return p.saved;
}

}  // namespace dad
