// SPDX-License-Identifier: AGPL-3.0-or-later
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "host_audio.hpp"
#include "hosted_editor.hpp"
#include "demo_kit.hpp"
#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/common/pluginview.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"

#include <atomic>
#include <cmath>
#include <cstring>
#include <locale>
#include <mutex>
#include <sstream>

extern void* moduleHandle;

namespace {
using namespace Steinberg;
using namespace Steinberg::Vst;
constexpr ParamID Master = 100, FollowHost = 101;
constexpr int32 stateMagic = 0x4b4c5633;
constexpr int32 stateVersion = 1;
constexpr int32 maxStateSize = 192 * 1024 * 1024;
const FUID kickLabId(0x6C33D0E0, 0xBBDA44F8, 0x8B9B2F21, 0x1446C3A6);

std::filesystem::path userDirectory() {
    wchar_t local[32768]{};
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local, DWORD(std::size(local)));
    if (size && size < std::size(local))
        return std::filesystem::path(local) / L"KICKLab";
    const auto fallback = GetTempPathW(DWORD(std::size(local)), local);
    return fallback && fallback < std::size(local) ? std::filesystem::path(local) / L"KICKLab"
                                                   : std::filesystem::path{};
}
std::filesystem::path demoDirectory() {
    wchar_t path[32768]{};
    const DWORD size = GetModuleFileNameW(static_cast<HMODULE>(moduleHandle), path, DWORD(std::size(path)));
    if (!size || size == std::size(path))
        return {};
    return std::filesystem::path(path).parent_path().parent_path() / L"Resources" / L"demo-kit";
}
void silence(ProcessData& data) {
    if (!data.outputs)
        return;
    for (int bus = 0; bus < data.numOutputs; ++bus) {
        auto& output = data.outputs[bus];
        output.silenceFlags = output.numChannels == 2 ? 3 : output.numChannels == 1 ? 1 : 0;
        if (!output.channelBuffers32)
            continue;
        for (int channel = 0; channel < output.numChannels; ++channel)
            if (output.channelBuffers32[channel])
                std::fill_n(output.channelBuffers32[channel], data.numSamples, 0.f);
    }
}

class KickVst final : public SingleComponentEffect, public lab::HostedEditor {
public:
    static FUnknown* create(void*) {
        try {
            return static_cast<IAudioProcessor*>(new KickVst);
        } catch (...) {
            return nullptr;
        }
    }
    tresult PLUGIN_API initialize(FUnknown* context) override {
        if (SingleComponentEffect::initialize(context) != kResultOk)
            return kResultFalse;
        addAudioOutput(STR16("KICK Stereo"), SpeakerArr::kStereo);
        addEventInput(STR16("KICK MIDI"), 16);
        addEventOutput(STR16("KICK MIDI Out"), 16);
        parameters.addParameter(STR16("Master"), STR16("%"), 0, .65, ParameterInfo::kCanAutomate, Master);
        parameters.addParameter(STR16("Follow Host"), nullptr, 1, 1., 0, FollowHost);
        processContextRequirements.needTempo().needProjectTimeMusic().needTransportState();
        const auto demos = demoDirectory();
        if (!demos.empty())
            lab::loadDemoKit(engine, demos);
        return kResultOk;
    }
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement*, int32 ni, SpeakerArrangement* out,
                                          int32 no) override {
        if (ni != 0 || no != 1 || !out || out[0] != SpeakerArr::kStereo)
            return kResultFalse;
        return kResultOk;
    }
    tresult PLUGIN_API setupProcessing(ProcessSetup& setup) override {
        if (setup.symbolicSampleSize != kSample32 || !std::isfinite(setup.sampleRate) ||
            setup.sampleRate < 8000. || setup.sampleRate > 384000.)
            return kResultFalse;
        std::lock_guard<std::recursive_mutex> lock(access);
        bridge.prepare(setup.sampleRate);
        sampleRate = setup.sampleRate;
        return SingleComponentEffect::setupProcessing(setup);
    }
    tresult PLUGIN_API setActive(TBool on) override {
        if (!on)
            resetPending = true;
        return SingleComponentEffect::setActive(on);
    }
    tresult PLUGIN_API setProcessing(TBool processing) override {
        if (!processing)
            resetPending = true;
        return kResultOk;
    }
    uint32 PLUGIN_API getLatencySamples() override { return uint32(bridge.latency()); }
    uint32 PLUGIN_API getTailSamples() override { return uint32(sampleRate * 60.); }

    tresult PLUGIN_API process(ProcessData& data) override {
        if (data.symbolicSampleSize != kSample32 || data.numSamples < 0)
            return kResultFalse;
        std::unique_lock<std::recursive_mutex> lock(access, std::try_to_lock);
        if (!lock.owns_lock()) {
            silence(data);
            resetPending = true;
            return kResultOk;
        }
        if (resetPending.exchange(false)) {
            bridge.reset();
            clearMidiOutput(data.outputEvents);
        }
        applyParameters(data);
        lab::HostClock clock;
        if (const auto* context = data.processContext) {
            clock.playing = (context->state & ProcessContext::kPlaying) != 0;
            clock.hasQuarterNotes = (context->state & ProcessContext::kProjectTimeMusicValid) != 0;
            clock.tempo = (context->state & ProcessContext::kTempoValid) ? context->tempo : 120.;
            clock.quarterNotes = context->projectTimeMusic;
            clock.projectSamples = context->projectTimeSamples;
        }
        if (!data.numSamples)
            return kResultOk;
        bridge.clock(clock, data.numSamples, followsHost());
        if (auto* input = data.inputEvents)
            for (int32 index = 0; index < input->getEventCount(); ++index) {
                Event e{};
                if (input->getEvent(index, e) != kResultOk || e.busIndex != 0 || e.sampleOffset < 0 ||
                    e.sampleOffset >= data.numSamples)
                    continue;
                if (e.type == Event::kNoteOnEvent && std::isfinite(e.noteOn.velocity))
                    bridge.note(e.noteOn.channel, e.noteOn.pitch,
                                int(std::lround(std::clamp(e.noteOn.velocity, 0.f, 1.f) * 127.f)),
                                e.sampleOffset);
                else if (e.type == Event::kNoteOffEvent)
                    bridge.note(e.noteOff.channel, e.noteOff.pitch, 0, e.sampleOffset);
            }
        float* left = nullptr;
        float* right = nullptr;
        if (data.numOutputs > 0 && data.outputs && data.outputs[0].numChannels == 2 &&
            data.outputs[0].channelBuffers32) {
            left = data.outputs[0].channelBuffers32[0];
            right = data.outputs[0].channelBuffers32[1];
            data.outputs[0].silenceFlags = 0;
        } else
            silence(data);
        bridge.process(left, right, data.numSamples);
        if (left && std::all_of(left, left + data.numSamples, [](float s) { return s == 0.f; }))
            data.outputs[0].silenceFlags |= 1;
        if (right && std::all_of(right, right + data.numSamples, [](float s) { return s == 0.f; }))
            data.outputs[0].silenceFlags |= 2;
        int offset = 0;
        uint32_t message = 0;
        while (bridge.readMidiOutput(offset, message)) {
            const unsigned type = message & 0xf0;
            if (type == 0x80 || type == 0x90)
                emitMidi(data.outputEvents, offset, message & 15, (message >> 8) & 127,
                         type == 0x90 ? (message >> 16) & 127 : 0);
        }
        return kResultOk;
    }

    tresult PLUGIN_API getState(IBStream* destination) override {
        if (!destination)
            return kInvalidArgument;
        try {
            std::lock_guard<std::recursive_mutex> lock(access);
            std::ostringstream data;
            data.imbue(std::locale::classic());
            std::string error;
            if (!engine.save(data, error))
                return kResultFalse;
            const auto payload = data.str();
            if (payload.size() > maxStateSize)
                return kResultFalse;
            IBStreamer output(destination, kLittleEndian);
            return output.writeInt32(stateMagic) && output.writeInt32(stateVersion) &&
                           output.writeInt32(followsHost() ? 1 : 0) &&
                           output.writeInt32(int32(payload.size())) &&
                           output.writeRaw(payload.data(), TSize(payload.size())) == TSize(payload.size())
                       ? kResultOk
                       : kResultFalse;
        } catch (...) {
            return kResultFalse;
        }
    }
    tresult PLUGIN_API setState(IBStream* source) override {
        if (!source)
            return kInvalidArgument;
        try {
            IBStreamer input(source, kLittleEndian);
            int32 magic = 0, version = 0, follow = 0, size = 0;
            if (!input.readInt32(magic) || magic != stateMagic || !input.readInt32(version) ||
                version != stateVersion || !input.readInt32(follow) || (follow != 0 && follow != 1) ||
                !input.readInt32(size) || size <= 0 || size > maxStateSize)
                return kResultFalse;
            std::string payload(static_cast<size_t>(size), '\0');
            if (input.readRaw(payload.data(), size) != size)
                return kResultFalse;
            std::istringstream data(std::move(payload));
            data.imbue(std::locale::classic());
            std::string error;
            std::lock_guard<std::recursive_mutex> lock(access);
            if (!engine.open(data, error, (directory / L"samples").u8string()))
                return kResultFalse;
            sync = follow != 0;
            EditControllerEx1::setParamNormalized(FollowHost, follow != 0 ? 1. : 0.);
            EditControllerEx1::setParamNormalized(Master, engine.snapshot().volume);
            resetPending = true;
            revision.fetch_add(1);
            return kResultOk;
        } catch (...) {
            return kResultFalse;
        }
    }

    tresult PLUGIN_API setParamNormalized(ParamID id, ParamValue value) override {
        if (!std::isfinite(value))
            return kInvalidArgument;
        const auto result = EditControllerEx1::setParamNormalized(id, value);
        if (id == FollowHost)
            sync = value >= .5;
        return result;
    }
    IPlugView* PLUGIN_API createView(FIDString name) override;
    lab::Engine& editorEngine() override { return engine; }
    std::filesystem::path editorDirectory() const override { return directory; }
    uint64_t restoredRevision() const override { return revision.load(); }
    bool followsHost() const override { return sync.load(); }
    void setFollowHost(bool enabled) override {
        EditControllerEx1::setParamNormalized(FollowHost, enabled ? 1. : 0.);
        sync = enabled;
        beginEdit(FollowHost);
        performEdit(FollowHost, enabled ? 1. : 0.);
        endEdit(FollowHost);
        setDirty(true);
    }
    void suspendEditorAudio(bool suspend) override {
        if (suspend) {
            if (!editorLock.owns_lock())
                editorLock.lock();
        } else if (editorLock.owns_lock()) {
            resetPending = true;
            editorLock.unlock();
        }
    }
    void projectEdited(bool replaced) override {
        if (replaced)
            resetPending = true;
        const double value = engine.snapshot().volume;
        if (std::abs(value - getParamNormalized(Master)) > 1.e-6) {
            EditControllerEx1::setParamNormalized(Master, value);
            beginEdit(Master);
            performEdit(Master, value);
            endEdit(Master);
        }
        setDirty(true);
    }

private:
    lab::Engine engine;
    lab::HostAudio bridge{engine};
    const std::filesystem::path directory = userDirectory();
    std::recursive_mutex access;
    std::unique_lock<std::recursive_mutex> editorLock{access, std::defer_lock};
    std::atomic<bool> sync{true}, resetPending{false};
    std::atomic<uint64_t> revision{0};
    std::array<std::array<bool, 128>, 16> midiOut{};
    double sampleRate = lab::Rate;

    void applyParameters(ProcessData& data) {
        auto* changes = data.inputParameterChanges;
        if (!changes)
            return;
        for (int32 index = 0; index < changes->getParameterCount(); ++index) {
            auto* queue = changes->getParameterData(index);
            if (!queue)
                continue;
            const auto id = queue->getParameterId();
            for (int32 point = 0; point < queue->getPointCount(); ++point) {
                int32 offset = 0;
                ParamValue value = 0.;
                if (queue->getPoint(point, offset, value) != kResultOk || !std::isfinite(value))
                    continue;
                if (id == FollowHost)
                    sync = value >= .5;
                else if (id == Master) {
                    if (data.numSamples > 0)
                        bridge.volume(value, std::clamp(offset, 0, data.numSamples - 1));
                    else
                        engine.setVolume(std::clamp(value, 0., 1.));
                }
            }
        }
    }
    void emitMidi(IEventList* events, int offset, int channel, int pitch, int velocity) {
        if (!events)
            return;
        Event event{};
        event.sampleOffset = offset;
        event.busIndex = 0;
        if (velocity) {
            event.type = Event::kNoteOnEvent;
            event.noteOn = {int16(channel), int16(pitch), 0.f, velocity / 127.f, 0, -1};
        } else {
            event.type = Event::kNoteOffEvent;
            event.noteOff.channel = int16(channel);
            event.noteOff.pitch = int16(pitch);
            event.noteOff.noteId = -1;
        }
        if (events->addEvent(event) == kResultOk)
            midiOut[channel][pitch] = velocity != 0;
    }
    void clearMidiOutput(IEventList* events) {
        if (events)
            for (int channel = 0; channel < 16; ++channel)
                for (int pitch = 0; pitch < 128; ++pitch)
                    if (midiOut[channel][pitch])
                        emitMidi(events, 0, channel, pitch, 0);
    }
};

class KickView final : public CPluginView {
public:
    explicit KickView(KickVst& owner) : processor(&owner) { setRect({0, 0, 1120, 630}); }
    ~KickView() override {
        if (child)
            removed();
    }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type && std::strcmp(type, kPlatformTypeHWND) == 0 ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent, FIDString type) override {
        if (!parent || child || isPlatformTypeSupported(type) != kResultTrue)
            return kInvalidArgument;
        try {
            child = static_cast<HWND>(
                lab::attachHostedEditor(parent, *processor, rect.getWidth(), rect.getHeight()));
            return child ? CPluginView::attached(parent, type) : kResultFalse;
        } catch (...) {
            return kResultFalse;
        }
    }
    tresult PLUGIN_API removed() override {
        if (child) {
            lab::detachHostedEditor(child);
            child = nullptr;
        }
        return CPluginView::removed();
    }
    tresult PLUGIN_API canResize() override { return kResultTrue; }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* size) override {
        if (!size)
            return kInvalidArgument;
        size->right = size->left + std::clamp(size->getWidth(), 800, 2304);
        size->bottom = size->top + std::clamp(size->getHeight(), 450, 1296);
        return kResultTrue;
    }
    tresult PLUGIN_API onSize(ViewRect* size) override {
        if (!size)
            return kInvalidArgument;
        if (child)
            SetWindowPos(child, nullptr, 0, 0, size->getWidth(), size->getHeight(),
                         SWP_NOZORDER | SWP_NOACTIVATE);
        return CPluginView::onSize(size);
    }

private:
    IPtr<KickVst> processor;
    HWND child = nullptr;
};
IPlugView* KickVst::createView(FIDString name) {
    if (!name || std::strcmp(name, ViewType::kEditor) != 0)
        return nullptr;
    try {
        return new KickView(*this);
    } catch (...) {
        return nullptr;
    }
}
} // namespace

BEGIN_FACTORY_DEF("ANKS Labs", "https://github.com/olivershadd-star/KICK", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(kickLabId), Steinberg::PClassInfo::kManyInstances, kVstAudioEffectClass,
           "KICK Lab", 0, Steinberg::Vst::PlugType::kInstrumentDrum, KICKLAB_PLUGIN_VERSION,
           kVstVersionString, KickVst::create)
END_FACTORY
