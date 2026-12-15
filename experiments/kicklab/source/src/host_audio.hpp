// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "engine.hpp"

namespace lab {

struct HostClock {
    double tempo = 0, quarterNotes = 0;
    int64_t projectSamples = 0;
    bool playing = false, hasQuarterNotes = false;
};

// Converts arbitrary host blocks and sample rates to the engine's fixed
// stereo blocks. MIDI and transport changes take effect at engine boundaries.
class HostAudio {
public:
    explicit HostAudio(Engine& source) : engine(source) {}
    void prepare(double sampleRate);
    void reset();
    int latency() const { return latencyFrames; }
    void clock(HostClock next, int frames, bool follow);
    void note(int channel, int pitch, int velocity, int offset);
    void volume(double value, int offset);
    void process(float* left, float* right, int frames);
    int readMidiOutput(int& offset, uint32_t& message);

private:
    template <class T, size_t Capacity> class Queue {
    public:
        void clear() { first = used = 0; }
        bool empty() const { return used == 0; }
        const T& front() const { return items[first]; }
        void pop() {
            first = (first + 1) % Capacity;
            --used;
        }
        void push(T item) {
            if (used < Capacity) {
                items[(first + used) % Capacity] = item;
                ++used;
            }
        }

    private:
        std::array<T, Capacity> items{};
        size_t first = 0, used = 0;
    };
    struct ClockChange {
        int64_t frame;
        HostClock value;
        bool jump;
    };
    struct MidiNote {
        int64_t frame;
        int channel, pitch, velocity;
    };
    struct Volume {
        int64_t frame;
        double value;
    };
    struct MidiOut {
        int64_t frame;
        uint32_t message;
    };
    static constexpr int Taps = 16, Phases = 128, RingFrames = 4 * Block;
    Engine& engine;
    std::array<std::array<float, Taps>, Phases> filter{};
    std::array<float, RingFrames * 2> ring{};
    Queue<ClockChange, 256> clocks;
    Queue<MidiNote, 4096> notes;
    Queue<Volume, 512> volumes;
    Queue<MidiOut, 4096> output;
    std::array<std::array<HostedNote, 128>, 16> held{};
    HostClock previous{};
    double ratio = 1.;
    int latencyFrames = Block, previousFrames = 0;
    int64_t hostFrame = 0, nextEngineFrame = 0, outputStart = 0;
    bool hasClock = false;
    int64_t engineBoundary(int offset) const;
    void renderBlock();
    float source(int64_t index, int channel) const;
};

} // namespace lab
