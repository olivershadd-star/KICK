// SPDX-License-Identifier: AGPL-3.0-or-later
// Original AudIO four-slot insert model with the two Airwindows processors
// already validated by the Windows prototype.
#include <set>
#include <stdexcept>
#include "airwindows/audioeffectx.h"
#include <utility>
#define __audioeffect__
namespace awlow {
#include "airwindows/src/Lowpass/Lowpass.h"
#include "airwindows/src/Lowpass/Lowpass.cpp"
#include "airwindows/src/Lowpass/LowpassProc.cpp"
} // namespace awlow
namespace awdrive {
#include "airwindows/src/PurestDrive/PurestDrive.h"
#include "airwindows/src/PurestDrive/PurestDrive.cpp"
#include "airwindows/src/PurestDrive/PurestDriveProc.cpp"
} // namespace awdrive
namespace awhighpass {
#include "airwindows/src/Highpass/Highpass.h"
#include "airwindows/src/Highpass/Highpass.cpp"
#include "airwindows/src/Highpass/HighpassProc.cpp"
} // namespace awhighpass
namespace awisolator {
#include "airwindows/src/Isolator/Isolator.h"
#include "airwindows/src/Isolator/Isolator.cpp"
#include "airwindows/src/Isolator/IsolatorProc.cpp"
} // namespace awisolator
namespace awtube2 {
#include "airwindows/src/Tube2/Tube2.h"
#include "airwindows/src/Tube2/Tube2.cpp"
#include "airwindows/src/Tube2/Tube2Proc.cpp"
} // namespace awtube2
namespace awmojo {
#include "airwindows/src/Mojo/Mojo.h"
#include "airwindows/src/Mojo/Mojo.cpp"
#include "airwindows/src/Mojo/MojoProc.cpp"
} // namespace awmojo
namespace awdrumslam {
#include "airwindows/src/DrumSlam/DrumSlam.h"
#include "airwindows/src/DrumSlam/DrumSlam.cpp"
#include "airwindows/src/DrumSlam/DrumSlamProc.cpp"
} // namespace awdrumslam
namespace awbuttercomp2 {
#include "airwindows/src/ButterComp2/ButterComp2.h"
#include "airwindows/src/ButterComp2/ButterComp2.cpp"
#include "airwindows/src/ButterComp2/ButterComp2Proc.cpp"
} // namespace awbuttercomp2
namespace awsoftgate {
#include "airwindows/src/SoftGate/SoftGate.h"
#include "airwindows/src/SoftGate/SoftGate.cpp"
#include "airwindows/src/SoftGate/SoftGateProc.cpp"
} // namespace awsoftgate
namespace awchorus {
#include "airwindows/src/Chorus/Chorus.h"
#include "airwindows/src/Chorus/Chorus.cpp"
#include "airwindows/src/Chorus/ChorusProc.cpp"
} // namespace awchorus
namespace awstarchild {
#include "airwindows/src/StarChild/StarChild.h"
#include "airwindows/src/StarChild/StarChild.cpp"
#include "airwindows/src/StarChild/StarChildProc.cpp"
} // namespace awstarchild
namespace awreverb {
#include "airwindows/src/Reverb/Reverb.h"
#include "airwindows/src/Reverb/Reverb.cpp"
#include "airwindows/src/Reverb/ReverbProc.cpp"
} // namespace awreverb
namespace awloud {
#include "airwindows/src/Loud/Loud.h"
#include "airwindows/src/Loud/Loud.cpp"
#include "airwindows/src/Loud/LoudProc.cpp"
} // namespace awloud
namespace awmackity {
#include "airwindows/src/Mackity/Mackity.h"
#include "airwindows/src/Mackity/Mackity.cpp"
#include "airwindows/src/Mackity/MackityProc.cpp"
} // namespace awmackity
namespace awbaxandall2 {
#include "airwindows/src/Baxandall2/Baxandall2.h"
#include "airwindows/src/Baxandall2/Baxandall2.cpp"
#include "airwindows/src/Baxandall2/Baxandall2Proc.cpp"
} // namespace awbaxandall2
namespace awbiquad2 {
#include "airwindows/src/Biquad2/Biquad2.h"
#include "airwindows/src/Biquad2/Biquad2.cpp"
#include "airwindows/src/Biquad2/Biquad2Proc.cpp"
} // namespace awbiquad2
namespace awpressure5 {
#include "airwindows/src/Pressure5/Pressure5.h"
#include "airwindows/src/Pressure5/Pressure5.cpp"
#include "airwindows/src/Pressure5/Pressure5Proc.cpp"
} // namespace awpressure5
namespace awpop2 {
#include "airwindows/src/Pop2/Pop2.h"
#include "airwindows/src/Pop2/Pop2.cpp"
#include "airwindows/src/Pop2/Pop2Proc.cpp"
} // namespace awpop2
namespace awautopan {
#include "airwindows/src/AutoPan/AutoPan.h"
#include "airwindows/src/AutoPan/AutoPan.cpp"
#include "airwindows/src/AutoPan/AutoPanProc.cpp"
} // namespace awautopan
namespace awchorusensemble {
#include "airwindows/src/ChorusEnsemble/ChorusEnsemble.h"
#include "airwindows/src/ChorusEnsemble/ChorusEnsemble.cpp"
#include "airwindows/src/ChorusEnsemble/ChorusEnsembleProc.cpp"
} // namespace awchorusensemble
namespace awpurestecho {
#include "airwindows/src/PurestEcho/PurestEcho.h"
#include "airwindows/src/PurestEcho/PurestEcho.cpp"
#include "airwindows/src/PurestEcho/PurestEchoProc.cpp"
} // namespace awpurestecho
namespace awtapedelay2 {
#include "airwindows/src/TapeDelay2/TapeDelay2.h"
#include "airwindows/src/TapeDelay2/TapeDelay2.cpp"
#include "airwindows/src/TapeDelay2/TapeDelay2Proc.cpp"
} // namespace awtapedelay2
namespace awchamber2 {
#include "airwindows/src/Chamber2/Chamber2.h"
#include "airwindows/src/Chamber2/Chamber2.cpp"
#include "airwindows/src/Chamber2/Chamber2Proc.cpp"
} // namespace awchamber2
namespace awgalactic {
#include "airwindows/src/Galactic/Galactic.h"
#include "airwindows/src/Galactic/Galactic.cpp"
#include "airwindows/src/Galactic/GalacticProc.cpp"
} // namespace awgalactic
namespace awderez2 {
#include "airwindows/src/DeRez2/DeRez2.h"
#include "airwindows/src/DeRez2/DeRez2.cpp"
#include "airwindows/src/DeRez2/DeRez2Proc.cpp"
} // namespace awderez2
namespace awbitglitter {
#include "airwindows/src/BitGlitter/BitGlitter.h"
#include "airwindows/src/BitGlitter/BitGlitter.cpp"
#include "airwindows/src/BitGlitter/BitGlitterProc.cpp"
} // namespace awbitglitter
namespace awpurestgain {
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/PurestGain/PurestGain.h"
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/PurestGain/PurestGain.cpp"
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/PurestGain/PurestGainProc.cpp"
} // namespace awpurestgain
namespace aweverytrim {
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/EveryTrim/EveryTrim.h"
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/EveryTrim/EveryTrim.cpp"
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/EveryTrim/EveryTrimProc.cpp"
} // namespace aweverytrim
namespace awglitchshifter {
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/GlitchShifter/GlitchShifter.h"
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/GlitchShifter/GlitchShifter.cpp"
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/GlitchShifter/GlitchShifterProc.cpp"
} // namespace awglitchshifter
namespace awtremosquare {
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/TremoSquare/TremoSquare.h"
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/TremoSquare/TremoSquare.cpp"
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/TremoSquare/TremoSquareProc.cpp"
} // namespace awtremosquare
namespace awfracture {
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/Fracture/Fracture.h"
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/Fracture/Fracture.cpp"
#include "../../../../upstream/0700-AAM/AudIO/AudIO/airwindows/src/Fracture/FractureProc.cpp"
} // namespace awfracture
#undef __audioeffect__

static AudIO::ObjectFactoryRegistration<awlow::Lowpass> registerLowpass("Lowpass", 1, "AirWindows", "Plugin",
                                                                        "Filter");
static AudIO::ObjectFactoryRegistration<awdrive::PurestDrive>
    registerPurestDrive("PurestDrive", 1, "AirWindows", "Plugin", "Saturation");
static AudIO::ObjectFactoryRegistration<awhighpass::Highpass> registerHighpass("Highpass", 1, "AirWindows",
                                                                               "Plugin", "Filter");
static AudIO::ObjectFactoryRegistration<awisolator::Isolator> registerIsolator("Isolator", 1, "AirWindows",
                                                                               "Plugin", "Filter");
static AudIO::ObjectFactoryRegistration<awtube2::Tube2> registerTube2("Tube2", 1, "AirWindows", "Plugin",
                                                                      "Saturation");
static AudIO::ObjectFactoryRegistration<awmojo::Mojo> registerMojo("Mojo", 1, "AirWindows", "Plugin",
                                                                   "Saturation");
static AudIO::ObjectFactoryRegistration<awdrumslam::DrumSlam> registerDrumSlam("DrumSlam", 1, "AirWindows",
                                                                               "Plugin", "Dynamics");
static AudIO::ObjectFactoryRegistration<awbuttercomp2::ButterComp2>
    registerButterComp2("ButterComp2", 1, "AirWindows", "Plugin", "Dynamics");
static AudIO::ObjectFactoryRegistration<awsoftgate::SoftGate> registerSoftGate("SoftGate", 1, "AirWindows",
                                                                               "Plugin", "Dynamics");
static AudIO::ObjectFactoryRegistration<awchorus::Chorus> registerChorus("Chorus", 1, "AirWindows", "Plugin",
                                                                         "Ambience");
static AudIO::ObjectFactoryRegistration<awstarchild::StarChild>
    registerStarChild("StarChild", 1, "AirWindows", "Plugin", "Ambience");
static AudIO::ObjectFactoryRegistration<awreverb::Reverb> registerReverb("Reverb", 1, "AirWindows", "Plugin",
                                                                         "Reverb");
static AudIO::ObjectFactoryRegistration<awloud::Loud> registerLoud("Loud", 1, "AirWindows", "Plugin",
                                                                   "Distortion");
static AudIO::ObjectFactoryRegistration<awmackity::Mackity> registerMackity("Mackity", 1, "AirWindows",
                                                                            "Plugin", "Distortion");
static AudIO::ObjectFactoryRegistration<awbaxandall2::Baxandall2>
    registerBaxandall2("Baxandall2", 1, "AirWindows", "Plugin", "EQ");
static AudIO::ObjectFactoryRegistration<awbiquad2::Biquad2> registerBiquad2("Biquad2", 1, "AirWindows",
                                                                            "Plugin", "Filter");
static AudIO::ObjectFactoryRegistration<awpressure5::Pressure5>
    registerPressure5("Pressure5", 1, "AirWindows", "Plugin", "Dynamics");
static AudIO::ObjectFactoryRegistration<awpop2::Pop2> registerPop2("Pop2", 1, "AirWindows", "Plugin",
                                                                   "Dynamics");
static AudIO::ObjectFactoryRegistration<awautopan::AutoPan> registerAutoPan("AutoPan", 1, "AirWindows",
                                                                            "Plugin", "Modulation");
static AudIO::ObjectFactoryRegistration<awchorusensemble::ChorusEnsemble>
    registerChorusEnsemble("ChorusEnsemble", 1, "AirWindows", "Plugin", "Modulation");
static AudIO::ObjectFactoryRegistration<awpurestecho::PurestEcho>
    registerPurestEcho("PurestEcho", 1, "AirWindows", "Plugin", "Delay");
static AudIO::ObjectFactoryRegistration<awtapedelay2::TapeDelay2>
    registerTapeDelay2("TapeDelay2", 1, "AirWindows", "Plugin", "Delay");
static AudIO::ObjectFactoryRegistration<awchamber2::Chamber2> registerChamber2("Chamber2", 1, "AirWindows",
                                                                               "Plugin", "Reverb");
static AudIO::ObjectFactoryRegistration<awgalactic::Galactic> registerGalactic("Galactic", 1, "AirWindows",
                                                                               "Plugin", "Reverb");
static AudIO::ObjectFactoryRegistration<awderez2::DeRez2> registerDeRez2("DeRez2", 1, "AirWindows", "Plugin",
                                                                         "Lo-Fi");
static AudIO::ObjectFactoryRegistration<awbitglitter::BitGlitter>
    registerBitGlitter("BitGlitter", 1, "AirWindows", "Plugin", "Lo-Fi");
static AudIO::ObjectFactoryRegistration<awpurestgain::PurestGain>
    registerPurestGain("PurestGain", 1, "AirWindows", "Plugin", "Utility / Gain");
static AudIO::ObjectFactoryRegistration<aweverytrim::EveryTrim>
    registerEveryTrim("EveryTrim", 1, "AirWindows", "Plugin", "Utility / Gain");
static AudIO::ObjectFactoryRegistration<awglitchshifter::GlitchShifter>
    registerGlitchShifter("GlitchShifter", 1, "AirWindows", "Plugin", "Pitch / Glitch");
static AudIO::ObjectFactoryRegistration<awtremosquare::TremoSquare>
    registerTremoSquare("TremoSquare", 1, "AirWindows", "Plugin", "Rhythmic");
static AudIO::ObjectFactoryRegistration<awfracture::Fracture> registerFracture("Fracture", 1, "AirWindows",
                                                                               "Plugin", "Creative");

struct PadEffects : public AudIO::DawInserts {
    static_assert(lab::InsertSlots == AudIO::DawInserts::MAX_INSERTS, "KICK insert count changed");
    std::array<lab::InsertEffect, lab::InsertSlots> types{};
    explicit PadEffects(const lab::PadEdit& edit) {
        for (int slot = 0; slot < lab::InsertSlots; ++slot) {
            types[slot] = edit.inserts[slot].effect;
            if (types[slot] != lab::InsertEffect::None && addEffect(lab::insertEffectName(types[slot]), slot))
                throw std::runtime_error("Effet AudIO introuvable.");
        }
        sync(edit);
        prepareToPlay(lab::Rate, lab::Block);
    }
    void sync(const lab::PadEdit& edit) {
        setBypassAllEffects(edit.insertsBypass);
        for (int slot = 0; slot < lab::InsertSlots; ++slot) {
            setEffectBypass(slot, edit.inserts[slot].bypass);
            int count = lab::insertParameterCount(edit.inserts[slot].effect);
            for (int parameter = 0; parameter < count; ++parameter)
                setEffectParameter(slot, parameter, float(edit.inserts[slot].parameters[parameter]));
        }
    }
    int tailBlocks(bool serial = false) const {
        int result = 32;
        for (int slot = 0; slot < lab::InsertSlots; ++slot) {
            const auto type = types[slot];
            if (type == lab::InsertEffect::None || (serial && isEffectBypassed(slot)))
                continue;
            const int tail = lab::insertEffectCatalog()[int(type) - 1].tailBlocks;
            result = serial ? result + tail : std::max(result, tail);
        }
        return result;
    }
    void render(AudIO::Buffer<float>& buffer) { process(buffer); }
};

class VoiceEnvelope {
public:
    bool active() const { return stage != Stage::Idle; }
    void reset() {
        stage = Stage::Idle;
        value = 0;
    }
    void start(const lab::EnvelopeSettings& parameters) {
        value = 0;
        if (parameters.attack > 0)
            stage = Stage::Attack;
        else
            enterHold(parameters);
    }
    void release(const lab::EnvelopeSettings& parameters) {
        if (!active() || stage == Stage::Release)
            return;
        if (parameters.release <= 0) {
            reset();
            return;
        }
        releaseStep = value / frames(parameters.release, 4.);
        stage = Stage::Release;
    }
    double tick(const lab::EnvelopeSettings& parameters) {
        switch (stage) {
            case Stage::Attack:
                value += 1. / frames(parameters.attack);
                if (value >= 1.)
                    enterHold(parameters);
                break;
            case Stage::Hold:
                if (--holdFrames == 0)
                    stage = parameters.decay > 0 ? Stage::Decay : Stage::Sustain;
                break;
            case Stage::Decay:
                value -= (1. - parameters.sustain) / frames(parameters.decay);
                if (value <= parameters.sustain) {
                    value = parameters.sustain;
                    stage = Stage::Sustain;
                }
                break;
            case Stage::Sustain:
                value = parameters.sustain;
                break;
            case Stage::Release:
                value -= releaseStep;
                if (value <= 0.)
                    reset();
                break;
            case Stage::Idle:
                break;
        }
        return value;
    }

private:
    enum class Stage {
        Idle,
        Attack,
        Hold,
        Decay,
        Sustain,
        Release
    };
    static double frames(double time, double maximum = 2.) {
        return std::max(.0001, time * time * maximum) * lab::Rate;
    }
    void enterHold(const lab::EnvelopeSettings& parameters) {
        value = 1.;
        holdFrames = parameters.hold > 0 ? int(std::lround(frames(parameters.hold))) : 0;
        stage = holdFrames ? Stage::Hold : (parameters.decay > 0 ? Stage::Decay : Stage::Sustain);
    }
    Stage stage = Stage::Idle;
    double value = 0, releaseStep = 0;
    int holdFrames = 0;
};

class SampleVoice : public AudIO::AudioPlayback {
public:
    lab::PadEdit edit;
    double projectTempo = 120;
    double velocityGain = 1.;
    void trigger(double transpose = 0, double velocity = 1., bool reverse = false, bool extendedPitch = false,
                 bool loop = false, int delay = 0) {
        warping = edit.warp && (edit.end - edit.start) * maxSamples >= 512;
        const double tempoRatio = edit.loopSync && !warping ? projectTempo / edit.sourceBpm : 1.;
        setSlice(edit.start, edit.end, std::pow(2., (edit.semitones + transpose) / 12.) * tempoRatio,
                 edit.fadeMs, extendedPitch);
        setReverse(reverse);
        velocityGain = std::clamp(velocity, 0., 1.);
        setLooping(loop);
        play(true);
        startDelay = delay;
        extended = {};
        extended.oldGrain = extended.grain = readIndex;
        amplitude.start(amplitudeSettings());
        pitchEnvelope.start(edit.pitchEnvelope);
        filterEnvelope.start(edit.filterEnvelope);
    }
    void release() {
        amplitude.release(amplitudeSettings());
        pitchEnvelope.release(edit.pitchEnvelope);
        filterEnvelope.release(edit.filterEnvelope);
        if (!amplitude.active())
            SampleVoice::stop();
    }
    void stop() override {
        AudIO::AudioPlayback::stop();
        amplitude.reset();
        pitchEnvelope.reset();
        filterEnvelope.reset();
    }
    bool renderDry(float* const* out) {
        for (int c = 0; c < 2; ++c)
            std::fill_n(out[c], lab::Block, 0.f);
        if (!isPlaying() && !amplitude.active())
            return false;
        const int firstSample = std::exchange(startDelay, 0);
        if (warping || edit.lfoShape || edit.pitchDepth || edit.voiceFilter != lab::VoiceFilter::Off)
            renderModulated(out, firstSample);
        else
            renderSamples(out, 2, firstSample);
        const bool envelopeWasRunning = amplitude.active();
        const auto shape = amplitudeSettings();
        for (int n = firstSample; n < lab::Block; ++n) {
            const auto value = amplitude.tick(shape);
            for (int c = 0; c < 2; ++c)
                out[c][n] = float(out[c][n] * value);
        }
        const bool sounded = isPlaying() || envelopeWasRunning;
        if (!isPlaying() || !amplitude.active())
            SampleVoice::stop();
        return sounded;
    }

private:
    lab::EnvelopeSettings amplitudeSettings() const {
        return {edit.attack, edit.hold, edit.decay, edit.sustain, edit.release};
    }
    VoiceEnvelope amplitude, pitchEnvelope, filterEnvelope;
    struct ExtendedPlayback {
        double phase = 0, grain = 0, oldGrain = 0;
        int crossfade = 0;
        std::array<double, 2> filter{}, integrator1{}, integrator2{};
        double cutoffFactor = 0;
        int filterUpdate = 0;
    } extended;
    int startDelay = 0;
    bool warping = false;

    void renderModulated(float* const* out, int firstSample) {
        const auto* source = file();
        if (!isPlaying() || !source || maxSamples <= 0)
            return;
        const int begin = std::min(maxSamples - 1, int(sliceStart * maxSamples));
        const int end = std::clamp(int(std::ceil(sliceEnd * maxSamples)), begin + 1, maxSamples);
        const bool warp = warping;
        const bool loop = isLooping();
        const double direction = mode == FORWARD ? 1. : -1.;
        const double tempoRatio = warp ? projectTempo / edit.sourceBpm : 1.;
        constexpr int hop = 480;
        auto boundary = [&](double position) {
            if (loop) {
                if (position < begin || position >= end) {
                    const double length = end - begin;
                    position -= std::floor((position - begin) / length) * length;
                }
                return position;
            }
            return std::clamp(position, double(begin), double(end - 1));
        };
        auto read = [&](int channel, double position) {
            position = boundary(position);
            const auto& data = source->samples[std::min(channel, source->getNumChannels() - 1)];
            const int a = int(position), b = a + 1 == end ? (loop ? begin : a) : a + 1;
            return data[a] + (data[b] - data[a]) * (position - a);
        };
        for (int n = firstSample; n < lab::Block; ++n) {
            if (readIndex < begin || readIndex >= end) {
                if (!loop) {
                    m_playing = false;
                    break;
                }
                readIndex = boundary(readIndex);
            }
            double lfo = 0;
            const double phase = extended.phase;
            switch (edit.lfoShape) {
                case 1:
                    lfo = std::sin(6.283185307179586 * phase);
                    break;
                case 2:
                    lfo = 1. - 4. * std::abs(phase - .5);
                    break;
                case 3:
                    lfo = phase < .5 ? 1. : -1.;
                    break;
                case 4:
                    lfo = phase * 2. - 1.;
                    break;
            }
            extended.phase += edit.lfoRate / lab::Rate;
            if (extended.phase >= 1.)
                extended.phase -= 1.;
            const double pitchShift =
                lfo * edit.lfoPitch + edit.pitchDepth * pitchEnvelope.tick(edit.pitchEnvelope);
            const double pitch = pitchRatio * (pitchShift == 0. ? 1. : std::exp2(pitchShift / 12.));
            const double pan = std::clamp(lfo * edit.lfoPan, -1., 1.);
            const double level = edit.lfoShape ? 1. - (1. - lfo) * edit.lfoLevel * .5 : 1.;
            const double fade = fadeFrames > 0
                                    ? std::clamp(std::min(readIndex - begin, end - 1 - readIndex) /
                                                     std::min(fadeFrames * tempoRatio, (end - begin) * .5),
                                                 0., 1.)
                                    : 1.;
            const double mix = extended.crossfade / double(hop);
            const double filter = edit.lfoShape && edit.lfoFilter > 0
                                      ? .02 + .98 * (1. - edit.lfoFilter * (1. - lfo) * .5)
                                      : 1.;
            const bool filterEnabled = edit.voiceFilter != lab::VoiceFilter::Off;
            const double damping = 2. - 1.9 * edit.resonance;
            const double filterShift =
                edit.filterDepth * filterEnvelope.tick(edit.filterEnvelope) + lfo * edit.lfoFilter;
            if (filterEnabled && extended.filterUpdate == 0) {
                const double hz = std::clamp(edit.cutoffHz * std::exp2(4. * filterShift), 20., 20000.);
                extended.cutoffFactor = std::tan(3.141592653589793 * hz / lab::Rate);
            }
            extended.filterUpdate = (extended.filterUpdate + 1) & 7;
            for (int channel = 0; channel < 2; ++channel) {
                const double sample =
                    warp ? read(channel, extended.oldGrain) * (1. - mix) + read(channel, extended.grain) * mix
                         : read(channel, readIndex);
                auto& history = extended.filter[channel];
                double value = 0;
                if (filterEnabled) {
                    // Two integrators with independent stereo state. The
                    // trapezoidal update remains stable during cutoff sweeps.
                    const double g = extended.cutoffFactor;
                    auto& i1 = extended.integrator1[channel];
                    auto& i2 = extended.integrator2[channel];
                    const double band = (i1 + g * (sample - i2)) / (1. + g * (g + damping));
                    const double low = i2 + g * band;
                    i1 = 2. * band - i1;
                    i2 = 2. * low - i2;
                    if (edit.voiceFilter == lab::VoiceFilter::LowPass)
                        value = low;
                    else if (edit.voiceFilter == lab::VoiceFilter::HighPass)
                        value = sample - damping * band - low;
                    else
                        value = band;
                } else {
                    history += filter * (sample - history);
                    value = history;
                }
                out[channel][n] = float(value * fade * level * vp.getGain(channel) *
                                        (1. - std::max(0., channel ? -pan : pan)));
            }
            readIndex += direction * (warp ? tempoRatio : pitch);
            if (warp) {
                extended.oldGrain += direction * pitch;
                extended.grain += direction * pitch;
                if (++extended.crossfade == hop) {
                    extended.crossfade = 0;
                    extended.oldGrain = extended.grain;
                    // Align the grain transition by waveform similarity. Both
                    // channels share the offset so the stereo image follows it.
                    double best = -2.;
                    for (int offset = -96; offset <= 96; offset += 4) {
                        double product = 0, aEnergy = 0, bEnergy = 0;
                        for (int sample = 0; sample < 64; sample += 4) {
                            const double shift = direction * pitch * sample;
                            for (int channel = 0; channel < 2; ++channel) {
                                const double a = read(channel, extended.oldGrain + shift),
                                             b = read(channel, readIndex + offset + shift);
                                product += a * b;
                                aEnergy += a * a;
                                bEnergy += b * b;
                            }
                        }
                        const double score = product / std::sqrt(std::max(1e-18, aEnergy * bEnergy)) -
                                             .0003 * std::abs(offset);
                        if (score > best) {
                            best = score;
                            extended.grain = readIndex + offset;
                        }
                    }
                }
            }
        }
    }
};

class PadPlayback : public SampleVoice {
    struct MelodyVoice : SampleVoice {
        const AudioFile<float>* source = nullptr;
        std::shared_ptr<const AudioFile<float>> sharedSource;
        uint64_t token = 0, age = 0;
        int pitch = 0, gate = 0, ratchets = 0, startOffset = 0;
        double velocity = 1., interval = 0., untilRatchet = 0.;
        bool reverse = false, extendedPitch = false, waiting = false, rendered = false,
             releasePending = false, region = false;
        void prepare() { AudioPlayback::prepareToPlay(lab::Rate, lab::Block); }
        void start() {
            waiting = false;
            borrowFile(source);
            trigger(pitch, velocity, reverse, extendedPitch, false, std::exchange(startOffset, 0));
        }
        void clear() {
            stop();
            borrowFile(nullptr);
            source = nullptr;
            sharedSource.reset();
            token = 0;
            gate = ratchets = startOffset = 0;
            waiting = rendered = releasePending = region = false;
        }
    };

public:
    static constexpr int transitionFadeFrames = 96;
    std::unique_ptr<PadEffects> effects = std::make_unique<PadEffects>(edit);
    void trigger(double transpose = 0, double velocity = 1., bool reverse = false, bool extendedPitch = false,
                 bool loop = false, int delay = 0) {
        SampleVoice::trigger(transpose, velocity, reverse, extendedPitch, loop, delay);
        tail = effects->tailBlocks();
    }
    void release() {
        SampleVoice::release();
        if (edit.release <= 0)
            tail = effects->tailBlocks();
    }
    void stopMelody() {
        for (auto& voice : voices)
            voice.clear();
    }
    void stopRegions() {
        for (auto& voice : voices)
            if (voice.region)
                voice.clear();
    }
    void pauseRegions(bool paused) { regionsPaused = paused; }
    void stop() override {
        SampleVoice::stop();
        stopMelody();
        tail = 0;
        melodyTail = false;
        fadeDelay = fadeRemaining = 0;
    }
    void resetMix() {
        stop();
        gain = edit.gain;
    }
    void fadeIn(int delay, bool overlap) {
        fadeDelay = delay;
        fadeRemaining = overlap ? transitionFadeFrames : 0;
    }
    bool renderTransition(AudIO::Buffer<float>& buffer) {
        if (!isPlaying() && tail == 0)
            return false;
        const auto targets = std::exchange(sendBuffers, {});
        process(buffer);
        sendBuffers = targets;
        return meterPeak > 0;
    }
    void setTrackMix(double level, double pan) {
        trackLevel = std::clamp(level, 0., 1.);
        trackPan = std::clamp(pan, -1., 1.);
    }
    void setSendTargets(const std::array<AudIO::Buffer<float>*, lab::SendBuses>& buffers,
                        const std::array<double, lab::SendBuses>& levels) {
        sendBuffers = buffers;
        sendLevels = levels;
    }
    float outputPeak() const { return meterPeak; }
    bool isPlaying() const {
        return SampleVoice::isPlaying() ||
               std::any_of(voices.begin(), voices.end(), [](const auto& voice) { return voice.isPlaying(); });
    }
    bool isLoopPlaying() const { return isLooping() && SampleVoice::isPlaying(); }
    double progress() const {
        if (SampleVoice::isPlaying())
            return SampleVoice::progress();
        for (const auto& voice : voices)
            if (voice.isPlaying())
                return voice.progress();
        return SampleVoice::progress();
    }
    void triggerMelody(const AudioFile<float>* source, int pitch, double velocity, bool reverse,
                       uint64_t token, const lab::StepEvent& event, double interval, bool extendedPitch,
                       const lab::AudioRegion* region = nullptr, int delay = 0,
                       std::shared_ptr<const AudioFile<float>> ownedSource = {}) {
        auto voice = std::find_if(voices.begin(), voices.end(), [&](const auto& candidate) {
            return !region && !candidate.region && candidate.source && !token && !candidate.token &&
                   candidate.pitch == pitch;
        });
        if (voice == voices.end())
            voice = std::find_if(voices.begin(), voices.end(),
                                 [](const auto& candidate) { return !candidate.source; });
        if (voice == voices.end())
            voice = std::min_element(voices.begin(), voices.end(),
                                     [](const auto& a, const auto& b) { return a.age < b.age; });
        voice->clear();
        voice->source = source;
        voice->token = token;
        voice->age = ++voiceAge;
        voice->sharedSource = std::move(ownedSource);
        voice->edit = edit;
        voice->projectTempo = projectTempo;
        voice->pitch = pitch;
        voice->velocity = velocity;
        voice->reverse = reverse;
        voice->extendedPitch = extendedPitch;
        voice->gate = token ? 0 : event.length;
        voice->ratchets = token ? 0 : event.ratchet - 1;
        voice->interval = voice->untilRatchet = interval;
        voice->startOffset = delay;
        voice->waiting = token && edit.samplePlay == lab::SamplePlayType::NoteOff;
        if (region) {
            voice->region = true;
            voice->edit.start += region->offset * (edit.end - edit.start);
            voice->edit.loopSync = false;
            voice->edit.release = .018;
            voice->velocity = region->level;
        }
        if (!voice->waiting)
            voice->start();
    }
    void releaseMelody(uint64_t token) {
        for (auto& voice : voices) {
            if (voice.token != token)
                continue;
            voice.token = 0;
            if (voice.waiting)
                voice.start();
            else if (voice.edit.samplePlay == lab::SamplePlayType::NoteOn) {
                if (voice.rendered)
                    voice.release();
                else
                    voice.releasePending = true;
            }
            return;
        }
    }
    void advanceMelodyGates() {
        for (auto& voice : voices)
            if (voice.gate > 0 && --voice.gate == 0 &&
                (voice.region || voice.edit.samplePlay == lab::SamplePlayType::NoteOn))
                voice.release();
    }

protected:
    void prepareToPlay(uint32_t rate, uint32_t block) override {
        SampleVoice::prepareToPlay(rate, block);
        for (auto& voice : voices)
            voice.prepare();
    }
    void process(AudIO::Buffer<float>& buffer) override {
        float* out[2] = {buffer.getOutputBuffer(0), buffer.getOutputBuffer(1)};
        bool sounded = renderDry(out);
        const bool drumSounded = sounded;
        float* scratchChannels[2] = {scratch[0].data(), scratch[1].data()};
        bool mixedMelody = false;
        for (auto& voice : voices) {
            if (!voice.source || voice.waiting || (voice.region && regionsPaused))
                continue;
            voice.projectTempo = projectTempo;
            if (voice.rendered && voice.ratchets > 0) {
                voice.untilRatchet -= lab::Block;
                while (voice.ratchets > 0 && voice.untilRatchet <= 0) {
                    voice.start();
                    --voice.ratchets;
                    voice.untilRatchet += voice.interval;
                }
            }
            if (voice.renderDry(scratchChannels)) {
                if (!mixedMelody) {
                    buffer.applyGain(float(velocityGain));
                    mixedMelody = true;
                }
                for (int c = 0; c < 2; ++c) {
                    const float* dry = scratchChannels[c];
                    for (int n = 0; n < lab::Block; ++n)
                        out[c][n] += float(dry[n] * voice.velocityGain);
                }
                sounded = true;
            }
            voice.rendered = true;
            if (voice.releasePending) {
                voice.release();
                voice.releasePending = false;
            }
            if (!voice.isPlaying() && !voice.ratchets)
                voice.clear();
        }
        if (mixedMelody)
            melodyTail = true;
        else if (drumSounded)
            melodyTail = false;
        if (sounded)
            tail = effects->tailBlocks();
        else if (tail > 0)
            --tail;
        if (tail > 0)
            effects->render(buffer);
        const double left = trackLevel * (trackPan > 0 ? 1. - trackPan : 1.);
        const double right = trackLevel * (trackPan < 0 ? 1. + trackPan : 1.);
        const double velocity = melodyTail ? 1. : velocityGain;
        const int fadeFrames = std::min(lab::Block, fadeDelay + fadeRemaining);
        meterPeak = 0;
        for (int n = 0; n < lab::Block; ++n) {
            gain += (edit.gain - gain) * .004;
            out[0][n] = (tail > 0 || sounded) ? float(out[0][n] * gain * velocity * left) : 0.f;
            out[1][n] = (tail > 0 || sounded) ? float(out[1][n] * gain * velocity * right) : 0.f;
            if (n < fadeFrames) {
                float fade;
                if (fadeDelay > 0) {
                    --fadeDelay;
                    fade = 0.f;
                } else
                    fade = 1.f - float(fadeRemaining--) / transitionFadeFrames;
                out[0][n] *= fade;
                out[1][n] *= fade;
            }
            meterPeak = std::max(meterPeak, std::max(std::abs(out[0][n]), std::abs(out[1][n])));
        }
        for (int bus = 0; bus < lab::SendBuses; ++bus) {
            if (!sendBuffers[bus] || sendLevels[bus] == 0 || meterPeak == 0)
                continue;
            const float amount = float(sendLevels[bus]);
            for (int channel = 0; channel < 2; ++channel) {
                auto* destination = sendBuffers[bus]->getOutputBuffer(channel);
                for (int n = 0; n < lab::Block; ++n)
                    destination[n] += out[channel][n] * amount;
            }
        }
    }

private:
    std::array<MelodyVoice, lab::MelodyPolyphony> voices;
    std::array<std::array<float, lab::Block>, 2> scratch;
    uint64_t voiceAge = 0;
    double gain = 1., trackLevel = 1., trackPan = 0.;
    float meterPeak = 0;
    int tail = 0;
    int fadeDelay = 0, fadeRemaining = 0;
    bool melodyTail = false;
    bool regionsPaused = false;
    std::array<AudIO::Buffer<float>*, lab::SendBuses> sendBuffers{};
    std::array<double, lab::SendBuses> sendLevels{};
};
