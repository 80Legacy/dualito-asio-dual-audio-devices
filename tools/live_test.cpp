// Runs the driver on real hardware with silent outputs and reports sync health.
// Usage: live_test <dll> <input device> <output device> <frames> <seconds> [low|balanced|safe] [load %] [both]
#include "config.h"
#include "fake_device.h"
#include "host.h"
#include "driver.h"
using namespace dad;
int wmain(int argc, wchar_t** argv) {
    if (argc < 6) return 2;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    wchar_t temp[MAX_PATH]; GetTempPathW(MAX_PATH, temp);
    SetEnvironmentVariableW(L"DUAL_AUDIO_CONFIG_DIR", (std::wstring(temp) + L"dad_live").c_str());
    const bool both = argc > 8;
    Config c;
    for (const auto& d : listInstalledDrivers()) {
        if (d.name.find(argv[2]) != std::wstring::npos) c.device[0] = {d.name, d.clsid, true, both};
        if (d.name.find(argv[3]) != std::wstring::npos) c.device[1] = {d.name, d.clsid, both, true};
    }
    const std::wstring m = argc > 6 ? argv[6] : L"balanced";
    c.margin = m == L"low" ? Margin::Low : m == L"safe" ? Margin::Safe : Margin::Balanced;
    saveConfig(c);
    Host h; std::string e;
    if (!h.open(argv[1], e)) { printf("open failed: %s\n", e.c_str()); return 1; }
    Host::from = -1; Host::load = argc > 7 ? _wtoi(argv[7]) / 100.0 : 0.3;
    if (!h.start(_wtoi(argv[4]))) { printf("start failed\n"); return 1; }
    ASIOInt32 li, lo; h.asio->getLatencies(&li, &lo);
    { const DriverStatus s = static_cast<DualDriver*>(h.asio)->status(); printf("master block %d, second block %d\n", s.buffer[s.master], s.buffer[1 - s.master]); }
    printf("%d in, %d out, %.0f Hz, block %d: latency in %.2f ms, out %.2f ms\n", h.in, h.out, h.rate, h.frames, li / h.rate * 1000, lo / h.rate * 1000);
    const auto* driver = static_cast<DualDriver*>(h.asio);
    const int seconds = _wtoi(argv[5]);
    for (int t = 0; t < seconds; ++t) {
        Sleep(1000);
        const DriverStatus s = driver->status();
        if (t % 10 == 9 || t == seconds - 1) printf("%3d s locked %d drift %+.2f ppm glitches %d callbacks %d resets %d\n", t + 1, s.locked, s.driftPpm, s.glitches, Host::callbacks.load(), Host::resets.load());
        fflush(stdout);
    }
    for (int i = 0; i < h.in; ++i) printf("%s peak %.1f dBFS\n", h.channels[i].name, 20 * std::log10(Host::peak[i] + 1e-9f));
    h.stop(); h.close();
}
