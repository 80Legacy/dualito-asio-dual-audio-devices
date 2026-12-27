#include "driver.h"

#include <algorithm>
#include <cfgmgr32.h>
#include <cstring>
#include <mutex>

#include "samples.h"

namespace dad {

static std::atomic<double> g_deviceArrival{0};
static std::atomic<int> g_panelsOpen{0};

// A device that opens but never delivers audio would make the DAW reload us for
// ever. After two stalls in a row it is treated as absent until it is plugged in
// again or the settings change. Static, because each reload is a new instance.
struct StallRecord {
    CLSID clsid{};
    int count = 0;
    double when = 0;
};
static std::mutex g_stallMutex;
static StallRecord g_stalls[2];

static void recordStall(const CLSID& clsid) {
    std::lock_guard lock(g_stallMutex);
    StallRecord* r = IsEqualCLSID(g_stalls[1].clsid, clsid) ? &g_stalls[1] : &g_stalls[0];
    if (!IsEqualCLSID(r->clsid, clsid)) {
        r = g_stalls[0].when <= g_stalls[1].when ? &g_stalls[0] : &g_stalls[1];
        *r = {clsid, 0, 0};
    }
    const double now = nowSeconds();
    r->count = now - r->when < 30 ? r->count + 1 : 1;
    r->when = now;
}

static bool isQuarantined(const CLSID& clsid) {
    std::lock_guard lock(g_stallMutex);
    for (const auto& r : g_stalls)
        if (r.count >= 2 && IsEqualCLSID(r.clsid, clsid) && g_deviceArrival < r.when) return true;
    return false;
}

static void clearStalls() {
    std::lock_guard lock(g_stallMutex);
    for (auto& r : g_stalls) r = {};
}

static DWORD CALLBACK onDeviceArrival(HCMNOTIFICATION, void*, CM_NOTIFY_ACTION action, PCM_NOTIFY_EVENT_DATA, DWORD) {
    if (action == CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL) g_deviceArrival = nowSeconds();
    return ERROR_SUCCESS;
}

DualDriver::DualDriver() { nowSeconds(); }

DualDriver::~DualDriver() {
    tray_.hide();
    stop();
    disposeBuffers();
}

HRESULT DualDriver::QueryInterface(REFIID iid, void** object) {
    if (!object) return E_POINTER;
    if (iid == IID_IUnknown || iid == CLSID_DualAudioDevices) {
        *object = static_cast<IASIO*>(this);
        AddRef();
        return S_OK;
    }
    *object = nullptr;
    return E_NOINTERFACE;
}
ULONG DualDriver::AddRef() { return ++refs_; }
ULONG DualDriver::Release() {
    const ULONG n = --refs_;
    if (n == 0) delete this;
    return n;
}

// ---------------------------------------------------------------- opening

void DualDriver::createDefaultConfig() {
    config_ = Config{};
    int found = 0;
    for (const auto& d : listInstalledDrivers()) {
        SubDevice probe;
        std::string error;
        if (!probe.open(d.clsid, window_, error)) continue;
        config_.device[found].name = d.name;
        config_.device[found].clsid = d.clsid;
        if (++found == 2) break;
    }
    config_.device[0].useInputs = found > 0;
    config_.device[0].useOutputs = found == 1;
    config_.device[1].useOutputs = found == 2;
    if (found > 0) saveConfig(config_);
}

// With both devices off, failing would make some DAWs mark the driver as broken and ask
// about it at the next start. Known devices are replaced by silence until one returns.
int DualDriver::openSilence() {
    Layout known[2];
    bool usable[2] = {};
    for (int i = 0; i < 2; ++i) {
        const DeviceConfig& c = config_.device[i];
        if (!c.isSet() || (!c.useInputs && !c.useOutputs)) continue;
        known[i] = loadLayout(c.clsid);
        usable[i] = known[i].inputs.size() + known[i].outputs.size() > 0;
    }
    const int device = chooseMaster(config_, usable);
    if (device < 0) return -1;
    devices_[device].openSilent(known[device].inputs, known[device].outputs, rate_);
    logLine("no device connected: running on silence until one returns");
    return device;
}

bool DualDriver::openDevices() {
    for (auto& d : devices_) d.close();
    master_ = slave_ = -1;
    hostIn_.clear();
    hostOut_.clear();
    if (!loadConfig(config_)) createDefaultConfig();
    loadLanguage();

    bool available[2] = {};
    std::string problems;
    for (int i = 0; i < 2; ++i) {
        const DeviceConfig& c = config_.device[i];
        if (!c.isSet() || (!c.useInputs && !c.useOutputs)) continue;
        std::string error;
        if (isQuarantined(c.clsid)) error = tr("the device opens but does not deliver audio", "el equipo abre pero no entrega audio");
        else available[i] = devices_[i].open(c.clsid, window_, error);
        if (available[i])
            saveLayout(c.clsid, {devices_[i].inputs, devices_[i].outputs});
        else
            problems += (problems.empty() ? "" : " / ") + error;
        logLine("open %ls: %s", c.name.c_str(), available[i] ? "ok" : error.c_str());
    }
    master_ = chooseMaster(config_, available);
    if (master_ < 0) master_ = openSilence();
    if (master_ < 0) {
        error_ = problems.empty() ? tr("No device selected", "No hay ningun equipo elegido") : problems;
        return false;
    }
    slave_ = available[1 - master_] ? 1 - master_ : -1;
    if (slave_ >= 0) {
        for (const auto* list : {&devices_[slave_].inputs, &devices_[slave_].outputs})
            for (const auto& c : *list)
                if (!isSupportedType(c.type)) available[slave_] = false;
        if (!available[slave_]) {
            logLine("the second device uses an unsupported sample format");
            devices_[slave_].close();
            slave_ = -1;
        }
    }

    rate_ = masterDev().sampleRate();
    if (rate_ <= 0) rate_ = masterDev().selectRate(48000, false);
    if (rate_ <= 0) {
        error_ = tr("The clock device has no valid sample rate", "El reloj principal no tiene una frecuencia de muestreo valida");
        master_ = slave_ = -1;
        return false;
    }
    if (slave_ >= 0) slaveRate_ = devices_[slave_].selectRate(rate_, false);
    if (slave_ >= 0 && slaveRate_ <= 0) {
        devices_[slave_].close();
        slave_ = -1;
    }

    const bool mixedIn = config_.device[0].useInputs && config_.device[1].useInputs;
    const bool mixedOut = config_.device[0].useOutputs && config_.device[1].useOutputs;
    for (int i = 0; i < 2; ++i) {
        const DeviceConfig& c = config_.device[i];
        if (!c.isSet()) continue;
        const Layout layout = devices_[i].isOpen() ? Layout{devices_[i].inputs, devices_[i].outputs} : loadLayout(c.clsid);
        const std::string prefix = std::to_string(i + 1) + ": ";
        for (size_t k = 0; c.useInputs && k < layout.inputs.size(); ++k)
            hostIn_.push_back({i, static_cast<int>(k), (mixedIn ? prefix : "") + layout.inputs[k].name});
        for (size_t k = 0; c.useOutputs && k < layout.outputs.size(); ++k)
            hostOut_.push_back({i, static_cast<int>(k), (mixedOut ? prefix : "") + layout.outputs[k].name});
    }
    // Use one sample format for every channel: some hosts expect that.
    const auto& channels = masterDev().outputs.empty() ? masterDev().inputs : masterDev().outputs;
    bridgeType_ = isSupportedType(channels[0].type) ? channels[0].type : ASIOSTInt32LSB;
    return true;
}

ASIOBool DualDriver::init(void* sysHandle) {
    window_ = static_cast<HWND>(sysHandle);
    stop();
    disposeBuffers();
    if (!openDevices()) {
        tray_.hide();
        return ASIOFalse;
    }
    tray_.show(this);
    return ASIOTrue;
}

void DualDriver::getDriverName(char* name) { strcpy_s(name, kASIODriverNameLength, "Dualito - Dual Audio Devices"); }
void DualDriver::getErrorMessage(char* text) { strncpy_s(text, kASIOErrorMessageLength, error_.c_str(), _TRUNCATE); }

// ---------------------------------------------------------------- format queries

ASIOError DualDriver::getChannels(ASIOInt32* in, ASIOInt32* out) {
    if (!in || !out) return ASE_InvalidParameter;
    *in = static_cast<ASIOInt32>(hostIn_.size());
    *out = static_cast<ASIOInt32>(hostOut_.size());
    return ready() && *in + *out > 0 ? ASE_OK : ASE_NotPresent;
}

ASIOError DualDriver::getBufferSize(ASIOInt32* lo, ASIOInt32* hi, ASIOInt32* preferred, ASIOInt32* step) {
    if (!ready()) return ASE_NotPresent;
    return masterDev().asio()->getBufferSize(lo, hi, preferred, step);
}

ASIOError DualDriver::canSampleRate(ASIOSampleRate rate) {
    // The other device does not need to support it: the bridge converts.
    return ready() ? masterDev().asio()->canSampleRate(rate) : ASE_NotPresent;
}

ASIOError DualDriver::getSampleRate(ASIOSampleRate* rate) {
    if (!rate) return ASE_InvalidParameter;
    if (!ready()) return ASE_NotPresent;
    *rate = rate_;
    return ASE_OK;
}

ASIOError DualDriver::setSampleRate(ASIOSampleRate rate) {
    if (!ready()) return ASE_NotPresent;
    if (rate == 0) return ASE_NoClock;  // external sync is configured on the device itself
    // Ask the hardware: its own panel may have changed the rate behind our back.
    if (std::fabs(rate - rate_) < 0.5 && std::fabs(rate - masterDev().sampleRate()) < 0.5) return ASE_OK;
    if (masterDev().selectRate(rate, true) <= 0) return ASE_NoClock;
    rate_ = rate;
    if (slave_ >= 0) {
        const double other = devices_[slave_].selectRate(rate, false);
        if (other > 0) slaveRate_ = other;
    }
    if (running_) requestReset();
    else if (!active_.empty()) applyTiming();
    return ASE_OK;
}

ASIOError DualDriver::getClockSources(ASIOClockSource* clocks, ASIOInt32* count) {
    if (!clocks || !count || *count < 1) return ASE_InvalidParameter;
    if (!ready()) return ASE_NotPresent;
    clocks[0] = {};
    clocks[0].associatedChannel = -1;
    clocks[0].associatedGroup = -1;
    clocks[0].isCurrentSource = ASIOTrue;
    strncpy_s(clocks[0].name, masterDev().name.c_str(), _TRUNCATE);
    *count = 1;
    return ASE_OK;
}
ASIOError DualDriver::setClockSource(ASIOInt32 reference) { return reference == 0 ? ASE_OK : ASE_InvalidParameter; }

ASIOError DualDriver::getSamplePosition(ASIOSamples* pos, ASIOTimeStamp* stamp) {
    return ready() ? masterDev().asio()->getSamplePosition(pos, stamp) : ASE_NotPresent;
}

ASIOError DualDriver::getChannelInfo(ASIOChannelInfo* info) {
    if (!info) return ASE_InvalidParameter;
    const auto& list = info->isInput ? hostIn_ : hostOut_;
    if (!ready() || info->channel < 0 || info->channel >= static_cast<int>(list.size())) return ASE_InvalidParameter;
    const HostChannel& h = list[info->channel];
    info->channelGroup = h.device;
    info->type = h.device == master_ ? (info->isInput ? masterDev().inputs : masterDev().outputs)[h.channel].type : bridgeType_;
    info->isActive = ASIOFalse;
    for (const auto& a : active_)
        if (a->input == (info->isInput != ASIOFalse) && a->hostIndex == info->channel) info->isActive = ASIOTrue;
    strncpy_s(info->name, h.name.c_str(), _TRUNCATE);
    return ASE_OK;
}

// ---------------------------------------------------------------- timing

DualDriver::Timing DualDriver::computeTiming(int frames, int slaveFrames, bool masterIn, bool slaveIn, bool masterOut, bool slaveOut) const {
    Timing t;
    ASIOInt32 mi = 0, mo = 0, si = 0, so = 0;
    masterDev().asio()->getLatencies(&mi, &mo);
    const double masterInLat = mi / rate_, masterOutLat = mo / rate_;
    double inLat = masterIn || !slaveIn ? masterInLat : 0, outLat = masterOut || !slaveOut ? masterOutLat : 0;
    if (slave_ >= 0) {
        devices_[slave_].asio()->getLatencies(&si, &so);
        static constexpr double kExtra[] = {0.0001, 0.0005, 0.0015};
        static constexpr double kLoad[] = {0.25, 0.5, 1.0};
        const int m = static_cast<int>(config_.margin);
        const double load = std::max(kLoad[m], hostLoad_);
        t.in.producerRate = t.out.consumerRate = slaveRate_;
        t.in.consumerRate = t.out.producerRate = rate_;
        t.in.producerBlock = t.out.consumerBlock = slaveFrames;
        t.in.consumerBlock = t.out.producerBlock = frames;
        // Worst case: the sender's block comes late just when the receiver runs early.
        t.in.marginSeconds = kExtra[m] + slaveJitter_.late + masterJitter_.early;
        // Playback leaves the DAW only after it finished computing the block.
        t.out.marginSeconds = kExtra[m] + masterJitter_.late + slaveJitter_.early + load * frames / rate_;

        const auto delayOf = [](const BridgeConfig& c) {
            Bridge b;
            b.configure(c);
            return b.addedSeconds();
        };
        if (slaveIn) {
            const double slaveInLat = si / slaveRate_ + delayOf(t.in);
            if (masterIn && config_.align) {
                if (slaveInLat > masterInLat) t.masterInDelay = static_cast<int>(std::lround((slaveInLat - masterInLat) * rate_));
                else t.in.alignSeconds = masterInLat - slaveInLat;
            }
            // Without alignment only one value fits the DAW: the untouched device's.
            if (!masterIn || config_.align) inLat = std::max(inLat, slaveInLat);
        }
        if (slaveOut) {
            const double slaveOutLat = so / slaveRate_ + delayOf(t.out);
            if (masterOut && config_.align) {
                if (slaveOutLat > masterOutLat) t.masterOutDelay = static_cast<int>(std::lround((slaveOutLat - masterOutLat) * rate_));
                else t.out.alignSeconds = masterOutLat - slaveOutLat;
            }
            if (!masterOut || config_.align) outLat = std::max(outLat, slaveOutLat);
        }
    }
    // Recordings are placed by the sum of both figures, so one of them can carry it all.
    if (slave_ >= 0 && masterIn != slaveIn && masterOut != slaveOut)
        inLat += loadHiddenLatency(config_.device[masterIn ? master_ : slave_].clsid, config_.device[masterOut ? master_ : slave_].clsid, rate_, frames);
    t.inputSeconds = inLat;
    t.outputSeconds = outLat;
    return t;
}

ASIOError DualDriver::getLatencies(ASIOInt32* in, ASIOInt32* out) {
    if (!in || !out) return ASE_InvalidParameter;
    if (!ready()) return ASE_NotPresent;
    Timing t = timing_;
    if (active_.empty()) {
        ASIOInt32 lo, hi, preferred = 512, step;
        masterDev().asio()->getBufferSize(&lo, &hi, &preferred, &step);
        const auto uses = [this](int d, bool input) { return d >= 0 && (input ? config_.device[d].useInputs : config_.device[d].useOutputs); };
        t = computeTiming(preferred, slaveBlockFor(preferred),
                          uses(master_, true), uses(slave_, true), uses(master_, false), uses(slave_, false));
    }
    *in = static_cast<ASIOInt32>(std::lround(t.inputSeconds * rate_));
    *out = static_cast<ASIOInt32>(std::lround(t.outputSeconds * rate_));
    return ASE_OK;
}

// ---------------------------------------------------------------- buffers

// The second device only copies and resamples, so it can use smaller blocks than
// the DAW and save latency.
int DualDriver::slaveBlockFor(int frames) const {
    if (slave_ < 0) return 0;
    const double inSlaveTime = frames * slaveRate_ / rate_;
    const int divisor = config_.margin == Margin::Low ? 4 : config_.margin == Margin::Balanced ? 2 : 1;
    const int floor = config_.margin == Margin::Low ? 32 : 64;
    return devices_[slave_].fitBufferSize(std::max(static_cast<int>(inSlaveTime / divisor), std::min(floor, static_cast<int>(inSlaveTime))));
}

ASIOError DualDriver::createBuffers(ASIOBufferInfo* infos, ASIOInt32 count, ASIOInt32 frames, ASIOCallbacks* callbacks) {
    if (!ready()) return ASE_NotPresent;
    if (!infos || !callbacks || count <= 0 || frames <= 0) return ASE_InvalidParameter;
    stop();
    disposeBuffers();

    std::vector<int> use[2][2];  // [device][input]
    for (int i = 0; i < count; ++i) {
        const bool input = infos[i].isInput != ASIOFalse;
        const auto& list = input ? hostIn_ : hostOut_;
        if (infos[i].channelNum < 0 || infos[i].channelNum >= static_cast<int>(list.size())) return ASE_InvalidParameter;
        use[list[infos[i].channelNum].device][input].push_back(list[infos[i].channelNum].channel);
    }
    resetWanted_ = false;
    if (const double r = masterDev().sampleRate(); r > 0) rate_ = r;
    if (slave_ >= 0)
        if (const double r = devices_[slave_].sampleRate(); r > 0) slaveRate_ = r;
    // Asked now because the clock device queries it while creating its buffers.
    hostTimeInfo_ = callbacks->bufferSwitchTimeInfo && callbacks->asioMessage && callbacks->asioMessage(kAsioSupportsTimeInfo, 0, nullptr, nullptr) == 1;
    // The clock device must run even if the DAW uses none of its channels.
    std::vector<int> masterIns = use[master_][1], masterOuts = use[master_][0];
    if (masterIns.empty() && masterOuts.empty()) (masterDev().inputs.empty() ? masterOuts : masterIns).push_back(0);
    if (!masterDev().createBuffers(this, master_, frames, masterIns, masterOuts)) {
        logLine("createBuffers failed on the clock device (%d frames)", frames);
        return ASE_InvalidMode;
    }
    frames_ = frames;
    slaveFrames_ = 0;
    if (slave_ >= 0 && use[slave_][0].size() + use[slave_][1].size() > 0) {
        ASIOInt32 lo = 0, hi = 0, preferred = 0, step = 0;
        devices_[slave_].asio()->getBufferSize(&lo, &hi, &preferred, &step);
        for (const int size : {slaveBlockFor(frames), static_cast<int>(preferred)})
            if (slaveFrames_ == 0 && size > 0 && devices_[slave_].createBuffers(this, slave_, size, use[slave_][1], use[slave_][0])) slaveFrames_ = size;
        if (slaveFrames_ == 0) {
            error_ = devices_[slave_].name + tr(" is busy or rejected the buffer size", " esta ocupado o no acepta el bloque elegido");
            logLine("createBuffers failed: %s", error_.c_str());
            masterDev().disposeBuffers();
            frames_ = 0;
            return ASE_HWMalfunction;
        }
    }
    hostLoad_ = loadHostLoad(frames_);
    const bool slaveOn = slaveFrames_ > 0;
    masterJitter_ = loadJitter(config_.device[master_].clsid, frames_);
    slaveJitter_ = slaveOn ? loadJitter(config_.device[slave_].clsid, slaveFrames_) : Jitter{};

    for (int i = 0; i < count; ++i) {
        auto c = std::make_unique<ActiveChannel>();
        c->input = infos[i].isInput != ASIOFalse;
        const HostChannel& h = (c->input ? hostIn_ : hostOut_)[infos[i].channelNum];
        c->hostIndex = infos[i].channelNum;
        c->device = h.device;
        c->channel = h.channel;
        const bool onMaster = h.device == master_;
        c->type = onMaster ? (c->input ? masterDev().inputs : masterDev().outputs)[h.channel].type : bridgeType_;
        for (int half = 0; half < 2; ++half)
            c->hardware[half] = !onMaster ? nullptr : c->input ? masterDev().inputBuffer(h.channel, half) : masterDev().outputBuffer(h.channel, half);
        if (onMaster) (c->input ? masterIn_ : masterOut_).push_back(c.get());
        else if (slaveOn) {
            auto& lanes = c->input ? slaveIn_ : slaveOut_;
            c->lane = static_cast<int>(lanes.size());
            lanes.push_back(c.get());
            for (int half = 0; half < 2; ++half)
                (c->input ? slaveInHw_ : slaveOutHw_)[half].push_back(c->input ? devices_[slave_].inputBuffer(h.channel, half) : devices_[slave_].outputBuffer(h.channel, half));
        }
        active_.push_back(std::move(c));
    }
    applyTiming();
    for (int i = 0; i < count; ++i)
        for (int half = 0; half < 2; ++half) infos[i].buffers[half] = active_[i]->host[half];

    callbacks_ = callbacks;
    hostSignals_ = false;
    slaveOutputReady_ = slaveOn && devices_[slave_].asio()->outputReady() == ASE_OK;
    startWatchdog();
    logLine("buffers: master %s %d@%.0f, second %s %d@%.0f, latency in %.2f ms out %.2f ms", masterDev().name.c_str(), frames_, rate_,
            slaveOn ? devices_[slave_].name.c_str() : "-", slaveFrames_, slaveRate_, timing_.inputSeconds * 1000, timing_.outputSeconds * 1000);
    return ASE_OK;
}

// Sizes every buffer that depends on rates or latencies. Audio must be stopped.
void DualDriver::applyTiming() {
    timing_ = computeTiming(frames_, slaveFrames_, !masterIn_.empty(), !slaveIn_.empty(), !masterOut_.empty(), !slaveOut_.empty());
    timing_.in.channels = static_cast<int>(slaveIn_.size());
    timing_.out.channels = static_cast<int>(slaveOut_.size());
    if (slaveFrames_ > 0) {
        inBridge_.configure(timing_.in);
        outBridge_.configure(timing_.out);
    }
    for (auto& c : active_) {
        const size_t bytes = static_cast<size_t>(frames_) * bytesPerSample(c->type);
        const int delay = c->device != master_ ? 0 : c->input ? timing_.masterInDelay : timing_.masterOutDelay;
        c->delay.assign(static_cast<size_t>(delay) * bytesPerSample(c->type), 0);
        c->delayPos = 0;
        // Keep addresses stable once the DAW has them.
        if (c->own.empty()) c->own.assign(bytes * 2, 0);
        const bool direct = c->device == master_ && delay == 0;
        if (!callbacks_)
            for (int half = 0; half < 2; ++half) c->host[half] = direct ? c->hardware[half] : c->own.data() + half * bytes;
    }
    const auto scratch = [](std::vector<std::vector<float>>& data, std::vector<float*>& ptr, size_t lanes, int frames) {
        data.assign(lanes, std::vector<float>(frames));
        ptr.clear();
        for (auto& d : data) ptr.push_back(d.data());
    };
    scratch(masterScratch_[0], masterScratchPtr_[0], slaveIn_.size(), frames_);
    scratch(masterScratch_[1], masterScratchPtr_[1], slaveOut_.size(), frames_);
    scratch(slaveScratch_[0], slaveScratchPtr_[0], slaveIn_.size(), slaveFrames_);
    scratch(slaveScratch_[1], slaveScratchPtr_[1], slaveOut_.size(), slaveFrames_);
}

ASIOError DualDriver::disposeBuffers() {
    if (active_.empty()) return ASE_InvalidMode;
    stop();
    stopWatchdog();
    for (auto& d : devices_) d.disposeBuffers();
    callbacks_ = nullptr;
    active_.clear();
    for (auto* list : {&masterIn_, &masterOut_, &slaveIn_, &slaveOut_}) list->clear();
    for (int half = 0; half < 2; ++half) {
        slaveInHw_[half].clear();
        slaveOutHw_[half].clear();
    }
    frames_ = slaveFrames_ = 0;
    return ASE_OK;
}

ASIOError DualDriver::start() {
    if (active_.empty()) return ASE_InvalidMode;
    if (running_) return ASE_OK;
    if (slaveFrames_ > 0) {
        inBridge_.configure(timing_.in);
        outBridge_.configure(timing_.out);
    }
    masterClock_.reset(rate_);
    slaveClock_.reset(slaveRate_);
    for (auto& c : active_) std::fill(c->delay.begin(), c->delay.end(), uint8_t{0});
    loadHistogram_.reset();
    push_ = Pushed;
    lastSwitch_[0] = lastSwitch_[1] = nowSeconds();
    running_ = true;
    if (slaveFrames_ > 0 && devices_[slave_].asio()->start() != ASE_OK) logLine("the second device did not start");
    const ASIOError result = masterDev().asio()->start();
    if (result != ASE_OK) {
        logLine("the clock device did not start: %d", result);
        running_ = false;
        if (slaveFrames_ > 0) devices_[slave_].asio()->stop();
    }
    return result;
}

ASIOError DualDriver::stop() {
    if (!running_) return ASE_OK;
    masterDev().asio()->stop();
    if (slaveFrames_ > 0) devices_[slave_].asio()->stop();
    running_ = false;
    learnJitter();
    const DriverStatus s = status();
    logLine("stop: drift %.2f ppm, glitches %d, host signals outputReady %d", s.driftPpm, s.glitches, hostSignals_.load() ? 1 : 0);
    return ASE_OK;
}

// Remembers how regular each device really is, so the next start uses just the margin it needs.
void DualDriver::learnJitter() {
    if (slaveFrames_ == 0) return;
    const auto learn = [this](const DeviceClock& clock, int device, int frames, const Jitter& known) {
        Jitter j;
        if (!clock.jitter(j.early, j.late)) return;
        logLine("device %d timing at %d frames: %.2f ms early, %.2f ms late", device + 1, frames, j.early * 1000, j.late * 1000);
        // Grow at once, shrink slowly.
        j.early = std::max(j.early, known.early * 0.9);
        j.late = std::max(j.late, known.late * 0.9);
        saveJitter(config_.device[device].clsid, frames, j);
    };
    learn(masterClock_, master_, frames_, masterJitter_);
    learn(slaveClock_, slave_, slaveFrames_, slaveJitter_);
    double load = 0;
    if (!loadHistogram_.limit(static_cast<long long>(10 * rate_ / frames_), load)) return;
    logLine("the DAW needs up to %.0f%% of each block", load * 100);
    saveHostLoad(frames_, std::max(load, hostLoad_ * 0.9));
}

// ---------------------------------------------------------------- audio threads

void DualDriver::onBufferSwitch(int device, int index, ASIOTime* time, ASIOBool direct) {
    if (!running_.load(std::memory_order_acquire)) return;
    if (device == master_) masterSwitch(index, time, direct);
    else slaveSwitch(index);
}

void DualDriver::delayCopy(ActiveChannel& c, const void* src, void* dst, size_t bytes) {
    auto* in = static_cast<const uint8_t*>(src);
    auto* out = static_cast<uint8_t*>(dst);
    if (c.delay.empty()) {
        if (in != out) memcpy(out, in, bytes);
        return;
    }
    while (bytes > 0) {
        const size_t n = std::min(bytes, c.delay.size() - c.delayPos);
        if (in == out) {
            std::swap_ranges(out, out + n, c.delay.data() + c.delayPos);
        } else {
            memcpy(out, c.delay.data() + c.delayPos, n);
            memcpy(c.delay.data() + c.delayPos, in, n);
        }
        c.delayPos = (c.delayPos + n) % c.delay.size();
        in += n;
        out += n;
        bytes -= n;
    }
}

void DualDriver::masterSwitch(int index, ASIOTime* time, ASIOBool direct) {
    // A host that finishes blocks on another thread may be late: close the last one first.
    if (push_.load(std::memory_order_acquire) == Pending) pushOutputs(currentIndex_);
    while (push_.load(std::memory_order_acquire) == Pushing) YieldProcessor();

    const double raw = nowSeconds();
    const double now = masterClock_.tick(raw, frames_);
    lastSwitch_[master_].store(raw, std::memory_order_relaxed);

    for (ActiveChannel* c : masterIn_)
        delayCopy(*c, c->hardware[index], c->host[index], static_cast<size_t>(frames_) * bytesPerSample(c->type));
    if (!slaveIn_.empty()) {
        inBridge_.read(masterScratchPtr_[0].data(), frames_, slaveClock_.read(), now, raw);
        for (ActiveChannel* c : slaveIn_) fromFloat(masterScratchPtr_[0][c->lane], c->host[index], c->type, frames_);
    }

    blockStart_.store(raw, std::memory_order_relaxed);
    currentIndex_ = index;
    push_.store(Pending, std::memory_order_release);
    if (hostTimeInfo_ && time) callbacks_->bufferSwitchTimeInfo(time, index, direct);
    else callbacks_->bufferSwitch(index, direct);
    if (!hostSignals_.load(std::memory_order_relaxed)) pushOutputs(index);
}

void DualDriver::pushOutputs(int index) {
    int expected = Pending;
    if (!push_.compare_exchange_strong(expected, Pushing, std::memory_order_acq_rel)) return;
    loadHistogram_.add((nowSeconds() - blockStart_.load(std::memory_order_relaxed)) * rate_ / frames_);
    for (ActiveChannel* c : masterOut_)
        delayCopy(*c, c->host[index], c->hardware[index], static_cast<size_t>(frames_) * bytesPerSample(c->type));
    if (!slaveOut_.empty()) {
        for (ActiveChannel* c : slaveOut_) toFloat(c->host[index], c->type, masterScratchPtr_[1][c->lane], frames_);
        outBridge_.write(masterScratchPtr_[1].data(), frames_);
    }
    masterClock_.advance(frames_);
    push_.store(Pushed, std::memory_order_release);
}

ASIOError DualDriver::outputReady() {
    if (!ready()) return ASE_NotPresent;
    if (running_) {
        // From now on blocks are taken when the host says so, not when its callback returns.
        hostSignals_.store(true, std::memory_order_relaxed);
        pushOutputs(currentIndex_);
        masterDev().asio()->outputReady();
    }
    return ASE_OK;
}

void DualDriver::slaveSwitch(int index) {
    const SubDevice& dev = devices_[slave_];
    const double raw = nowSeconds();
    const double now = slaveClock_.tick(raw, slaveFrames_);
    lastSwitch_[slave_].store(raw, std::memory_order_relaxed);

    for (size_t i = 0; i < slaveIn_.size(); ++i)
        toFloat(slaveInHw_[index][i], dev.inputs[slaveIn_[i]->channel].type, slaveScratchPtr_[0][i], slaveFrames_);
    if (!slaveIn_.empty()) inBridge_.write(slaveScratchPtr_[0].data(), slaveFrames_);
    slaveClock_.advance(slaveFrames_);

    if (slaveOut_.empty()) return;
    outBridge_.read(slaveScratchPtr_[1].data(), slaveFrames_, masterClock_.read(), now, raw);
    for (size_t i = 0; i < slaveOut_.size(); ++i)
        fromFloat(slaveScratchPtr_[1][i], slaveOutHw_[index][i], dev.outputs[slaveOut_[i]->channel].type, slaveFrames_);
    if (slaveOutputReady_) dev.asio()->outputReady();
}

// ---------------------------------------------------------------- messages and recovery

ASIOInt32 DualDriver::askHost(ASIOInt32 selector, ASIOInt32 value) const {
    return callbacks_ && callbacks_->asioMessage ? callbacks_->asioMessage(selector, value, nullptr, nullptr) : 0;
}

void DualDriver::onSampleRateChanged(int device, double rate) {
    if (std::fabs(rate - (device == master_ ? rate_ : slaveRate_)) < 0.5) return;
    logLine("device %d changed its sample rate to %.0f", device + 1, rate);
    if (device == master_ && callbacks_ && callbacks_->sampleRateDidChange) callbacks_->sampleRateDidChange(rate);
    requestReset();
}

ASIOInt32 DualDriver::onMessage(int device, ASIOInt32 selector, ASIOInt32 value, void*, double*) {
    switch (selector) {
        case kAsioSelectorSupported:
            return value == kAsioEngineVersion || value == kAsioResetRequest || value == kAsioResyncRequest ||
                   value == kAsioLatenciesChanged || value == kAsioSupportsTimeInfo;
        case kAsioEngineVersion: return 2;
        case kAsioSupportsTimeInfo: return device == master_ && hostTimeInfo_;
        case kAsioResetRequest:
        case kAsioLatenciesChanged:
            logLine("device %d asked for a reset (%d)", device + 1, selector);
            requestReset();
            return 1;
        case kAsioResyncRequest: return device == master_ ? askHost(selector, value) : 1;
        default: return 0;
    }
}

void DualDriver::startWatchdog() {
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    watchdog_ = std::thread([this] { watchdog(); });
}

void DualDriver::stopWatchdog() {
    if (!watchdog_.joinable()) return;
    SetEvent(stopEvent_);
    watchdog_.join();
    CloseHandle(stopEvent_);
    stopEvent_ = nullptr;
}

void DualDriver::watchdog() {
    static constexpr double kStallSeconds = 1.5, kSettleSeconds = 2.5, kRepeatSeconds = 5;
    const HANDLE stopEvent = stopEvent_;
    const double started = nowSeconds();
    CM_NOTIFY_FILTER filter{};
    filter.cbSize = sizeof(filter);
    filter.FilterType = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE;
    filter.u.DeviceInterface.ClassGuid = {0x6994AD04, 0x93EF, 0x11D0, {0xA3, 0xCC, 0x00, 0xA0, 0xC9, 0x22, 0x31, 0x96}};  // KSCATEGORY_AUDIO
    HCMNOTIFICATION notification = nullptr;
    CM_Register_Notification(&filter, nullptr, onDeviceArrival, &notification);

    bool stalled[2] = {};
    double lastAsked = -kRepeatSeconds;
    double handledArrival = started;
    while (WaitForSingleObject(stopEvent, 250) == WAIT_TIMEOUT) {
        const double now = nowSeconds();
        for (int i = 0; i < 2 && running_; ++i) {
            const bool used = i == master_ || (i == slave_ && slaveFrames_ > 0);
            if (!used || stalled[i] || now - lastSwitch_[i] <= kStallSeconds) continue;
            logLine("device %d stopped delivering audio", i + 1);
            recordStall(config_.device[i].clsid);
            stalled[i] = true;
            resetWanted_ = true;
        }
        bool missing = false;
        for (int i = 0; i < 2; ++i)
            missing |= config_.device[i].isSet() && (config_.device[i].useInputs || config_.device[i].useOutputs) && !devices_[i].isConnected();
        const double arrival = g_deviceArrival;
        if (missing && arrival > handledArrival && now - arrival > kSettleSeconds) {
            handledArrival = arrival;
            resetWanted_ = true;
        }
        if (g_panelsOpen > 0 || now - lastAsked < kRepeatSeconds || !resetWanted_.exchange(false)) continue;
        lastAsked = now;
        logLine("asking the DAW to reload the driver");
        // On its own thread: the DAW may answer by disposing us, which waits for this one.
        if (callbacks_ && callbacks_->asioMessage)
            std::thread([message = callbacks_->asioMessage] { message(kAsioResetRequest, 0, nullptr, nullptr); }).detach();
    }
    if (notification) CM_Unregister_Notification(notification);
}

ASIOError DualDriver::future(ASIOInt32 selector, void*) { return selector == kAsioCanTimeInfo ? ASE_SUCCESS : ASE_InvalidParameter; }

void DualDriver::holdReloads(bool hold) { g_panelsOpen += hold ? 1 : -1; }

ASIOError DualDriver::controlPanel() {
    AddRef();  // the DAW may drop us while the window is open
    holdReloads(true);  // a reload now would pull the device from under its own window
    const bool changed = showPanel(window_, this);
    holdReloads(false);
    if (changed) {
        clearStalls();
        requestReset();
    }
    Release();
    return ASE_OK;
}

void DualDriver::devicePanel(int device) {
    AddRef();
    holdReloads(true);
    openDevicePanel(config_.device[device].clsid);
    holdReloads(false);
    Release();
}

bool DualDriver::openDevicePanel(const CLSID& clsid) {
    for (int i = 0; i < 2; ++i)
        if (devices_[i].isConnected() && IsEqualCLSID(config_.device[i].clsid, clsid)) {
            devices_[i].asio()->controlPanel();
            return true;
        }
    return false;
}

DriverStatus DualDriver::status() const {
    DriverStatus s;
    s.active = ready();
    s.running = running_;
    s.master = master_;
    for (int i = 0; i < 2; ++i) s.present[i] = devices_[i].isConnected();
    s.silent = ready() && masterDev().isSilent();
    if (!ready() || active_.empty()) return s;
    s.rate[master_] = rate_;
    s.buffer[master_] = frames_;
    s.inputMs = timing_.inputSeconds * 1000;
    s.outputMs = timing_.outputSeconds * 1000;
    if (slave_ < 0 || slaveFrames_ == 0) return s;
    s.rate[slave_] = slaveRate_;
    s.buffer[slave_] = slaveFrames_;
    s.hasBridge = true;
    s.locked = true;
    if (!slaveIn_.empty()) {
        const BridgeStats b = inBridge_.stats();
        s.locked &= b.locked;
        s.driftPpm = b.driftPpm;
        s.glitches += b.glitches;
    }
    if (!slaveOut_.empty()) {
        const BridgeStats b = outBridge_.stats();
        s.locked &= b.locked;
        s.driftPpm = slaveIn_.empty() ? -b.driftPpm : s.driftPpm;
        s.glitches += b.glitches;
    }
    return s;
}

}  // namespace dad
