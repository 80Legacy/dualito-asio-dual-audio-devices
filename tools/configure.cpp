// Opens the settings window without a DAW.
#include "driver.h"
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    dad::showPanel(nullptr, nullptr);
    CoUninitialize();
    return 0;
}
