// SPDX-License-Identifier: AGPL-3.0-or-later
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/gui/iplugview.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace Steinberg;
using namespace Steinberg::Vst;

void require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "Pass the VST3 bundle to the test host.");
        std::string error;
        auto module = VST3::Hosting::Module::create(std::filesystem::absolute(argv[1]).u8string(), error);
        if (!module)
            throw std::runtime_error(error);
        const auto& factory = module->getFactory();
        const auto infos = factory.classInfos();
        const auto plugin = std::find_if(infos.begin(), infos.end(), [](const auto& item) {
            return item.category() == kVstAudioEffectClass && item.name() == "KICK Lab";
        });
        require(plugin != infos.end(), "KICK Lab VST3 class missing.");
        auto instance = factory.createInstance<IComponent>(plugin->ID());
        auto other = factory.createInstance<IComponent>(plugin->ID());
        auto host = owned(new HostApplication);
        require(instance && other && instance->initialize(host) == kResultOk &&
                    other->initialize(host) == kResultOk,
                "The host could not initialise two KICK instances.");
        FUnknownPtr<IAudioProcessor> audio(instance);
        FUnknownPtr<IEditController> controller(instance);
        FUnknownPtr<IAudioProcessor> otherAudio(other);
        require(audio && controller && otherAudio, "KICK VST3 processor/controller unavailable.");
        auto output = SpeakerArr::kStereo;
        require(audio->setBusArrangements(nullptr, 0, &output, 1) == kResultOk,
                "Stereo instrument bus rejected.");
        require(instance->activateBus(kAudio, kOutput, 0, true) == kResultOk &&
                    instance->activateBus(kEvent, kInput, 0, true) == kResultOk,
                "Host could not activate the instrument buses.");
        ProcessSetup setup{kRealtime, kSample32, 511, 44100.};
        require(audio->setupProcessing(setup) == kResultOk && instance->setActive(true) == kResultOk &&
                    audio->setProcessing(true) == kResultOk,
                "Host could not prepare audio at 44.1 kHz.");
        require(otherAudio->setupProcessing(setup) == kResultOk && other->setActive(true) == kResultOk &&
                    otherAudio->setProcessing(true) == kResultOk,
                "The second instance could not prepare audio.");
        require(audio->getLatencySamples() > 0, "Buffered rendering failed to report latency.");

        auto state = owned(new MemoryStream);
        require(instance->getState(state) == kResultOk &&
                    state->seek(0, IBStream::kIBSeekSet, nullptr) == kResultOk &&
                    instance->setState(state) == kResultOk,
                "The DAW could not round-trip the plug-in state.");

        std::array<float, 511> left{}, right{};
        float* channels[]{left.data(), right.data()};
        AudioBusBuffers buffer{};
        buffer.numChannels = 2;
        buffer.channelBuffers32 = channels;
        EventList notes;
        ProcessContext clock{};
        clock.state =
            ProcessContext::kTempoValid | ProcessContext::kProjectTimeMusicValid | ProcessContext::kPlaying;
        clock.tempo = 123.;
        clock.sampleRate = 44100.;
        ProcessData data{};
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numOutputs = 1;
        data.outputs = &buffer;
        data.inputEvents = &notes;
        data.processContext = &clock;
        Event hit{};
        hit.type = Event::kNoteOnEvent;
        hit.noteOn.channel = 0;
        hit.noteOn.pitch = 36;
        hit.noteOn.velocity = .9f;
        hit.sampleOffset = 62;
        notes.addEvent(hit);
        double peak = 0.;
        for (int pass = 0; pass < 16; ++pass) {
            data.numSamples = pass % 2 ? 511 : 127;
            require(audio->process(data) == kResultOk, "KICK refused a variable host audio block.");
            for (int i = 0; i < data.numSamples; ++i) {
                require(std::isfinite(left[i]) && std::isfinite(right[i]), "KICK returned invalid samples.");
                peak = std::max(peak, std::abs(double(left[i])));
            }
            notes.clear();
            clock.projectTimeSamples += data.numSamples;
            clock.projectTimeMusic =
                double(clock.projectTimeSamples) * clock.tempo / (60. * clock.sampleRate);
        }
        require(peak > .02, "A MIDI kick did not produce audio in the DAW.");
        for (int pass = 0; pass < 4; ++pass) {
            require(otherAudio->process(data) == kResultOk, "The second VST3 instance could not render.");
            require(
                std::all_of(left.begin(), left.begin() + data.numSamples, [](float s) { return s == 0.f; }),
                "A MIDI hit leaked to another instance.");
        }

        auto view = owned(controller->createView(ViewType::kEditor));
        HWND parent = CreateWindowExW(0, L"STATIC", L"KICK VST3 test host", WS_OVERLAPPEDWINDOW, 0, 0, 1200,
                                      780, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(view && parent, "The host could not create the editor frame.");
        require(view->isPlatformTypeSupported(kPlatformTypeHWND) == kResultTrue &&
                    view->attached(parent, kPlatformTypeHWND) == kResultOk,
                "The KICK editor did not attach.");
        ViewRect rect{0, 0, 1000, 600};
        require(view->onSize(&rect) == kResultOk, "The host could not resize the editor.");
        HWND child = FindWindowExW(parent, nullptr, L"KickLabVst3Surface", nullptr);
        require(child != nullptr, "The plug-in did not embed KICK's existing Windows interface.");
        audio->setProcessing(false);
        audio->setProcessing(true);
        data.numSamples = 511;
        require(audio->process(data) == kResultOk, "KICK could not restart processing.");
        const auto click = [&](int x, int y) {
            const auto location = MAKELPARAM(x * rect.getWidth() / 1600, y * rect.getHeight() / 900);
            SendMessageW(child, WM_LBUTTONDOWN, MK_LBUTTON, location);
            SendMessageW(child, WM_LBUTTONUP, 0, location);
        };
        click(832, 436); // PAD MODE
        click(832, 788); // Pad 1
        bool audible = false;
        for (int pass = 0; pass < 4; ++pass) {
            clock.projectTimeSamples += data.numSamples;
            clock.projectTimeMusic =
                double(clock.projectTimeSamples) * clock.tempo / (60. * clock.sampleRate);
            require(audio->process(data) == kResultOk, "KICK could not render the editor's pad trigger.");
            audible |= std::any_of(left.begin(), left.end(), [](float s) { return std::abs(s) > .02f; });
        }
        require(audible, "Clicking a pad did not produce audio in the DAW.");
        click(216, 345); // SÉQ
        click(873, 525); // Toggle a drum step
        click(136, 345); // Return to KICK
        require(view->removed() == kResultOk, "The editor could not detach.");
        DestroyWindow(parent);
        view = nullptr;

        audio->setProcessing(false);
        otherAudio->setProcessing(false);
        instance->setActive(false);
        other->setActive(false);
        instance->terminate();
        other->terminate();
        std::cout << "VST3 stereo, MIDI, two instances, session state and Win32 editor passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
