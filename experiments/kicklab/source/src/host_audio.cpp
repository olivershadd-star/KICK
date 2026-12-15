// SPDX-License-Identifier: AGPL-3.0-or-later
#include "host_audio.hpp"
#include <cmath>

namespace lab {
void HostAudio::prepare(double sampleRate) {
    if (!std::isfinite(sampleRate) || sampleRate < 8000. || sampleRate > 384000.)
        sampleRate = Rate;
    ratio = Rate / sampleRate;
    latencyFrames = int(std::ceil((Block + (ratio == 1. ? 0 : Taps / 2)) / ratio));
    const double cutoff = std::min(1., 1. / ratio);
    constexpr double pi = 3.141592653589793;
    for (int phase = 0; phase < Phases; ++phase) {
        const double fraction = double(phase) / Phases;
        double total = 0.;
        for (int tap = 0; tap < Taps; ++tap) {
            const double distance = tap - (Taps / 2 - 1) - fraction;
            const double angle = pi * distance * cutoff;
            const double sinc = std::abs(angle) < 1e-10 ? cutoff : cutoff * std::sin(angle) / angle;
            const double window = .5 + .5 * std::cos(pi * distance / (Taps / 2));
            filter[phase][tap] = float(sinc * window);
            total += filter[phase][tap];
        }
        for (auto& coefficient : filter[phase])
            coefficient /= float(total);
    }
    reset();
}

void HostAudio::reset() {
    for (const auto& channel : held)
        for (const auto& note : channel)
            engine.releaseHostedNote(note);
    held = {};
    engine.followHost(0., false, 0., false);
    engine.stop();
    std::array<uint32_t, 1024> discard{};
    engine.readMidiOutput(discard.data(), int(discard.size()));
    ring.fill(0.f);
    clocks.clear();
    notes.clear();
    volumes.clear();
    output.clear();
    hostFrame = nextEngineFrame = outputStart = 0;
    previous = {};
    previousFrames = 0;
    hasClock = false;
}

int64_t HostAudio::engineBoundary(int offset) const {
    const double frame = (hostFrame + int64_t(std::max(0, offset))) * ratio;
    return std::max(nextEngineFrame, int64_t(std::ceil(frame / Block - 1e-9)) * Block);
}

void HostAudio::clock(HostClock next, int frames, bool follow) {
    const bool valid = follow && std::isfinite(next.tempo) && next.tempo > 0.;
    const bool jump =
        valid && next.playing &&
        (!hasClock || !previous.playing || next.projectSamples - previous.projectSamples != previousFrames);
    if (valid && (!hasClock || jump || next.tempo != previous.tempo || next.playing != previous.playing)) {
        if (!next.hasQuarterNotes || !std::isfinite(next.quarterNotes))
            next.quarterNotes = double(next.projectSamples) * ratio * next.tempo / (Rate * 60.);
        // At starts and jumps the first engine block begins at the host's
        // requested position. Subsequent blocks run from the same clock.
        clocks.push({engineBoundary(0), next, jump});
    } else if (!valid && hasClock)
        clocks.push({engineBoundary(0), {}, false});
    hasClock = valid;
    previous = next;
    previousFrames = frames;
}

void HostAudio::note(int channel, int pitch, int velocity, int offset) {
    if (channel < 0 || channel >= 16 || pitch < 0 || pitch > 127)
        return;
    notes.push({engineBoundary(offset), channel, pitch, std::clamp(velocity, 0, 127)});
}

void HostAudio::volume(double value, int offset) {
    if (std::isfinite(value))
        volumes.push({engineBoundary(offset), std::clamp(value, 0., 1.)});
}

void HostAudio::renderBlock() {
    while (!clocks.empty() && clocks.front().frame <= nextEngineFrame) {
        const auto point = clocks.front();
        clocks.pop();
        if (point.jump)
            held = {};
        engine.followHost(point.value.tempo, point.value.playing, point.value.quarterNotes, point.jump);
    }
    while (!volumes.empty() && volumes.front().frame <= nextEngineFrame) {
        engine.setVolume(volumes.front().value);
        volumes.pop();
    }
    while (!notes.empty() && notes.front().frame <= nextEngineFrame) {
        const auto event = notes.front();
        notes.pop();
        auto& current = held[event.channel][event.pitch];
        engine.releaseHostedNote(current);
        current = event.velocity ? engine.pressHostedNote(event.pitch, event.velocity) : HostedNote{};
    }
    engine.render(ring.data() + 2 * (nextEngineFrame % RingFrames));
    std::array<uint32_t, 1024> messages{};
    const int count = engine.readMidiOutput(messages.data(), int(messages.size()));
    const auto when = int64_t(std::ceil(nextEngineFrame / ratio - 1e-9)) + latencyFrames;
    for (int i = 0; i < count; ++i)
        output.push({when, messages[i]});
    nextEngineFrame += Block;
}

float HostAudio::source(int64_t index, int channel) const {
    return index < 0 ? 0.f : ring[2 * (index % RingFrames) + channel];
}

void HostAudio::process(float* left, float* right, int frames) {
    outputStart = hostFrame;
    for (int index = 0; index < frames; ++index, ++hostFrame) {
        float l = 0.f, r = 0.f;
        if (hostFrame >= latencyFrames) {
            const double position = (hostFrame - latencyFrames) * ratio;
            const auto frame = int64_t(position);
            const int lookAhead = ratio == 1. ? 0 : Taps / 2;
            while (nextEngineFrame <= frame + lookAhead)
                renderBlock();
            if (ratio == 1.) {
                l = source(frame, 0);
                r = source(frame, 1);
            } else {
                const int phase = std::min(Phases - 1, int((position - frame) * Phases));
                for (int tap = 0; tap < Taps; ++tap) {
                    const auto from = frame - (Taps / 2 - 1) + tap;
                    l += filter[phase][tap] * source(from, 0);
                    r += filter[phase][tap] * source(from, 1);
                }
            }
        }
        if (left)
            left[index] = std::clamp(l, -1.f, 1.f);
        if (right)
            right[index] = std::clamp(r, -1.f, 1.f);
    }
}

int HostAudio::readMidiOutput(int& offset, uint32_t& message) {
    if (output.empty() || output.front().frame >= hostFrame)
        return 0;
    offset = int(std::max<int64_t>(0, output.front().frame - outputStart));
    message = output.front().message;
    output.pop();
    return 1;
}
} // namespace lab
