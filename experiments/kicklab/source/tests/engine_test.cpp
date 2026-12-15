// SPDX-License-Identifier: AGPL-3.0-or-later
#include "engine.hpp"
#include "host_audio.hpp"
#include <sstream>
#include "sample_library.hpp"
#include "audio_queue.hpp"
#include "control_surface.hpp"
#include <algorithm>
#include <thread>
#include <atomic>
#include <fstream>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <vector>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iterator>
using namespace lab;
void check(bool b, const char* m) {
    if (!b)
        throw std::runtime_error(m);
}
void wav(const std::string& file, int rate, int channels, int frames, double frequency = 440,
         double amplitude = 8000) {
    std::ofstream f(std::filesystem::u8path(file), std::ios::binary);
    auto u16 = [&](unsigned n) {
        char b[2] = {char(n), char(n >> 8)};
        f.write(b, 2);
    };
    auto u32 = [&](unsigned n) {
        u16(n);
        u16(n >> 16);
    };
    f.write("RIFF", 4);
    u32(36 + frames * channels * 2);
    f.write("WAVEfmt ", 8);
    u32(16);
    u16(1);
    u16(channels);
    u32(rate);
    u32(rate * channels * 2);
    u16(channels * 2);
    u16(16);
    f.write("data", 4);
    u32(frames * channels * 2);
    for (int n = 0; n < frames; ++n)
        for (int c = 0; c < channels; ++c)
            u16(static_cast<uint16_t>(
                int16_t(amplitude * std::sin(2 * 3.141592653589793 * frequency * n / rate))));
}
void rampWav(const std::string& file, int frames) {
    std::ofstream f(std::filesystem::u8path(file), std::ios::binary);
    auto u16 = [&](unsigned n) {
        char b[2] = {char(n), char(n >> 8)};
        f.write(b, 2);
    };
    auto u32 = [&](unsigned n) {
        u16(n);
        u16(n >> 16);
    };
    f.write("RIFF", 4);
    u32(36 + frames * 2);
    f.write("WAVEfmt ", 8);
    u32(16);
    u16(1);
    u16(1);
    u32(48000);
    u32(96000);
    u16(2);
    u16(16);
    f.write("data", 4);
    u32(frames * 2);
    for (int n = 0; n < frames; ++n)
        u16(static_cast<uint16_t>(int16_t(100 + 29000. * n / std::max(1, frames - 1))));
}
void extensibleWav(const std::string& file, int rate, int channels, int frames) {
    std::ofstream f(std::filesystem::u8path(file), std::ios::binary);
    auto u16 = [&](unsigned n) {
        char b[2] = {char(n), char(n >> 8)};
        f.write(b, 2);
    };
    auto u32 = [&](unsigned n) {
        u16(n);
        u16(n >> 16);
    };
    const unsigned bytes = frames * channels * 2;
    f.write("RIFF", 4);
    u32(60 + bytes);
    f.write("WAVEfmt ", 8);
    u32(40);
    u16(0xfffe);
    u16(channels);
    u32(rate);
    u32(rate * channels * 2);
    u16(channels * 2);
    u16(16);
    u16(22);
    u16(16);
    u32(channels == 1 ? 4 : 3);
    u32(1);
    const char tail[12] = {0, 0, 16, 0, char(128), 0, 0, char(170), 0, 56, char(155), 113};
    f.write(tail, 12);
    f.write("data", 4);
    u32(bytes);
    for (int n = 0; n < frames; ++n)
        for (int c = 0; c < channels; ++c)
            u16(static_cast<uint16_t>(int16_t(8000 * std::sin(2 * 3.141592653589793 * 220 * n / rate))));
}
void testSampleImport(const std::filesystem::path& dir) {
    const auto folder = dir / "XloopsX" / "Pack 140 BPM" / "20261128123456";
    std::filesystem::create_directories(folder);
    const auto changeRiffSize = [](const std::string& file, uint32_t size) {
        std::fstream stream(std::filesystem::u8path(file), std::ios::binary | std::ios::in | std::ios::out);
        stream.seekp(4);
        const unsigned char bytes[] = {
            static_cast<unsigned char>(size), static_cast<unsigned char>(size >> 8),
            static_cast<unsigned char>(size >> 16), static_cast<unsigned char>(size >> 24)};
        stream.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
        check(bool(stream), "could not modify WAV fixture");
    };

    Engine engine;
    std::string error;
    const auto loop = (folder / "Groove_20261129123456_130BPM.wav").u8string();
    wav(loop, Rate, 1, 4800);
    check(engine.load(0, loop, error), error.c_str());
    check(engine.snapshot().edits[0].loopSync && engine.snapshot().edits[0].sourceBpm == 130,
          "nested loop did not use its filename BPM after a long numeric ID");
    const auto unnamedLoop = (folder / "Groove.wav").u8string();
    wav(unnamedLoop, Rate, 1, Rate * 2);
    check(engine.load(0, unnamedLoop, error), error.c_str());
    check(engine.snapshot().edits[0].loopSync && engine.snapshot().edits[0].sourceBpm == 120,
          "XloopsX must enable Loop Sync without interpreting a pack name as BPM");

    const auto extra = (dir / "extra-bytes.wav").u8string();
    wav(extra, Rate, 1, 4800);
    {
        std::ofstream stream(std::filesystem::u8path(extra), std::ios::binary | std::ios::app);
        stream.write("trailing-metadata", 17);
        check(bool(stream), "could not append WAV fixture bytes");
    }
    check(engine.load(2, extra, error), error.c_str());
    for (const auto size : {0u, 0xffffffffu}) {
        const auto placeholder = (dir / ("riff-" + std::to_string(size) + ".wav")).u8string();
        wav(placeholder, Rate, 1, 4800);
        changeRiffSize(placeholder, size);
        check(engine.preview(placeholder, error), error.c_str());
        check(engine.load(2, placeholder, error), error.c_str());
    }
    engine.stopPreview();

    auto edit = engine.snapshot().edits[2];
    edit.gain = .35;
    edit.semitones = -4;
    edit.start = .1;
    edit.color = 9;
    edit.inserts[1] = defaultInsertState(InsertEffect::PurestDrive);
    engine.setEdit(2, edit);
    const auto before = engine.snapshot();
    const auto truncated = (dir / "truncated-fixture.wav").u8string();
    wav(truncated, Rate, 1, 4800);
    changeRiffSize(truncated, 0xffffffffu);
    std::filesystem::resize_file(std::filesystem::u8path(truncated), 100);
    check(!engine.load(2, truncated, error), "truncated data was accepted despite placeholder RIFF size");
    const auto cutRiff = (dir / "cut-riff.wav").u8string();
    wav(cutRiff, Rate, 1, 4800);
    changeRiffSize(cutRiff, 100);
    check(!engine.load(2, cutRiff, error), "audio outside the declared RIFF body was accepted");
    check(!engine.load(2, (dir / "missing-fixture.wav").u8string(), error), "missing WAV was accepted");
    const auto after = engine.snapshot();
    check(after.paths[2] == before.paths[2] && after.layers[2][0].path == before.layers[2][0].path &&
              after.edits[2].gain == edit.gain && after.edits[2].semitones == edit.semitones &&
              after.edits[2].start == edit.start && after.edits[2].color == edit.color &&
              after.edits[2].inserts[1].effect == edit.inserts[1].effect,
          "rejected WAV changed the destination pad");
    float block[Block * 2];
    engine.trigger(2);
    engine.render(block);
    check(engine.snapshot().active[2], "the previous sample stopped being playable after a rejected import");
    check(engine.load(2, extra, error), error.c_str());
    const auto reset = engine.snapshot();
    const PadEdit defaults;
    check(reset.edits[2].gain == defaults.gain && reset.edits[2].color == edit.color &&
              reset.edits[2].inserts[1].effect == defaults.inserts[1].effect &&
              reset.edits[2].inserts[1].bypass == defaults.inserts[1].bypass,
          "successful direct import did not reset settings and keep pad color");
}
void testSampleEditor(const std::filesystem::path& dir) {
    const auto library = dir / "samples";
    const auto edits = library / "Editions";
    std::filesystem::create_directories(library);
    const auto original = (library / "editor-ramp.wav").u8string();
    rampWav(original, 400);
    const auto readBytes = [](const std::string& path) {
        std::ifstream stream(std::filesystem::u8path(path), std::ios::binary);
        check(bool(stream), "could not read sample editor fixture");
        return std::vector<unsigned char>(std::istreambuf_iterator<char>(stream), {});
    };
    const auto wavSample = [](const std::vector<unsigned char>& bytes, int frame, int channel = 0) {
        const size_t offset = 56 + size_t(frame) * 8 + size_t(channel) * 4;
        check(offset + 4 <= bytes.size(), "edited sample is shorter than expected");
        uint32_t bits = 0;
        for (unsigned i = 0; i < 4; ++i)
            bits |= uint32_t(bytes[offset + i]) << (i * 8);
        float value;
        std::memcpy(&value, &bits, 4);
        return value;
    };
    const auto expected = [](int frame) {
        return (100 + 29000. * frame / 399.) / 32768.;
    };
    const auto originalBytes = readBytes(original);
    Engine engine;
    std::string error;
    constexpr int pad = 3;
    check(engine.load(pad, original, error), error.c_str());
    const auto layer = (library / "secondary.wav").u8string();
    wav(layer, Rate, 1, 400);
    check(engine.loadLayer(pad, 1, layer, error), error.c_str());
    engine.setLayerVelocityRange(pad, 0, 1, 63);
    engine.setLayerVelocityRange(pad, 1, 64, 127);
    auto edit = engine.snapshot().edits[pad];
    edit.start = .25;
    edit.end = .75;
    edit.gain = .6;
    edit.semitones = -3;
    edit.loopSync = true;
    edit.sourceBpm = 125;
    edit.inserts[2] = defaultInsertState(InsertEffect::Chorus);
    engine.setEdit(pad, edit);
    engine.toggle(pad, 0);
    engine.setStepEvent(pad, 0, StepEvent{50, 100, 1, 1});

    check(engine.editSample(pad, SampleEditAction::KeepRegion, edits.u8string(), error), error.c_str());
    const auto trimmed = engine.snapshot();
    const auto trimBytes = readBytes(trimmed.paths[pad]);
    check(trimmed.paths[pad] != original && trimBytes.size() == 56 + 200 * 8,
          "trim did not create a 200-frame derived WAV");
    check(std::abs(wavSample(trimBytes, 0) - expected(100)) < .001 &&
              std::abs(wavSample(trimBytes, 199, 1) - expected(299)) < .001,
          "trim WAV does not match the playback markers");
    check(trimmed.edits[pad].start == 0 && trimmed.edits[pad].end == 1 &&
              trimmed.edits[pad].gain == edit.gain && trimmed.edits[pad].semitones == edit.semitones &&
              trimmed.edits[pad].loopSync && trimmed.edits[pad].sourceBpm == 125 &&
              trimmed.edits[pad].inserts[2].effect == InsertEffect::Chorus && trimmed.pattern[pad][0] &&
              trimmed.layers[pad][1].path == layer && trimmed.layers[pad][1].velocityStart == 64,
          "trim changed unrelated pad settings, a layer, or the pattern");
    check(engine.canUndoSampleEdit(pad) && !engine.canUndoSampleEdit(0),
          "undo is not specific to the edited pad");
    check(!engine.editSample(pad, SampleEditAction::Reverse, original, error),
          "editor accepted a file as output directory");
    check(engine.canUndoSampleEdit(pad) && engine.snapshot().paths[pad] == trimmed.paths[pad],
          "failed write changed the pad or discarded undo");

    engine.setPadLevel(pad, .43);
    check(engine.undoSampleEdit(pad, error), error.c_str());
    const auto restored = engine.snapshot();
    check(restored.paths[pad] == original && restored.edits[pad].start == .25 &&
              restored.edits[pad].end == .75 && restored.edits[pad].gain == .43 &&
              !engine.canUndoSampleEdit(pad),
          "undo did not restore the previous WAV and markers while keeping the current mixer");
    check(engine.editSample(pad, SampleEditAction::KeepRegion, edits.u8string(), error), error.c_str());
    check(engine.snapshot().paths[pad] != trimmed.paths[pad] && readBytes(trimmed.paths[pad]) == trimBytes,
          "a second edit overwrote an existing WAV");
    check(engine.undoSampleEdit(pad, error), error.c_str());

    check(engine.editSample(pad, SampleEditAction::Reverse, edits.u8string(), error), error.c_str());
    const auto reversed = readBytes(engine.snapshot().paths[pad]);
    check(std::abs(wavSample(reversed, 99) - expected(99)) < .001 &&
              std::abs(wavSample(reversed, 100) - expected(299)) < .001 &&
              std::abs(wavSample(reversed, 299) - expected(100)) < .001 &&
              std::abs(wavSample(reversed, 300) - expected(300)) < .001,
          "reverse did not stay inside the selection");
    check(engine.undoSampleEdit(pad, error), error.c_str());
    check(engine.editSample(pad, SampleEditAction::FadeIn, edits.u8string(), error), error.c_str());
    const auto fadeIn = readBytes(engine.snapshot().paths[pad]);
    check(wavSample(fadeIn, 100) == 0 && std::abs(wavSample(fadeIn, 299) - expected(299)) < .001 &&
              std::abs(wavSample(fadeIn, 150) - expected(150) * 50. / 199.) < .001,
          "fade in did not ramp from silence to the original level");
    check(engine.undoSampleEdit(pad, error), error.c_str());
    check(engine.editSample(pad, SampleEditAction::FadeOut, edits.u8string(), error), error.c_str());
    const auto finalPath = engine.snapshot().paths[pad];
    const auto fadeOut = readBytes(finalPath);
    check(std::abs(wavSample(fadeOut, 100) - expected(100)) < .001 && wavSample(fadeOut, 299, 1) == 0 &&
              std::abs(wavSample(fadeOut, 300) - expected(300)) < .001,
          "fade out did not reach silence at the selection end");
    check(engine.undoSampleEdit(pad, error), error.c_str());
    check(engine.editSample(pad, SampleEditAction::Normalize, edits.u8string(), error), error.c_str());
    const auto normalized = readBytes(engine.snapshot().paths[pad]);
    check(std::abs(wavSample(normalized, 299) - .99) < .001 &&
              std::abs(wavSample(normalized, 300) - expected(300)) < .001,
          "normalization escaped the selection");
    check(engine.undoSampleEdit(pad, error), error.c_str());
    check(engine.editSample(pad, SampleEditAction::Silence, edits.u8string(), error), error.c_str());
    const auto silenced = readBytes(engine.snapshot().paths[pad]);
    check(wavSample(silenced, 150) == 0 && std::abs(wavSample(silenced, 99) - expected(99)) < .001,
          "silence altered audio outside the markers");
    check(engine.undoSampleEdit(pad, error), error.c_str());
    check(engine.editSample(pad, SampleEditAction::DeleteRegion, edits.u8string(), error), error.c_str());
    const auto deleted = readBytes(engine.snapshot().paths[pad]);
    check(deleted.size() == 56 + 200 * 8 && std::abs(wavSample(deleted, 100) - expected(300)) < .001,
          "delete removed the wrong frames");
    check(engine.undoSampleEdit(pad, error), error.c_str());
    check(engine.load(pad, finalPath, error, true), error.c_str());
    check(readBytes(original) == originalBytes, "sample editor modified the source WAV");
    const auto kit = (dir / "editor.kickkit").u8string();
    check(engine.saveKit(kit, library.u8string(), error), error.c_str());
    check(engine.load(pad, original, error) && !engine.canUndoSampleEdit(pad),
          "new import retained stale undo");
    check(engine.openKit(kit, library.u8string(), error), error.c_str());
    const auto reopened = engine.snapshot();
    check(std::filesystem::u8path(reopened.paths[pad]) == std::filesystem::u8path(finalPath) &&
              reopened.pattern[pad][0] && !engine.canUndoSampleEdit(pad),
          "kit did not restore the edited sample without disturbing the pattern");
    float block[Block * 2];
    engine.setPlaying(true);
    engine.render(block);
    check(engine.snapshot().active[pad] ||
              std::any_of(block, block + Block * 2, [](float sample) { return std::abs(sample) > 1e-6f; }),
          "pattern could not play its edited sample after reopening the kit");
}

void testTempoAndStretch(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto dir = directory / "tempo";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto source = (dir / "Tone_120BPM.wav").u8string();
    wav(source, Rate, 2, Rate, 440, 12000);
    check(engine.load(0, source, error), error.c_str());
    check(engine.splitSampleRegion(0, SampleSplitMode::Beat, 8, (dir / "eighths").u8string(), error) == 4,
          "source-tempo slice count is incorrect");
    for (const auto& item : std::filesystem::directory_iterator(dir / "eighths"))
        check(std::filesystem::file_size(item) == 56 + (Rate / 4) * 8,
              "source-tempo slice size is incorrect");
    std::vector<int16_t> hits(Rate);
    for (int frame : {0, Rate / 4, Rate / 2})
        std::fill_n(hits.begin() + frame, 100, 20000);
    const auto attacks = engine.saveInputCapture(hits, 1, dir.u8string(), error);
    check(!attacks.empty() && engine.load(1, attacks, error), error.c_str());
    check(engine.splitSampleRegion(1, SampleSplitMode::Threshold, 24, (dir / "attacks").u8string(), error) ==
              3,
          "attack detection missed or invented a transient");

    engine.setLocalTempoEnabled(true);
    engine.setPlaybackTempo(90);
    check(engine.editSample(0, SampleEditAction::StretchToTempo, (dir / "edits").u8string(), error),
          error.c_str());
    const auto stretched = engine.snapshot().paths[0];
    check(engine.snapshot().edits[0].sourceBpm == 90, "stretched sample kept the old BPM");
    std::ifstream pcm(std::filesystem::u8path(stretched), std::ios::binary);
    pcm.seekg(56);
    std::array<float, 2> frame{};
    float previous = 0;
    int crossings = 0, count = 0;
    while (pcm.read(reinterpret_cast<char*>(frame.data()), sizeof(frame))) {
        check(std::abs(frame[0] - frame[1]) < .000001, "stretch shifted phase between channels");
        if (previous < 0 && frame[0] >= 0)
            ++crossings;
        previous = frame[0];
        ++count;
    }
    check(count == Rate * 4 / 3, "stretched WAV duration is incorrect");
    check(std::abs(crossings * double(Rate) / count - 440) < 4, "stretch changed the pitch");
    check(engine.undoSampleEdit(0, error), error.c_str());
    check(engine.snapshot().paths[0] == source && engine.snapshot().edits[0].sourceBpm == 120,
          "undo did not restore the WAV and its BPM");
    engine.setPlaybackTempo(160);
    check(engine.editSample(0, SampleEditAction::StretchToTempo, (dir / "edits").u8string(), error),
          error.c_str());
    check(std::filesystem::file_size(std::filesystem::u8path(engine.snapshot().paths[0])) ==
              56 + (Rate * 3 / 4) * 8,
          "compressed WAV duration is incorrect");
    check(engine.undoSampleEdit(0, error), error.c_str());

    engine.setPlaybackTempo(80);
    engine.selectSequence(1);
    check(engine.snapshot().playbackTempo() == 120, "a local edit changed project tempo");
    engine.addSongStep(0, 1);
    engine.addSongStep(1, 1);
    const auto project = (dir / "tempo.kicklab").u8string();
    check(engine.save(project, error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    check(engine.snapshot().playbackTempo(0) == 80 && engine.snapshot().playbackTempo(1) == 120,
          "project did not restore local and inherited tempos");
    engine.playSong();
    std::array<float, Block * 2> output{};
    for (int elapsed = 0; elapsed + Block <= Rate * 3; elapsed += Block)
        engine.render(output.data());
    check(engine.snapshot().sequence == 0 && engine.snapshot().step == 15,
          "Song switched before the final slow beat");
    engine.render(output.data());
    check(engine.snapshot().sequence == 1 && engine.snapshot().step == 0,
          "Song did not switch at the next bar");
    engine.stop();
    const auto song = dir / "mixed-tempos.wav";
    check(engine.exportSongWav(song.u8string(), error), error.c_str());
    check(std::filesystem::file_size(song) == 44 + 5 * Rate * 6, "Song export used a single tempo");
}

void testClipProgram(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto source = (directory / "clip-source.wav").u8string();
    wav(source, Rate, 1, 4096);
    const int program = engine.createProgram("Clip test", ProgramType::Clip);
    check(program >= 0 && engine.assignProgramToSequence(0, program), "could not assign Clip program");
    check(engine.load(0, source, error) && engine.load(1, source, error), error.c_str());
    auto edit = engine.snapshot().edits[0];
    edit.samplePlay = SamplePlayType::NoteOn;
    engine.setEdit(0, edit);
    engine.setClipLaunchDivision(4);
    engine.setPlaying(true);
    std::array<float, Block * 2> output{};
    engine.render(output.data());
    engine.trigger(0);
    engine.release(0);
    for (int elapsed = Block; elapsed < Rate / 2; elapsed += Block)
        engine.render(output.data());
    check(!engine.snapshot().active[0], "Clip launched before the next beat");
    engine.render(output.data());
    check(engine.snapshot().active[0], "Clip did not launch on the beat after pad release");
    for (int frame = 0; frame < Rate / 4; frame += Block)
        engine.render(output.data());
    check(engine.snapshot().active[0], "toggle Clip stopped after one pass");
    engine.trigger(0);
    engine.release(0);
    for (int frame = 0; frame < Rate / 2; frame += Block)
        engine.render(output.data());
    check(!engine.snapshot().active[0], "second pad press did not stop the Clip");
    engine.stop();
    engine.trigger(1);
    engine.render(output.data());
    check(engine.snapshot().active[1], "Clip one-shot did not audition while stopped");
    for (int frame = Block; frame < Rate / 4; frame += Block)
        engine.render(output.data());
    check(!engine.snapshot().active[1], "one-shot Clip began looping");

    engine.setClipLaunchDivision(1);
    const auto kit = (directory / "clip.kickkit").u8string();
    const auto project = (directory / "clip.kicklab").u8string();
    check(engine.saveKit(kit, directory.u8string(), error) && engine.save(project, error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    check(engine.snapshot().program == program &&
              engine.snapshot().programs[program].type == ProgramType::Clip &&
              engine.snapshot().programs[program].clipLaunchDivision == 1,
          "project lost Clip setup");
    engine.resetProject();
    check(engine.openKit(kit, directory.u8string(), error), error.c_str());
    check(engine.snapshot().programs[0].type == ProgramType::Clip &&
              engine.snapshot().programs[0].clipLaunchDivision == 1 &&
              engine.snapshot().edits[0].samplePlay == SamplePlayType::NoteOn,
          "kit lost Clip setup");
}

void testBarTiming(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    engine.setSequenceBars(3);
    engine.toggle(0, 15);
    engine.setTimeSignature(2); // 3/4, played as twelve sixteenth notes
    engine.setBarTempo(1, 90);
    engine.setSequenceSwing(63);
    check(!engine.insertStepEvent(1, 12, false), "accepted a new event outside the meter");
    const auto project = (directory / "bar-timing.kicklab").u8string();
    check(engine.save(project, error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    {
        const auto snapshot = engine.snapshot();
        check(snapshot.sequences[0].meter().stepsPerBar() == 12 && snapshot.sequences[0].drum[0][15],
              "meter or inactive legacy events were lost on reload");
        check(snapshot.tempoAtBar(0, 0) == 120 && snapshot.tempoAtBar(0, 2) == 90,
              "tempo marker did not carry over to the following bar");
    }
    engine.setPlaying(true);
    std::array<float, Block * 2> output{};
    for (int frames = 0; frames < Rate * 3 / 2; frames += Block)
        engine.render(output.data());
    {
        const auto snapshot = engine.snapshot();
        check(snapshot.playBar == 0 && snapshot.step == 11, "3/4 did not end after step twelve");
    }
    engine.render(output.data());
    check(engine.snapshot().playBar == 1 && engine.snapshot().step == 0, "tempo marker started off the bar");
    engine.stop();
    const auto wav = directory / "bar-timing.wav";
    check(engine.exportCurrentPatternWav(wav.u8string(), error), error.c_str());
    check(std::filesystem::file_size(wav) == 44 + (Rate * 11 / 2) * 6,
          "mixed bar timing exported at the wrong length");
    check(engine.armLoopCapture(2, false, error), error.c_str());
    check(engine.loopCaptureInfo().total == Rate * 7 / 2, "Looper did not use both bars' tempos");
    engine.cancelLoopCapture();
}

void testMidiProgram(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const int program = engine.createProgram("External MIDI", ProgramType::Midi);
    check(program >= 0 && engine.assignProgramToSequence(0, program), "failed to assign MIDI program");
    engine.setMidiProgram(5, 48);
    std::array<uint32_t, 32> midi{};
    const auto on = [](int note, int velocity) {
        return uint32_t(0x94 | (note << 8) | (velocity << 16));
    };
    const auto off = [](int note) {
        return uint32_t(0x84 | (note << 8));
    };
    engine.triggerVelocity(2, 0, 85);
    engine.release(2);
    check(engine.readMidiOutput(midi.data(), int(midi.size())) == 2 && midi[0] == on(50, 85) &&
              midi[1] == off(50),
          "MIDI pads lost channel, note, velocity, or release");
    const auto held = engine.pressMelody(0, 64, 60, 90, 16, false);
    engine.releaseMelody(held);
    check(engine.readMidiOutput(midi.data(), int(midi.size())) == 2 && midi[0] == on(64, 90) &&
              midi[1] == off(64),
          "melodic route lost note release");
    engine.toggle(0, 0);
    StepEvent event;
    event.velocity = 73;
    event.length = 2;
    engine.setStepEvent(0, 0, event, false);
    engine.setPlaying(true);
    std::array<float, Block * 2> output{};
    engine.render(output.data());
    check(engine.readMidiOutput(midi.data(), int(midi.size())) == 1 && midi[0] == on(48, 73),
          "sequence did not emit the MIDI event");
    for (int frame = Block; frame < Rate / 8; frame += Block)
        engine.render(output.data());
    check(engine.readMidiOutput(midi.data(), int(midi.size())) == 0, "MIDI gate ended after only one step");
    for (int i = 0; i < 30; ++i)
        engine.render(output.data());
    check(engine.readMidiOutput(midi.data(), int(midi.size())) == 1 && midi[0] == off(48),
          "MIDI gate left an external note active");
    engine.stop();
    const auto path = (directory / "midi.kicklab").u8string();
    check(engine.save(path, error), error.c_str());
    engine.resetProject();
    check(engine.open(path, error), error.c_str());
    const auto snapshot = engine.snapshot();
    check(snapshot.programs[program].type == ProgramType::Midi &&
              snapshot.programs[program].midiChannel == 5 && snapshot.programs[program].midiFirstNote == 48,
          "MIDI program was not saved");
    check(engine.exportCurrentPatternWav((directory / "offline-midi.wav").u8string(), error), error.c_str());
    check(engine.readMidiOutput(midi.data(), int(midi.size())) == 0,
          "offline export sent MIDI notes to hardware");
}

void testAudioRegions(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const int program = engine.createProgram("Timeline", ProgramType::Audio);
    check(program >= 0 && engine.assignProgramToSequence(0, program), "failed to assign Audio program");
    const auto source = (directory / "audio-region-source.wav").u8string();
    wav(source, Rate, 1, Rate * 2, 220, 9000);
    check(engine.load(0, source, error), error.c_str());
    check(engine.addAudioRegion(0, 1) == 0 && engine.addAudioRegion(0, 1) == 1,
          "could not place overlapping regions on one source");
    check(engine.setAudioRegion(0, {0, 1, 2, .25, .5}) && engine.setAudioRegion(1, {0, 1, 2, .5, .5}),
          "region edit failed");
    const auto project = (directory / "audio-regions.kicklab").u8string();
    check(engine.save(project, error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    {
        const auto snapshot = engine.snapshot();
        const auto& regions = snapshot.sequences[0].audioRegions;
        check(snapshot.programs[program].type == ProgramType::Audio && regions.size() == 2 &&
                  regions[0].step == 1 && regions[0].length == 2 && regions[0].offset == .25 &&
                  regions[0].level == .5,
              "audio timeline settings changed during save and reload");
    }
    std::array<float, Block * 2> output{};
    const auto sounded = [&] {
        return std::any_of(output.begin(), output.end(), [](float value) { return std::abs(value) > .01f; });
    };
    engine.setPlaying(true);
    for (int frame = 0; frame < Rate / 8; frame += Block) {
        engine.render(output.data());
        check(!sounded(), "region started before its timeline position");
    }
    engine.render(output.data());
    check(sounded(), "region was silent at its timeline position");
    engine.setPlaying(false);
    engine.render(output.data());
    check(!sounded(), "paused audio region kept playing");
    engine.setPlaying(true);
    engine.render(output.data());
    check(sounded(), "paused audio region did not resume");
    for (int i = 0; i < 60; ++i)
        engine.render(output.data());
    check(!sounded(), "region played past its duration");
    engine.stop();
    check(engine.copyBar(0, 0, 0, 1), "could not duplicate audio regions with their bar");
    check(engine.snapshot().sequences[0].audioRegions.size() == 4, "duplicate bar lost audio regions");
    check(engine.clearBar(0, 1) && engine.snapshot().sequences[0].audioRegions.size() == 2,
          "clearing bar removed the wrong regions");
}

void testSliceAssignment(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto source = (directory / "slice-source.wav").u8string();
    rampWav(source, 4096);
    check(engine.load(4, source, error), error.c_str());
    int program = -1;
    check(!engine.assignSampleSlices(4, SampleSplitMode::Equal, 4, source, program, error) && program < 0,
          "failed slice export published a program");
    const auto manual = directory / "slice-manual";
    check(engine.splitSampleAtMarkers(4, {.25, .875}, manual.u8string(), nullptr, error) == 3,
          "manual markers did not produce three WAVs");
    check(!engine.splitSampleAtMarkers(4, {.75, .25}, manual.u8string(), &program, error) && program < 0,
          "unordered cuts published a program");
    const auto folder = directory / "slice-assignment";
    check(engine.assignSampleSlices(4, SampleSplitMode::Equal, 4, folder.u8string(), program, error) == 4 &&
              program >= 0,
          "slice assignment did not create an independent program");
    check(engine.snapshot().paths[4] == source, "assigning slices rewrote the source pad");
    engine.toggle(4, 3);
    check(engine.assignProgramToSequence(0, program), "could not activate the chopped program");
    {
        const auto snapshot = engine.snapshot();
        for (int pad = 0; pad < 4; ++pad) {
            check(snapshot.layers[pad][0].loaded && std::abs(snapshot.durations[pad] - 1024. / Rate) < .00001,
                  "slice was assigned to the wrong pad or length");
            check(std::filesystem::u8path(snapshot.paths[pad]).parent_path() == folder,
                  "slice path was not saved");
        }
        check(snapshot.pattern[4][3] && !snapshot.layers[4][0].loaded,
              "slice program changed pattern events");
    }
    const auto project = (directory / "slice-program.kicklab").u8string();
    const auto kit = (directory / "slice-program.kickkit").u8string();
    check(engine.save(project, error) && engine.saveKit(kit, folder.u8string(), error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    check(engine.snapshot().paths[3].find("tranche-04-") != std::string::npos,
          "project lost the fourth slice");
    check(engine.openKit(kit, folder.u8string(), error), error.c_str());
    std::array<float, Block * 2> output{};
    engine.trigger(3);
    engine.render(output.data());
    check(std::any_of(output.begin(), output.end(), [](float value) { return std::abs(value) > .05f; }),
          "assigned slice is silent after kit reload");
}

void testCustomQLinks(const std::filesystem::path& directory) {
    using Parameter = QLinkParameter;
    Engine engine;
    std::string error;
    check(engine.setQLinkTarget(0, {Parameter::TrackLevel, 3}), "could not assign track level");
    check(engine.setQLinkTarget(14, {Parameter::Pitch, 2}), "could not assign pitch on the second bank");
    check(engine.setQLinkTarget(15, {Parameter::Insert, 2, 0, 0, InsertEffect::Lowpass}),
          "could not assign an insert");
    engine.setCustomQLinksEnabled(true);
    check(engine.setCustomQLink(0, .35, false, 2) && engine.setCustomQLink(14, 1, true) &&
              engine.setCustomQLink(15, .25, false, 2),
          "custom Q-Link did not update its parameter");
    {
        const auto state = engine.snapshot();
        check(state.sequences[0].tracks[3].level == .35 &&
                  state.sequences[0].trackAutomation[3].level[2] == 350,
              "track Q-Link did not write the assigned level and automation");
        check(state.edits[2].semitones == 1 && state.edits[2].inserts[0].parameters[0] == .25,
              "pad Q-Link did not update pitch and FX");
        const auto& lane = state.sequences[0].effectAutomation[0];
        check(lane.pad == 2 && lane.slot == 0 && lane.values[2] == 250, "FX Q-Link did not write automation");
    }
    engine.setInsertEffect(2, 0, InsertEffect::PurestDrive);
    check(!engine.setCustomQLink(15, .7, false), "Q-Link updated a replacement FX by mistake");
    const auto project = (directory / "qlinks.kicklab").u8string();
    check(engine.save(project, error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    const auto state = engine.snapshot();
    check(engine.customQLinksEnabled() && customQLinkValue(state, 0) == .35 &&
              state.programs[0].qLinks[15].effect == InsertEffect::Lowpass && customQLinkValue(state, 15) < 0,
          "project did not restore Q-Link mode, targets or validity");
    engine.setGroup(1);
    check(!engine.customQLinksEnabled() && !engine.setCustomQLink(0, .6, false),
          "custom Q-Links leaked into another Program");
}
void testMelodicRecording(const std::filesystem::path& dir) {
    Engine engine;
    std::string error;
    const auto source = (dir / "sustained-note.wav").u8string();
    wav(source, Rate, 1, Rate * 4);
    check(engine.load(0, source, error), error.c_str());
    auto edit = engine.snapshot().edits[0];
    edit.samplePlay = SamplePlayType::NoteOn;
    engine.setEdit(0, edit);
    engine.setPerformanceMode(PerformanceMode::Chromatic);
    engine.setMelodicSourcePad(0);
    engine.setRootNote(60);
    engine.setTempo(120);
    float block[Block * 2];
    const auto render = [&](int blocks) {
        for (int i = 0; i < blocks; ++i)
            engine.render(block);
    };

    engine.setPlaying(true);
    render(1);
    const auto held = engine.pressMelody(0, 60, 60, 78, 16, true);
    check(held.sequence == 0 && held.step == 0, "first melodic note missed its quantized onset");
    render(70);
    check(engine.releaseMelody(held), "sustained note duration was not finalized");
    auto state = engine.snapshot();
    check(state.sequences[0].melody[0] == 60 && state.sequences[0].melodyEvents[0].velocity == 78 &&
              state.sequences[0].melodyEvents[0].length == 3,
          "pitch, velocity or held duration was not stored");
    engine.stop();
    engine.setPlaying(true);
    render(43);
    check(engine.snapshot().active[0], "Note On sample ended before the recorded gate");
    render(35);
    check(!engine.snapshot().active[0], "Note On sample continued after the recorded gate");

    engine.stop();
    engine.clearPattern();
    engine.setPlaying(true);
    render(16);
    const auto quantizedAhead = engine.pressMelody(0, 60, 60, 100, 16, true);
    check(quantizedAhead.step == 1, "live onset was not quantized forward");
    render(18);
    check(engine.snapshot().progress[0] > .02,
          "forward quantization retriggered the live note during capture");
    engine.releaseMelody(quantizedAhead);

    engine.stop();
    engine.clearPattern();
    engine.setPlaying(true);
    render(350);
    const auto crossing = engine.pressMelody(0, 65, 60, 100, 16, true);
    check(crossing.step == 15, "last-step note was not quantized to the last step");
    render(70);
    check(engine.releaseMelody(crossing) && engine.snapshot().sequences[0].melodyEvents[15].length == 3,
          "duration was lost at the loop boundary");
    engine.stop();

    engine.clearPattern();
    engine.setPlaying(true);
    render(1);
    const auto replaced = engine.pressMelody(0, 60, 60, 100, 16, true);
    const auto replacement = engine.pressMelody(0, 60, 60, 80, 16, true);
    render(48);
    check(!engine.releaseMelody(replaced) && engine.snapshot().active[0],
          "a stale note-off cut or changed the newer note at the same step");
    engine.setStepEvent(0, replacement.step, StepEvent{80, 100, 1, 5}, true);
    check(!engine.releaseMelody(replacement) && engine.snapshot().sequences[0].melodyEvents[0].length == 5,
          "a late note-off overwrote an Events edit");
    engine.stop();

    engine.clearPattern();
    engine.setPlaying(true);
    render(1);
    const auto paused = engine.pressMelody(0, 67, 60, 90, 8, true);
    render(47);
    engine.setPlaying(false);
    render(140);
    check(!engine.releaseMelody(paused) && engine.snapshot().sequences[0].melodyEvents[0].length == 2,
          "pause did not close the recorded gate at the pause point");
    const auto project = (dir / "melodic-duration.kicklab").u8string();
    check(engine.save(project, error) && engine.open(project, error), error.c_str());
    check(engine.snapshot().sequences[0].melodyEvents[0].length == 2,
          "saved project did not preserve the recorded duration");
    engine.stop();
    const auto tap = engine.pressMelody(0, 60, 60, 100, 16, false);
    engine.releaseMelody(tap);
    render(1);
    check(std::any_of(block, block + Block * 2, [](float value) { return std::abs(value) > 1e-5f; }),
          "a quick Note On/Off pair was lost between audio blocks");
}

void testPolyphonicMelody(const std::filesystem::path& dir) {
    Engine engine;
    std::string error;
    const auto source = (dir / "polyphonic-note.wav").u8string();
    wav(source, Rate, 1, Rate * 2, 440, 4000);
    check(engine.load(0, source, error), error.c_str());
    auto edit = engine.snapshot().edits[0];
    edit.samplePlay = SamplePlayType::NoteOn;
    edit.fadeMs = 0;
    edit.release = 0;
    engine.setEdit(0, edit);
    engine.setMelodicSourcePad(0);
    engine.setPerformanceMode(PerformanceMode::Chromatic);
    engine.setRootNote(60);
    engine.setTempo(120);
    float block[Block * 2];
    const auto measurePitches = [&] {
        constexpr double tau = 6.283185307179586;
        const std::array<double, 3> frequencies = {440., 440. * std::pow(2., 4. / 12.),
                                                   440. * std::pow(2., 7. / 12.)};
        std::array<double, 3> sine{}, cosine{}, magnitude{};
        constexpr int blocks = 8;
        for (int i = 0; i < blocks; ++i) {
            engine.render(block);
            for (int j = 0; j < Block; ++j) {
                const int frame = i * Block + j;
                const double sample = block[j * 2] * (.5 - .5 * std::cos(tau * frame / (blocks * Block - 1)));
                for (int p = 0; p < 3; ++p) {
                    const double phase = tau * frequencies[p] * frame / Rate;
                    sine[p] += sample * std::sin(phase);
                    cosine[p] += sample * std::cos(phase);
                }
            }
        }
        for (int p = 0; p < 3; ++p)
            magnitude[p] = std::hypot(sine[p], cosine[p]);
        return magnitude;
    };
    engine.setPlaying(true);
    engine.render(block);
    const auto chord = engine.pressMelodyNotes(0, {60, 64, 67, -1}, 60, 97, 16, true);
    check(chord[0].step == 0 && chord[1].step == 0 && chord[2].step == 0,
          "triad notes landed on different steps");
    const auto live = measurePitches();
    check(*std::min_element(live.begin(), live.end()) > 10.,
          "the three live pitches were not audible together");
    engine.releaseMelody(chord[1]);
    const auto released = measurePitches();
    check(released[0] > 10. && released[2] > 10. && released[1] < 2.,
          "releasing the third did not isolate its voice");
    for (int i = 0; i < 56; ++i)
        engine.render(block);
    engine.releaseMelody(chord[0]);
    engine.releaseMelody(chord[2]);
    engine.stop();
    auto sequence = engine.snapshot().sequences[0];
    check(sequence.melodyEvent(0, 60)->length == 3 && sequence.melodyEvent(0, 64)->length == 1 &&
              sequence.melodyEvent(0, 67)->velocity == 97,
          "the chord lost per-note length or velocity");
    engine.setPlaying(true);
    const auto replay = measurePitches();
    check(*std::min_element(replay.begin(), replay.end()) > 10., "recorded chord did not replay in full");
    for (int i = 0; i < 18; ++i)
        engine.render(block);
    const auto replayReleased = measurePitches();
    check(replayReleased[0] > 10. && replayReleased[2] > 10. && replayReleased[1] < 2.,
          "sequencer gate released the wrong note");
    engine.stop();

    engine.setStepEvent(0, 0, StepEvent{83, 90, 2, 4}, true, 67);
    check(engine.copyBar(0, 0, 0, 1), "could not duplicate the chord bar");
    check(engine.moveStepEvent(0, 16, 65, 17, true, 64), "could not move an individual chord note");
    check(engine.deleteStepEvent(0, 16, true, 60), "could not delete the first note of a chord");
    engine.copySequence(0, 1);
    const auto project = (dir / "polyphonic-melody.kicklab").u8string();
    check(engine.save(project, error) && engine.open(project, error), error.c_str());
    sequence = engine.snapshot().sequences[1];
    check(sequence.melodyEvent(0, 64) && sequence.melodyEvent(0, 67) &&
              sequence.melodyEvent(0, 67)->ratchet == 2 && sequence.melodyEvent(16, 67) &&
              sequence.melody[16] == 67 && sequence.melodyEvent(17, 65) && !sequence.melodyEvent(16, 64),
          "copy, individual edits or project reload altered the chord");
    check(engine.clearBar(1, 0) && engine.snapshot().sequences[1].harmony.empty(),
          "clearing the chord bar left extra notes");
    for (int note = 61; note < 61 + MelodyPolyphony - 1; ++note)
        if (!engine.snapshot().sequences[0].melodyEvent(0, note))
            check(engine.insertStepEvent(note, 0, true), "note was rejected below the polyphony limit");
    check(!engine.insertStepEvent(75, 0, true), "the step polyphony limit was not enforced");
}
void testKeygroups(const std::filesystem::path& dir) {
    Engine engine;
    std::string error;
    const auto library = dir / "Keygroup samples";
    std::filesystem::create_directories(library);
    const std::array<double, 4> pitches = {220, 440, 880, 660};
    const std::array<const char*, 4> names = {"Piano C3.wav", "Piano C4.wav", "Piano C5.wav",
                                              "Piano C4 forte.wav"};
    for (size_t i = 0; i < names.size(); ++i)
        wav((library / names[i]).u8string(), Rate, 1, Rate, pitches[i], 3000);
    const int program = engine.createProgram("Piano zones", ProgramType::Keygroup);
    check(program >= 0 && engine.assignProgramToSequence(0, program), "keygroup could not be assigned");
    engine.setPerformanceMode(PerformanceMode::Chromatic);
    engine.setMelodicSourcePad(12);
    engine.setRootNote(60);
    const std::array<KeyZone, 3> zones = {KeyZone{48, 36, 55}, KeyZone{60, 56, 67}, KeyZone{72, 68, 84}};
    for (int i = 0; i < 3; ++i) {
        check(engine.load(i, (library / names[i]).u8string(), error), error.c_str());
        check(engine.setKeyZone(i, zones[i]), "valid zone was rejected");
        auto edit = engine.snapshot().edits[i];
        check(edit.samplePlay == SamplePlayType::NoteOn,
              "loading the first sample reset Keygroup playback mode");
        edit.release = 0;
        edit.fadeMs = 0;
        engine.setEdit(i, edit);
    }
    check(engine.loadLayer(1, 1, (library / names[3]).u8string(), error), error.c_str());
    check(!engine.setKeyZone(0, {48, 56, 55}) && !engine.setKeyZone(0, {128, 10, 55}),
          "invalid key range was accepted");

    float block[Block * 2]{};
    const auto strength = [&](double frequency) {
        double cosine = 0, sine = 0;
        for (int i = 0; i < 8; ++i) {
            engine.render(block);
            for (int frame = 0; frame < Block; ++frame) {
                const int index = i * Block + frame;
                constexpr double tau = 6.283185307179586;
                const double sample = block[2 * frame] * (.5 - .5 * std::cos(tau * index / (8 * Block - 1)));
                const double phase = tau * frequency * index / Rate;
                cosine += sample * std::cos(phase);
                sine += sample * std::sin(phase);
            }
        }
        return std::hypot(cosine, sine);
    };
    const auto forte = engine.pressMelody(12, 62, 48, 100, 16, false);
    check(forte.pad == 1 && strength(660 * std::pow(2., 2. / 12.)) > 12.,
          "Keygroup transposition used the pattern root or wrong layer");
    engine.releaseMelody(forte);
    engine.render(block);
    check(!engine.snapshot().active[1], "Keygroup Note Off did not reach the sounding zone");
    const auto silent = engine.pressMelody(12, 90, 60, 100, 16, false);
    check(strength(880) < .01, "an uncovered note borrowed a sample from outside its zone");
    engine.releaseMelody(silent);
    check(engine.setKeyZone(0, {48, 36, 64}), "could not create overlapping ranges");
    const auto overlap = engine.pressMelody(12, 60, 60, 50, 16, false);
    check(overlap.pad == 1 && strength(440) > 12., "overlap did not choose the closest loaded root");
    engine.releaseMelody(overlap);
    check(engine.setKeyZone(0, zones[0]), "could not restore the lower zone");

    engine.setPlaying(true);
    engine.render(block);
    const auto chord = engine.pressMelodyNotes(12, {48, 60, 72, -1}, 60, 50, 16, true);
    check(chord[0].pad == 0 && chord[1].pad == 1 && chord[2].pad == 2,
          "simultaneous notes failed to route to their own zones");
    check(chord[0].step == 0 && chord[1].step == 0 && chord[2].step == 0,
          "Keygroup did not record as a single chord");
    check(strength(220) > 12. && strength(440) > 12. && strength(880) > 12., "a Keygroup voice was missing");
    check(engine.setKeyZone(1, {60, 62, 67}), "could not edit a held zone");
    engine.releaseMelody(chord[1]);
    engine.render(block);
    auto snapshot = engine.snapshot();
    check(snapshot.active[0] && !snapshot.active[1] && snapshot.active[2],
          "editing a split redirected Note Off or stopped other zones");
    check(engine.setKeyZone(1, zones[1]), "could not restore the middle zone");
    for (int i = 0; i < 25; ++i)
        engine.render(block);
    engine.releaseMelody(chord[0]);
    engine.releaseMelody(chord[2]);
    engine.stop();
    snapshot = engine.snapshot();
    const auto& recorded = snapshot.sequences[0];
    check(recorded.melodyEvent(0, 60) && recorded.melodyEvent(0, 60)->length == 1 &&
              recorded.melodyEvent(0, 48) && recorded.melodyEvent(0, 48)->length == 2,
          "Keygroup lost note lengths while recording across zones");
    const int copy = engine.duplicateProgram(program);
    check(copy >= 0 && engine.assignProgramToSequence(1, copy), "Keygroup could not be duplicated");
    engine.selectSequence(1);
    check(engine.snapshot().keyZones[2].root == 72, "duplicate lost the zone settings");
    engine.selectSequence(0);

    const auto project = (dir / "keygroup-18.kicklab").u8string();
    const auto kit = (dir / "keygroup-5.kickkit").u8string();
    check(engine.save(project, error) && engine.saveKit(kit, library.u8string(), error), error.c_str());
    check(engine.open(project, error), error.c_str());
    snapshot = engine.snapshot();
    check(snapshot.programs[program].keyZones && snapshot.keyZones[1].low == 56 &&
              snapshot.keyZones[1].high == 67 && snapshot.layers[1][1].loaded &&
              snapshot.sequences[0].melodyEvent(0, 72),
          "project lost the keygroup map, extra layer or chord");
    engine.setPlaying(true);
    engine.render(block);
    snapshot = engine.snapshot();
    check(snapshot.active[0] && snapshot.active[1] && snapshot.active[2],
          "the reopened chord did not replay across zones");
    engine.stop();
    const auto exported = (dir / "keygroup-export.wav").u8string();
    check(engine.exportCurrentPatternWav(exported, error), error.c_str());
    check(engine.load(10, exported, error), error.c_str());
    engine.trigger(10);
    check(strength(220) > 12., "the WAV export lost the mapped Keygroup notes");
    engine.stop();

    const auto moved = dir / "Moved keygroup samples";
    std::filesystem::create_directories(moved);
    for (const char* name : names)
        std::filesystem::copy_file(library / name, moved / name,
                                   std::filesystem::copy_options::overwrite_existing);
    engine.selectSequence(2);
    check(engine.openKit(kit, moved.u8string(), error), error.c_str());
    snapshot = engine.snapshot();
    check(snapshot.programs[snapshot.program].keyZones && snapshot.keyZones[0].root == 48 &&
              snapshot.paths[0] == (moved / names[0]).u8string() && !snapshot.sequences[2].melodyEvent(0, 48),
          "portable kit did not restore zones and relocate the samples independently of patterns");
    check(engine.pressMelody(12, 48, 60, 50, 16, false).pad == 0 && strength(220) > 12.,
          "loaded Keygroup kit did not play");
}

void testChordProgressions(const std::filesystem::path& dir) {
    SequenceData mapping;
    mapping.mode = PerformanceMode::Minor;
    mapping.rootNote = 60;
    check(chordForPad(mapping, 0) == MelodyNotes{60, 63, 67, -1} &&
              chordForPad(mapping, -1, 62) == MelodyNotes{62, 65, 69, -1},
          "free chords changed the existing triad mapping");
    mapping.chords = {ChordBank::Progressions, 60, false, false};
    const int roots[Pads] = {60, 67, 69, 65, 69, 65, 60, 67, 62, 67, 60, 69, 60, 69, 62, 67};
    for (int pad = 0; pad < Pads; ++pad)
        check(chordForPad(mapping, pad)[0] == roots[pad], "wrong degree in the progression bank");
    check(chordForPad(mapping, 0) == MelodyNotes{60, 64, 67, -1} &&
              chordForPad(mapping, 2) == MelodyNotes{69, 72, 76, -1},
          "major progression did not use the scale to form each chord");
    mapping.chords = {ChordBank::Degrees, 60, true, true};
    check(chordForPad(mapping, 0) == MelodyNotes{60, 63, 67, 70} &&
              chordForPad(mapping, 1) == MelodyNotes{62, 65, 68, 72} &&
              chordForPad(mapping, 7) == MelodyNotes{72, 75, 79, 82},
          "minor scale, seventh or octave mapping is wrong");
    mapping.chords.tonic = 125;
    check(chordForPad(mapping, 0) == MelodyNotes{125, -1, -1, -1} && chordForPad(mapping, 2) == NoMelodyNotes,
          "a chord played duplicate or invalid MIDI notes at the upper limit");

    Engine engine;
    std::string error;
    const auto sample = (dir / "chord-performance.wav").u8string();
    wav(sample, Rate, 1, Rate, 440, 3000);
    check(engine.load(0, sample, error), error.c_str());
    auto edit = engine.snapshot().edits[0];
    edit.samplePlay = SamplePlayType::NoteOn;
    edit.release = 0;
    engine.setEdit(0, edit);
    engine.setMelodicSourcePad(0);
    engine.setRootNote(60);
    engine.setPerformanceMode(PerformanceMode::Major);
    engine.setChordSettings({ChordBank::Progressions, 60, false, true});
    float block[Block * 2]{};
    engine.setPlaying(true);
    engine.render(block);
    auto state = engine.snapshot();
    const auto firstChord = chordForPad(state.sequences[0], 0);
    const auto first = engine.pressMelodyNotes(0, firstChord, 60, 92, 16, true);
    for (int i = 0; i < 48; ++i)
        engine.render(block);
    for (const auto& note : first)
        engine.releaseMelody(note);
    state = engine.snapshot();
    const auto secondChord = chordForPad(state.sequences[0], 1);
    const auto second = engine.pressMelodyNotes(0, secondChord, 60, 70, 16, true);
    engine.render(block);
    for (const auto& note : second)
        engine.releaseMelody(note);
    engine.stop();
    state = engine.snapshot();
    const auto& recorded = state.sequences[0];
    for (int pitch : firstChord) {
        const auto* event = recorded.melodyEvent(0, pitch);
        check(event && event->length == 2 && event->velocity == 92,
              "first seventh lost a note or a duration");
    }
    for (int pitch : secondChord) {
        const auto* event = recorded.melodyEvent(2, pitch);
        check(event && event->velocity == 70, "next chord did not land on the correct quantized step");
    }
    engine.setChordSettings({ChordBank::Progressions, 65, true, false});
    state = engine.snapshot();
    check(state.sequences[0].rootNote == 60 && state.sequences[0].melodyEvent(0, 71) &&
              sequencerNote(state.sequences[0], 2) == 68,
          "changing the chord map changed recorded notes or used the wrong grid scale");
    engine.toggle(2, 1);
    check(engine.snapshot().sequences[0].melodyEvent(1, 68), "Step wrote another pitch than the chord grid");
    engine.copySequence(0, 1);
    const auto project = (dir / "progressions-19.kicklab").u8string();
    check(engine.save(project, error) && engine.open(project, error), error.c_str());
    state = engine.snapshot();
    check(state.sequences[0].chords.bank == ChordBank::Progressions && state.sequences[0].chords.minor &&
              state.sequences[1].chords.tonic == 65 && state.sequences[1].melodyEvent(0, 71) &&
              state.sequences[2].chords.isDefault(),
          "project or pattern copy lost its own chord settings");
    const int keygroup = engine.createProgram("Progression instrument", ProgramType::Keygroup);
    check(keygroup >= 0 && engine.assignProgramToSequence(0, keygroup) &&
              engine.setKeyZone(0, {60, 48, 72}) && engine.save(project, error) &&
              engine.open(project, error),
          error.c_str());
    state = engine.snapshot();
    check(state.programs[keygroup].keyZones && state.keyZones[0].low == 48 &&
              state.sequences[0].chords.tonic == 65,
          "a KICKLAB 19 project lost its Keygroup or progression");

    engine.selectSequence(2);
    check(engine.load(0, sample, error), error.c_str());
    engine.setRootNote(60);
    engine.setNoteRepeat(true, true);
    const MelodyNotes common = {60, -1, -1, -1};
    const auto firstHold = engine.holdArpeggioNotes(0, common);
    const auto secondHold = engine.holdArpeggioNotes(0, common);
    engine.releaseArpeggioNotes(common, firstHold);
    engine.render(block);
    check(engine.snapshot().active[0], "releasing one chord removed a pitch another pad still held");
    engine.stop();
    engine.setNoteRepeat(true, true);
    const auto newHold = engine.holdArpeggioNotes(0, common);
    engine.releaseArpeggioNotes(common, secondHold);
    engine.render(block);
    check(engine.snapshot().active[0], "a release from the preceding arp session stopped the current note");
    engine.releaseArpeggioNotes(common, newHold);
}

void testLibraryManagement(const std::filesystem::path& dir) {
    namespace fs = std::filesystem;
    auto testDir = dir / "managed-library";
    for (int suffix = 2; !fs::create_directory(testDir); ++suffix)
        testDir = dir / ("managed-library-" + std::to_string(suffix));
    const auto incoming = testDir / "Industrial Pack";
    const auto root = testDir / "samples";
    fs::create_directories(incoming / "One Shots" / "Kicks");
    fs::create_directories(incoming / "Empty category");
    fs::create_directories(root);
    const auto source = incoming / "One Shots" / "Kicks" / "BD 909.WAV";
    wav(source.u8string(), Rate, 1, 4096);
    std::ofstream(incoming / "Pack licence.txt") << "test fixture";
    SampleLibrary library(root);
    int copied = 0, failed = 0;
    const auto pack = library.importFolder(incoming, root, copied, failed);
    const auto original = pack / "One Shots" / "Kicks" / source.filename();
    check(copied == 1 && failed == 0 && fs::is_regular_file(original) &&
              fs::is_directory(pack / "Empty category") && !fs::exists(pack / "Pack licence.txt"),
          "pack import did not preserve the sample tree");
    const auto kicks = library.sortFolder(source, root);
    const auto isolated = library.copyWave(source, kicks);
    const auto another = library.copyWave(source, kicks);
    check(kicks.filename() == "Kicks" && another.filename() == "BD 909 (2).WAV" &&
              fs::is_regular_file(source),
          "sample classification or duplicate naming was destructive");
    check(library.sortFolder("Mystery.wav", root).filename() == "Autres" &&
              library.sortFolder("kick loop 120.wav", root).filename() == "XloopsX" &&
              library.sortFolder("lead01.wav", root).filename() == "Leads",
          "automatic sort ignored a known token or the fallback folder");
    check(!validLibraryName("../escape") && !validLibraryName("LPT1.wav") &&
              validLibraryName(fs::u8path(u8"Caisse claire été")),
          "library name validation rejected a normal name or allowed an invalid one");

    Engine engine;
    std::string error;
    if (!engine.load(0, original.u8string(), error) || !engine.loadLayer(0, 1, original.u8string(), error))
        throw std::runtime_error("Library fixture could not load its WAV: " + error);
    auto edit = engine.snapshot().edits[0];
    edit.gain = .42;
    edit.semitones = -5;
    edit.loopSync = true;
    edit.sourceBpm = 132;
    engine.setEdit(0, edit);
    engine.setLayerVelocityRange(0, 1, 90, 127);
    engine.setLayerReverse(0, 1, true);
    const auto project = (testDir / "before.kicklab").u8string(),
               kit = (testDir / "before.kickkit").u8string();
    if (!engine.save(project, error) || !engine.saveKit(kit, root.u8string(), error))
        throw std::runtime_error("Library fixture could not save its project and kit: " + error);

    const auto renamed = original.parent_path() / fs::u8path(u8"Grosse caisse été.wav");
    library.move(original, renamed, false);
    check(engine.relocateSampleReferences(original.u8string(), renamed.u8string(), false),
          "active references were not renamed");
    auto state = engine.snapshot();
    check(state.paths[0] == renamed.u8string() && state.layers[0][1].path == renamed.u8string() &&
              state.layers[0][1].velocityStart == 90 && state.layers[0][1].reverse &&
              state.edits[0].gain == .42 && state.edits[0].sourceBpm == 132,
          "renaming altered pad data or lost a layer");
    bool rejected = false;
    try {
        library.move(isolated, another, false);
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected && fs::is_regular_file(isolated) && fs::is_regular_file(another),
          "a conflicting move overwrote a WAV");
    rejected = false;
    try {
        library.move(renamed, incoming / "Outside.wav", false);
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected && fs::is_regular_file(renamed), "a move escaped the sample library");

    const auto trashed = library.trashWave(renamed);
    check(engine.relocateSampleReferences(renamed.u8string(), trashed.u8string(), false) &&
              !fs::exists(renamed) && fs::is_regular_file(trashed),
          "retiring a referenced WAV lost its audio");
    const auto newPack = root / "Pack drums";
    library.move(pack, newPack, true);
    library.readMoves();
    const auto resolved = library.resolve(original.u8string());
    if (fs::u8path(resolved).lexically_normal() != trashed.lexically_normal())
        throw std::runtime_error("Library move history resolved " + original.u8string() + " to " + resolved +
                                 "; expected " + trashed.u8string());
    if (!engine.open(project, error, root.u8string()))
        throw std::runtime_error("Moved WAV project: " + error);
    check(fs::u8path(engine.snapshot().paths[0]).lexically_normal() == trashed.lexically_normal(),
          "the project did not reopen with the trashed WAV");
    if (!engine.openKit(kit, root.u8string(), error))
        throw std::runtime_error("Moved WAV kit: " + error);
    check(fs::u8path(engine.snapshot().layers[0][1].path).lexically_normal() == trashed.lexically_normal(),
          "the kit did not reopen with the trashed WAV");
    const auto restored = library.restoreLastWave();
    const auto expected = newPack / "One Shots" / "Kicks" / renamed.filename();
    check(restored.first == trashed && restored.second == expected && fs::is_regular_file(expected),
          "restore ignored the folder's new location");
    if (!engine.open(project, error, root.u8string()))
        throw std::runtime_error("Restored WAV project: " + error);
    check(fs::u8path(engine.snapshot().paths[0]).lexically_normal() == expected.lexically_normal(),
          "old project did not follow rename, trash and restore");
    if (!engine.openKit(kit, root.u8string(), error))
        throw std::runtime_error("Restored WAV kit: " + error);
    check(fs::u8path(engine.snapshot().layers[0][1].path).lexically_normal() == expected.lexically_normal(),
          "old kit did not follow rename, trash and restore");

    check(engine.relocateSampleReferences(expected.u8string(), isolated.u8string(), false, 0),
          "could not link the pad to its library copy");
    state = engine.snapshot();
    check(fs::u8path(state.paths[0]).lexically_normal() == isolated.lexically_normal(),
          "the pad did not use the copied WAV");
    check(fs::u8path(state.layers[0][1].path).lexically_normal() == expected.lexically_normal(),
          "copying the primary pad WAV also switched another layer");
    check(state.edits[0].loopSync, "copying the primary pad WAV changed playback settings");
}

void testSwingAndVariation(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto file = (directory / "swung-variation.kicklab").u8string();
    engine.toggle(2, 0);
    engine.setSequenceSwing(67);
    check(!engine.createDrumVariation(0, 0, 2, 2, 41), "variation replaced source");
    check(engine.createDrumVariation(0, 1, 2, 2, 41), "variation was not created");
    {
        const auto snapshot = engine.snapshot();
        const auto& original = snapshot.sequences[0];
        const auto& variation = snapshot.sequences[1];
        int originalHits = 0, variationHits = 0;
        for (int step = 0; step < Steps; ++step) {
            originalHits += original.drum[2][step];
            variationHits += variation.drum[2][step];
        }
        check(originalHits == 1, "variation changed original notes");
        check(variationHits == 3, "variation did not add two fills");
        check(variation.drum[2][0] && variation.program == original.program,
              "variation lost source kit or starting hit");
        check(variation.swing == 67, "variation lost the source swing");
    }
    check(engine.save(file, error), error.c_str());
    engine.resetProject();
    check(engine.open(file, error), error.c_str());
    check(engine.snapshot().sequences[1].swing == 67, "swing was not restored");
    engine.setTempo(120);
    engine.setPlaying(true);
    float output[Block * 2]{};
    int frame = 0, stepOne = -1, stepTwo = -1;
    while (stepTwo < 0 && frame < Rate) {
        engine.render(output);
        const auto snapshot = engine.snapshot();
        if (snapshot.step == 1 && stepOne < 0)
            stepOne = frame;
        if (snapshot.step == 2)
            stepTwo = frame;
        frame += Block;
    }
    check(stepOne >= 8000 && stepOne < 8500, "swing did not delay the offbeat");
    check(stepTwo >= 12000 && stepTwo < 12300, "swing changed the duration of a pair of steps");
}

void testSamplingAndSong(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto source = (directory / "capture-source.wav").u8string();
    wav(source, Rate, 1, 4096, 440, 12000);
    check(engine.load(0, source, error), error.c_str());
    const auto root = directory / "capture";
    std::filesystem::remove_all(root);
    check(engine.splitSampleRegion(0, 4, (root / "slices").u8string(), error), error.c_str());
    check(std::distance(std::filesystem::directory_iterator(root / "slices"),
                        std::filesystem::directory_iterator{}) == 4,
          "sample region did not create four slices");
    check(engine.snapshot().paths[0] == source, "slicing changed the source pad");
    bool loadedSlice = false;
    for (const auto& entry : std::filesystem::directory_iterator(root / "slices")) {
        check(engine.load(1, entry.path().u8string(), error), error.c_str());
        loadedSlice = std::abs(engine.snapshot().durations[1] - 1024. / Rate) < .00001;
        check(loadedSlice, "slice duration is incorrect");
    }
    const auto input = engine.saveInputCapture(std::vector<int16_t>(1024, 12000), 1, root.u8string(), error);
    check(!input.empty() && engine.load(2, input, error), error.c_str());
    check(engine.snapshot().durations[2] == 1024. / Rate, "recorded input duration changed");
    engine.toggle(0, 0);
    check(engine.armLoopCapture(1, false, error), error.c_str());
    check(engine.loopCaptureInfo().state == LoopCaptureState::Armed, "looper did not arm");
    engine.setPlaying(true);
    float rendered[Block * 2]{};
    for (int count = 0; count < 500 && engine.loopCaptureInfo().state != LoopCaptureState::Ready; ++count)
        engine.render(rendered);
    check(engine.loopCaptureInfo().state == LoopCaptureState::Ready, "looper did not capture a bar");
    check(engine.loopCaptureInfo().frames == 2 * Rate, "looper changed the length of the bar");
    const auto recorded = engine.saveLoopCapture(root.u8string(), false, error);
    check(!recorded.empty() && engine.load(3, recorded, error), error.c_str());
    check(engine.snapshot().edits[3].loopSync, "recorded loop lost its source BPM or loop flag");
    engine.setPlaying(false);
    engine.trigger(3);
    engine.render(rendered);
    check(std::any_of(std::begin(rendered), std::end(rendered),
                      [](float sample) { return std::abs(sample) > .001f; }),
          "the recorded loop has no audio");
    check(engine.armLoopCapture(1, true, error), error.c_str());
    engine.cancelLoopCapture();
    check(engine.loopCaptureInfo().state == LoopCaptureState::Ready,
          "loop cancel discarded the previous take");
    engine.stop();
    engine.addSongStep(0, 2);
    engine.addSongStep(1, 1);
    const auto song = root / "song.wav";
    check(engine.exportSongWav(song.u8string(), error), error.c_str());
    check(std::filesystem::file_size(song) == 44 + 3 * 2 * Rate * 6, "song export omitted or added bars");
    check(engine.snapshot().sequence == 0 && !engine.snapshot().playing,
          "export changed the stopped pattern");
    engine.setInsertEffect(0, 0, InsertEffect::PitchNasty);
    const auto project = (root / "new-effect.kicklab").u8string();
    check(engine.save(project, error), error.c_str());
    check(engine.open(project, error), error.c_str());
    check(engine.snapshot().edits[0].inserts[0].effect == InsertEffect::PitchNasty,
          "new effect ID changed on reload");
}

void testMicroTimingAndWarp(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto sample = (directory / "timing-ramp.wav").u8string();
    rampWav(sample, 200);
    check(engine.load(0, sample, error), error.c_str());
    auto edit = engine.snapshot().edits[0];
    edit.fadeMs = 0;
    engine.setEdit(0, edit);
    engine.toggle(0, 1);
    auto onset = [&](int offset) {
        engine.stop();
        StepEvent event;
        event.timingOffset = offset;
        engine.setStepEvent(0, 1, event);
        engine.setPlaying(true);
        std::array<float, Block * 2> output{};
        for (int start = 0; start < 9000; start += Block) {
            engine.render(output.data());
            for (int frame = 0; frame < Block; ++frame)
                if (output[2 * frame] > .0001f)
                    return start + frame;
        }
        return -1;
    };
    check(std::abs(onset(-25) - 4500) <= 2, "advanced drum onset did not follow its offset");
    check(std::abs(onset(25) - 7500) <= 2, "delayed drum onset did not follow its offset");
    engine.stop();

    const auto tone = (directory / "warp-tone.wav").u8string();
    wav(tone, Rate, 1, Rate / 2);
    check(engine.load(0, tone, error), error.c_str());
    edit = engine.snapshot().edits[0];
    edit.warp = true;
    edit.loopSync = true;
    edit.sourceBpm = 120;
    edit.fadeMs = 0;
    engine.setTempo(60);
    engine.setEdit(0, edit);
    engine.trigger(0);
    std::array<float, Block * 2> output{};
    int crossings = 0, lastSound = -1;
    float previous = 0;
    for (int start = 0; start < Rate + Block; start += Block) {
        engine.render(output.data());
        for (int frame = 0; frame < Block; ++frame) {
            const int position = start + frame;
            const float value = output[2 * frame];
            if (std::abs(value) > .002f)
                lastSound = position;
            if (position >= 12000 && position < 36000 && previous <= 0 && value > 0)
                ++crossings;
            previous = value;
        }
    }
    check(lastSound >= Rate - 8 && lastSound < Rate, "Warp failed to adapt sample duration");
    check(crossings >= 210 && crossings <= 230, "Warp audibly transposed the test tone");
    engine.stop();
    edit.warp = false;
    edit.loopSync = false;
    edit.lfoShape = 3;
    edit.lfoRate = 4;
    edit.lfoPan = 1;
    engine.setEdit(0, edit);
    engine.trigger(0);
    engine.render(output.data());
    double left = 0, right = 0;
    for (int frame = 0; frame < Block; ++frame) {
        left += std::abs(output[2 * frame]);
        right += std::abs(output[2 * frame + 1]);
    }
    check(right > 1. && left < 1e-5, "per-voice LFO pan did not reach the audio path");
    edit.warp = true;
    engine.setEdit(0, edit);
    const auto kit = (directory / "warp-kit.kickkit").u8string();
    const auto project = (directory / "warp-project.kicklab").u8string();
    check(engine.saveKit(kit, directory.u8string(), error) && engine.save(project, error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    auto state = engine.snapshot();
    check(state.edits[0].warp && state.edits[0].lfoShape == 3 && state.edits[0].lfoRate == 4 &&
              state.sequences[0].drumEvents[0][1].timingOffset == 25,
          "project lost pad modulation or timing");
    engine.resetProject();
    check(engine.openKit(kit, directory.u8string(), error), error.c_str());
    state = engine.snapshot();
    check(state.edits[0].warp && state.edits[0].lfoPan == 1, "kit lost Warp or modulation");
}

void testTrackRoutingAndReturns(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto left = (directory / "routed-left.wav").u8string();
    const auto right = (directory / "routed-right.wav").u8string();
    wav(left, Rate, 1, 2048, 220, 4000);
    wav(right, Rate, 1, 2048, 330, 4000);
    check(engine.load(0, left, error), error.c_str());
    const int extra = engine.createProgram("Second kit");
    check(extra >= 0 && engine.assignProgramToSequence(1, extra), "cannot create routed kit");
    engine.selectSequence(1);
    check(engine.load(5, right, error), error.c_str());
    engine.selectSequence(0);
    check(engine.assignTrackProgram(1, extra, 5), "cannot assign track to second kit");
    check(!engine.deleteProgram(extra), "a Program reachable through a track could be deleted");
    engine.toggle(0, 0);
    engine.toggle(1, 0);
    engine.setTrackPan(0, -1);
    engine.setTrackPan(1, 1);
    auto render = [&] {
        engine.stop();
        engine.setPlaying(true);
        std::array<float, Block * 2> output{};
        engine.render(output.data());
        std::array<double, 2> energy{};
        for (int frame = 0; frame < Block; ++frame)
            for (int channel = 0; channel < 2; ++channel)
                energy[channel] += std::abs(output[2 * frame + channel]);
        return energy;
    };
    const auto dry = render();
    check(dry[0] > 1 && dry[1] > 1, "both Programs did not play in the first block");
    engine.setTrackMute(1, true);
    const auto muted = render();
    check(muted[0] > 1 && muted[1] < 1e-5, "mute did not isolate the routed track");
    engine.setTrackMute(1, false);
    engine.setReturnEffect(2, InsertEffect::PurestGain);
    engine.setReturnLevel(2, .8);
    engine.setTrackSend(0, 2, .75);
    engine.setTrackSend(1, 2, .5);
    const auto summed = render();
    check(summed[0] > dry[0] * 1.3 && summed[1] > dry[1] * 1.2, "shared FX return did not mix both sends");
    const auto project = (directory / "routed-returns.kicklab").u8string();
    check(engine.save(project, error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    const auto restored = render();
    check(std::abs(restored[0] - summed[0]) < .001 && std::abs(restored[1] - summed[1]) < .001,
          "project did not reproduce the saved track routes and returns");
    engine.setReturnEffect(2, InsertEffect::PurestGain, 3);
    engine.setReturnParameter(2, 0, .4, 3);
    const auto chained = render();
    check(chained[0] < restored[0] && chained[0] > dry[0],
          "the fourth return insert was not in the audio chain");
    engine.setReturnBypass(2, 3, true);
    const auto bypassed = render();
    check(std::abs(bypassed[0] - restored[0]) < .001, "bypassing the fourth insert disabled the first one");
    check(engine.save(project, error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    const auto insert = engine.snapshot().returns[2].inserts[3];
    check(insert.effect == InsertEffect::PurestGain && insert.bypass && insert.parameters[0] == .4,
          "project lost the fourth return insert or its controls");
    engine.setReturnBypass(2, 3, false);
    const auto restoredChain = render();
    check(std::abs(restoredChain[0] - chained[0]) < .001, "reopened return chain changed its sound");
}

void testIndependentMelodyTracks(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto sample = (directory / "melodic-tracks.wav").u8string();
    wav(sample, Rate, 1, Rate, 240, 6000);
    check(engine.load(0, sample, error), error.c_str());
    const int second = engine.createProgram("Second melody");
    check(second >= 0 && engine.assignProgramToSequence(1, second),
          "cannot create the second melody Program");
    engine.selectSequence(1);
    check(engine.load(5, sample, error), error.c_str());
    engine.selectSequence(0);
    check(engine.assignTrackProgram(1, second, 5), "cannot route the second melody Program");
    engine.setTrackPan(0, -1);
    engine.setTrackPan(1, 1);
    engine.setPerformanceMode(PerformanceMode::Chromatic);
    engine.setRootNote(60);
    check(engine.insertStepEvent(55, 4, true), "cannot create a legacy melody");
    check(engine.selectMelodyTrack(0), "cannot select notes on track 1");
    check(engine.insertStepEvent(60, 0, true) && engine.insertStepEvent(64, 0, true),
          "cannot make a chord on track 1");
    check(engine.selectMelodyTrack(1) && engine.insertStepEvent(67, 0, true),
          "cannot place notes on track 2");
    StepEvent shifted;
    shifted.velocity = 84;
    shifted.timingOffset = 25;
    engine.setStepEvent(1, 0, shifted, true, 67);
    check(engine.moveStepEvent(1, 0, 69, 1, true, 67), "cannot move a note on track 2");
    check(engine.insertStepEvent(72, 0, true), "cannot add the second Program at the first step");
    const auto measure = [&] {
        engine.stop();
        engine.setPlaying(true);
        std::array<float, Block * 2> output{};
        engine.render(output.data());
        std::array<double, 2> energy{};
        for (int i = 0; i < Block; ++i)
            for (int channel = 0; channel < 2; ++channel)
                energy[channel] += std::abs(output[i * 2 + channel]);
        return energy;
    };
    const auto together = measure();
    check(together[0] > 1 && together[1] > 1, "both melodic Programs did not play together");
    engine.setTrackMute(1, true);
    const auto muted = measure();
    check(muted[0] > 1 && muted[1] < .0001, "muting one lane did not isolate the other");
    engine.stop();
    engine.setTrackMute(1, false);
    check(engine.copyBar(0, 0, 0, 1), "cannot duplicate a bar with separate melodies");
    check(engine.clearBar(0, 0), "cannot clear the first measure with separate melodies");
    const auto path = (directory / "melody-tracks.kicklab").u8string();
    check(engine.save(path, error), error.c_str());
    engine.resetProject();
    check(engine.open(path, error), error.c_str());
    {
        const auto snapshot = engine.snapshot();
        const auto& sequence = snapshot.sequences[0];
        const auto* first = sequence.melodyLane(0);
        const auto* other = sequence.melodyLane(1);
        check(sequence.editMelodyTrack == 1 && first && other,
              "project lost independent lanes or the selected lane");
        const auto* moved = other->melodyEvent(Steps + 1, 69);
        check(!first->melodyEvent(0, 60) && first->melodyEvent(Steps, 60) && first->melodyEvent(Steps, 64) &&
                  other->melodyEvent(Steps, 72) && moved && moved->timingOffset == 25 &&
                  moved->velocity == 84 && sequence.melodyEvent(Steps + 4, 55),
              "copy or reload lost notes or changed the legacy melody");
    }
    engine.setPlaying(true);
    std::array<float, Block * 2> block{};
    engine.render(block.data());
    check(engine.selectMelodyTrack(0), "cannot select track 1 for live recording");
    const auto first = engine.pressMelody(0, 65, 60, 91, 16, true);
    check(engine.selectMelodyTrack(1), "cannot switch record track while a note is held");
    const auto other = engine.pressMelody(1, 65, 60, 81, 16, true);
    check(first && other && first.step == other.step && first.id != other.id,
          "the same pitch could not be recorded on both tracks");
    for (int count = 0; count < 48; ++count)
        engine.render(block.data());
    engine.releaseMelody(first);
    for (int count = 0; count < 24; ++count)
        engine.render(block.data());
    engine.releaseMelody(other);
    const auto recorded = engine.snapshot();
    const auto& sequence = recorded.sequences[0];
    const auto* one = sequence.melodyLane(0)->melodyEvent(first.step, 65);
    const auto* two = sequence.melodyLane(1)->melodyEvent(other.step, 65);
    check(one && two && one->velocity == 91 && two->velocity == 81 && one->length == 2 && two->length == 3,
          "notes with the same pitch shared a record gate or velocity");
}

void testVoiceEnvelopes(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto source = (directory / "envelope.wav").u8string();
    wav(source, Rate, 1, Rate, 440, 8000);
    check(engine.load(0, source, error), error.c_str());
    auto edit = engine.snapshot().edits[0];
    edit.fadeMs = 0;
    const auto render = [&] {
        engine.stop();
        engine.setEdit(0, edit);
        engine.trigger(0);
        std::vector<float> signal;
        std::array<float, Block * 2> block{};
        for (int i = 0; i < Rate / Block; ++i) {
            engine.render(block.data());
            for (int n = 0; n < Block; ++n)
                signal.push_back(block[2 * n]);
        }
        return signal;
    };
    const auto energy = [](const auto& signal, int first, int end) {
        double sum = 0;
        for (int i = first; i < end; ++i)
            sum += signal[i] * signal[i];
        return sum;
    };
    edit.hold = .4;
    edit.decay = .1;
    edit.sustain = .02;
    const auto held = render();
    check(energy(held, 8000, 16000) > 100 * energy(held, 22000, 30000),
          "the amplitude hold did not postpone the decay");

    edit.hold = edit.decay = 0;
    edit.sustain = 1;
    edit.pitchDepth = 12;
    edit.pitchEnvelope = {0, .5, 0, 0, .1};
    const auto pitched = render();
    int crossings = 0;
    for (int i = 1; i < 9600; ++i)
        if (pitched[i - 1] <= 0 && pitched[i] > 0)
            ++crossings;
    check(crossings >= 175 && crossings <= 177, "the pitch envelope did not sweep the voice by an octave");

    edit.pitchDepth = 0;
    edit.voiceFilter = VoiceFilter::LowPass;
    edit.cutoffHz = 70;
    edit.filterDepth = 1;
    edit.filterEnvelope = {0, .4, .06, 0, .1};
    const auto filtered = render();
    check(energy(filtered, 2000, 6000) > 20 * energy(filtered, 23000, 27000),
          "the filter envelope did not close the low-pass after its hold");
    for (float sample : filtered)
        check(std::isfinite(sample), "envelope filter produced an invalid sample");

    const auto project = (directory / "envelopes.kicklab").u8string();
    const auto kit = (directory / "envelopes.kickkit").u8string();
    check(engine.save(project, error) && engine.saveKit(kit, directory.u8string(), error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    check(engine.snapshot().edits[0].filterEnvelope.hold == .4, "project lost the filter envelope");
    engine.resetProject();
    check(engine.openKit(kit, directory.u8string(), error), error.c_str());
    const auto restored = engine.snapshot().edits[0];
    check(restored.voiceFilter == VoiceFilter::LowPass && restored.cutoffHz == 70 &&
              restored.filterDepth == 1,
          "kit lost the pad filter settings");
}

void testMetronome(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    engine.setTimeSignature(1); // 2/4
    engine.setMetronome({MetronomeMode::Both, 0, 1, .6});
    engine.setRecordArmed(true);
    engine.setPlaying(true);
    check(engine.snapshot().countInBeats == 2, "count-in did not follow the time signature");
    std::array<float, Block * 2> block{};
    const auto sounded = [&] {
        return std::any_of(block.begin(), block.end(), [](float sample) { return std::abs(sample) > .005f; });
    };
    engine.render(block.data());
    check(sounded() && engine.snapshot().step < 0, "count-in click or pre-roll transport state is incorrect");
    check(!engine.recordHit(0, -1, 16), "recording inserted a note during count-in");
    for (int n = Block; n < Rate; n += Block)
        engine.render(block.data());
    check(engine.snapshot().step < 0 && engine.snapshot().countInBeats == 0, "count-in length was incorrect");
    engine.render(block.data());
    check(sounded() && engine.snapshot().step == 0,
          "recording did not start at the first bar after count-in");
    check(engine.recordHit(0, -1, 16), "recording remained blocked after count-in");
    engine.stop();
    engine.setRecordArmed(false);
    const auto project = (directory / "metronome.kicklab").u8string();
    check(engine.save(project, error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    const auto settings = engine.snapshot().metronome;
    check(settings.mode == MetronomeMode::Both && settings.level == .6 && settings.countInBars == 1,
          "project did not restore metronome settings");
    const auto wavPath = directory / "silent-metronome-export.wav";
    check(engine.exportCurrentPatternWav(wavPath.u8string(), error), error.c_str());
    std::ifstream file(wavPath, std::ios::binary);
    file.seekg(44);
    const std::vector<char> pcm(std::istreambuf_iterator<char>(file), {});
    check(!pcm.empty() && std::all_of(pcm.begin(), pcm.end(), [](char sample) { return sample == 0; }),
          "monitoring click leaked into WAV export");
}

void testLoopHistory(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto source = (directory / "looper-history-source.wav").u8string();
    wav(source, Rate, 1, 4096, 440, 6000);
    check(engine.load(0, source, error), error.c_str());
    engine.setTimeSignature(1);
    engine.toggle(0, 0);
    const auto capture = [&](bool overdub) {
        engine.stop();
        check(engine.armLoopCapture(1, overdub, error), error.c_str());
        engine.setPlaying(true);
        std::array<float, Block * 2> samples{};
        for (int frame = 0; frame < Rate; frame += Block)
            engine.render(samples.data());
        check(engine.loopCaptureInfo().state == LoopCaptureState::Ready, "loop did not finish");
        return engine.saveLoopCapture((directory / "loop-history").u8string(), false, error);
    };
    const auto read = [](const std::string& path) {
        std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
        check(bool(file), "failed to read the saved take");
        return std::vector<char>(std::istreambuf_iterator<char>(file), {});
    };
    const auto original = read(capture(false));
    const auto overdub = read(capture(true));
    check(original != overdub, "overdub did not add to the first take");
    check(engine.stepLoopHistory(false) && engine.loopCaptureInfo().canRedo, "could not undo overdub");
    check(read(engine.saveLoopCapture((directory / "loop-history").u8string(), false, error)) == original,
          "undo did not restore the first take");
    check(engine.stepLoopHistory(true), "could not redo overdub");
    check(read(engine.saveLoopCapture((directory / "loop-history").u8string(), false, error)) == overdub,
          "redo did not restore the overdub");
    engine.stop();
    check(engine.armLoopCapture(1, true, error), error.c_str());
    engine.setPlaying(true);
    std::array<float, Block * 2> block{};
    engine.render(block.data());
    engine.cancelLoopCapture();
    check(read(engine.saveLoopCapture((directory / "loop-history").u8string(), false, error)) == overdub,
          "cancelling an incomplete overdub modified the previous take");
    engine.stop();
    check(engine.armLoopCapture(MaxCaptureBars, false, error), error.c_str());
    check(engine.loopCaptureInfo().total == Rate * MaxCaptureBars,
          "the looper did not accept sixteen measures");
    engine.clearLoopCapture();
    check(engine.loopCaptureInfo().state == LoopCaptureState::Empty && !engine.loopCaptureInfo().canUndo,
          "clearing looper did not clear capture history");
}

void testPatternLoopPoints(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    engine.setSequenceBars(4);
    engine.setSequenceLoop(1, 3);
    engine.selectSequence(1);
    engine.setSequenceBars(4);
    engine.setSequenceLoop(3, 4);
    engine.selectSequence(0);
    engine.setPlaying(true);
    std::array<float, Block * 2> block{};
    engine.render(block.data());
    check(engine.snapshot().playBar == 1 && engine.snapshot().step == 0,
          "loop did not start at its first measure");
    engine.queueSequence(1);
    for (int frames = Block; frames < 4 * Rate + Block; frames += Block)
        engine.render(block.data());
    const auto transitioned = engine.snapshot();
    check(transitioned.playing && transitioned.sequence == 1 && transitioned.playBar == 3,
          "queued pattern did not start at its own loop boundary");
    engine.stop();
    engine.selectSequence(0);

    const auto project = (directory / "loop-points.kicklab").u8string();
    check(engine.save(project, error), error.c_str());
    engine.resetProject();
    check(engine.open(project, error), error.c_str());
    const auto state = engine.snapshot();
    check(state.sequences[0].firstPlaybackBar() == 1 && state.sequences[0].endPlaybackBar() == 3,
          "project did not restore the loop points");
    const auto wavPath = directory / "loop-area.wav";
    check(engine.exportCurrentPatternWav(wavPath.u8string(), error), error.c_str());
    check(std::filesystem::file_size(wavPath) == 44 + 4ull * Rate * 6, "WAV did not render the loop range");
    engine.addSongStep(0, 1);
    const auto arrangement = directory / "whole-pattern-in-song.wav";
    check(engine.exportSongWav(arrangement.u8string(), error), error.c_str());
    check(std::filesystem::file_size(arrangement) == 44 + 8ull * Rate * 6,
          "Song ignored the full pattern length");
}

void testLongPattern(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto source = (directory / "long-pattern-tone.wav").u8string();
    wav(source, Rate, 1, 2048);
    check(engine.load(0, source, error), error.c_str());
    engine.setTempo(240);
    engine.setTimeSignature(1); // 2/4
    engine.setSequenceBars(105);
    constexpr int last = 99 * Steps;
    constexpr int previous = 98 * Steps;
    check(engine.insertStepEvent(0, previous, false), "could not edit measure 99");
    engine.setStepEvent(0, previous, {92, 100, 1, 1, -20}, false);
    engine.setTrackAutomationPoint(0, previous, TrackAutomationParameter::Level, .6);
    engine.setEffectAutomationPoint(0, 0, 0, previous, .3);
    engine.selectMelodyTrack(3);
    check(engine.insertStepEvent(60, previous + 1, true) && engine.insertStepEvent(64, previous + 1, true),
          "could not edit a polyphonic track above 64 steps");
    engine.setBarTempo(98, 120);
    check(engine.copyBar(0, 98, 0, 99), "could not copy into measure 100");
    engine.setViewBar(99);
    const auto copy = engine.snapshot();
    const auto& copied = copy.sequences[0];
    const auto* copyMelody = copied.melodyLane(3);
    check(copied.bars == 100 && copy.pattern[0][0] && copied.drumEvents[0][last].timingOffset == -20 &&
              copied.drumEvents[0][last].velocity == 92 && copied.trackAutomation[0].level[last] == 600 &&
              copied.effectAutomation[0].values[last] == 300 && copied.barTempos[99] == 120 && copyMelody &&
              copyMelody->melodyEvent(last + 1, 60) && copyMelody->melodyEvent(last + 1, 64),
          "the copy lost notes, timing, automation or tempo");
    check(engine.clearBar(0, 98), "could not clear the source measure");
    check(copy.sequences[0].drum[0][previous] && copy.sequences[0].trackAutomation[0].level[previous] == 600,
          "editing a pattern mutated an earlier snapshot");
    engine.setSequenceLoop(99, 100);
    engine.setPlaying(true);
    std::array<float, Block * 2> rendered{};
    engine.render(rendered.data());
    check(engine.snapshot().playBar == 99, "the last measure did not start playing");
    check(engine.recordHit(1, -1, 16, 85), "could not record in the last measure");
    engine.queueSequence(1);
    for (int frames = Block; frames < Rate + Block; frames += Block)
        engine.render(rendered.data());
    check(engine.snapshot().sequence == 1 && engine.snapshot().playing,
          "long pattern did not chain at its loop boundary");
    engine.stop();
    engine.selectSequence(0);
    engine.setViewBar(99);
    const auto file = (directory / "hundred-bars.kicklab").u8string();
    check(engine.save(file, error), error.c_str());
    {
        std::ifstream stream(std::filesystem::u8path(file));
        std::string tag;
        int version = 0;
        check(bool(stream >> tag >> version) && tag == "KICKLAB" && version == 30,
              "long pattern used the old project layout");
    }
    engine.resetProject();
    check(engine.open(file, error), error.c_str());
    const auto restored = engine.snapshot();
    const auto& sequence = restored.sequences[0];
    const auto* restoredMelody = sequence.melodyLane(3);
    check(restored.viewBar == 99 && !sequence.drum[0][previous] && sequence.drum[0][last] &&
              sequence.drum[1][last] && sequence.drumEvents[1][last].velocity == 85 && restoredMelody &&
              restoredMelody->melodyEvent(last + 1, 64) && sequence.trackAutomation[0].level[last] == 600 &&
              sequence.effectAutomation[0].values[last] == 300 && sequence.barTempos[99] == 120 &&
              sequence.firstPlaybackBar() == 99 && sequence.endPlaybackBar() == 100,
          "the project lost data above measure four");

    const auto loop = directory / "measure-100.wav";
    check(engine.exportCurrentPatternWav(loop.u8string(), error), error.c_str());
    check(std::filesystem::file_size(loop) == 44 + 6ull * Rate, "loop WAV omitted the final measure tempo");
    const auto song = directory / "hundred-bars-song.wav";
    engine.addSongStep(0, 1);
    check(engine.exportSongWav(song.u8string(), error), error.c_str());
    check(std::filesystem::file_size(song) == 44 + 6ull * Rate * 51, "Song WAV omitted measures beyond four");
    {
        std::ifstream stream(song, std::ios::binary);
        stream.seekg(44 + 6ull * Rate * 50);
        std::array<char, 4096> tail{};
        stream.read(tail.data(), tail.size());
        check(bool(stream) && std::any_of(tail.begin(), tail.end(), [](char value) { return value != 0; }),
              "Song WAV dropped the hit in measure 100");
    }
    engine.setSequenceBars(4);
    check(engine.save(file, error), error.c_str());
    engine.resetProject();
    check(engine.open(file, error), error.c_str());
    engine.setSequenceBars(100);
    check(engine.snapshot().sequences[0].drum[0][last], "shortening and saving discarded the hidden measure");

    for (int pattern = 1; pattern < Sequences; ++pattern) {
        engine.selectSequence(pattern);
        engine.setSequenceBars(100);
    }
    const auto full = directory / "sixteen-long-patterns.kicklab";
    check(engine.save(full.u8string(), error), error.c_str());
    check(std::filesystem::file_size(full) > 4 * 1024 * 1024,
          "fixture did not exceed the old project size cap");
    check(engine.open(full.u8string(), error), error.c_str());
    const auto fullState = engine.snapshot();
    check(std::all_of(fullState.sequences.begin(), fullState.sequences.end(),
                      [](const auto& pattern) { return pattern.bars == 100; }),
          "the reopened project lost one of its sixteen long patterns");
}

void testKickProjectImport(const std::filesystem::path& directory, const std::filesystem::path& original) {
    namespace fs = std::filesystem;
    auto engine = std::make_unique<Engine>();
    std::string error;
    std::vector<std::string> warnings;
    int examples = 0;
    for (const auto* folder : {"demos", "templates"}) {
        for (const auto& item : fs::recursive_directory_iterator(original / folder)) {
            if (item.path().extension() != ".kickPrj")
                continue;
            if (!engine->importKickProject(item.path().u8string(), error, warnings))
                throw std::runtime_error(item.path().u8string() + " : " + error);
            const auto imported = engine->snapshot();
            check(imported.tempo == 120. && imported.sequences[0].bars == 4 &&
                      imported.sequences[0].name == "gg" && imported.songLength == 0 && warnings.empty(),
                  "published empty KICK example did not open cleanly");
            ++examples;
        }
    }
    check(examples == 10, "native KICK examples missing");

    const auto projectFolder = directory / "project-from-kick";
    const auto library = directory / "import-wavs";
    fs::create_directories(projectFolder);
    fs::create_directories(library / "Nested Pack");
    const auto wave = library / "Nested Pack" / "Kick & Bass.wav";
    rampWav(wave.u8string(), 4096);
    const auto region = projectFolder / "Region.wav";
    wav(region.u8string(), Rate, 1, 4096);
    const auto project = projectFolder / "Native.kickPrj";
    const std::string contents = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<ROOT name="Fichier KICK" manufacturer="Musictribe" version="0.1">
 <FILEMANAGER id="media">
  <ASSETS><FILE id="drum-wave" path="/mnt/sd/Kit/Kick &amp; Bass.wav">
    <SLICE id="trim" loopStart="512" loopEnd="2048" reverse="1"/>
  </FILE></ASSETS>
  <AUDIO><FILE id="region" path="Region.wav"/></AUDIO>
 </FILEMANAGER>
 <TEMPOS><TEMPO bpm="120" num="4" den="4" length="4"/><TEMPO bpm="132"/></TEMPOS>
 <PROGRAMS>
  <PROGRAM id="drums" type="0" name="Drum &amp; Bass">
   <CLIPS><CLIP keyNote="36" gain="0.75"><LAYERS><LAYER source="/mnt/sd/Kit/Kick &amp; Bass.wav"/></LAYERS></CLIP></CLIPS>
  </PROGRAM>
  <PROGRAM id="keys" type="1" name="Keys">
   <CLIPS><CLIP keyNote="60" minNote="48" maxNote="71" samplePlay="2"><LAYERS><LAYER source="drum-wave"/></LAYERS></CLIP></CLIPS>
  </PROGRAM>
  <PROGRAM id="audio" type="3" name="Regions">
   <AUDIOS><CLIP source="Region.wav" startTime="48" length="192" level="100" reverse="1"/></AUDIOS>
  </PROGRAM>
  <PROGRAM id="midi" type="2" name="Instrument MIDI" midiCh="5"/>
 </PROGRAMS>
 <SEQUENCES>
  <SEQUENCE id="long" name="Formation" length="65" loopStart="64" loopEnd="65">
   <TRACK name="Kick" program="drums" level="100" pan="-0.25"><NOTELIST>
    <NOTE id="1" no="36" start="24576" length="48" velocity="99" probability="100" ratchet="2"/>
    <NOTE id="2" no="36" start="24606" length="24" velocity="75" probability="80" ratchet="1"/>
   </NOTELIST></TRACK>
  </SEQUENCE>
  <SEQUENCE id="local" name="Ailleurs" length="2" isMasterBPM="0">
   <TEMPOS><TEMPO bpm="100" num="3" den="4"/></TEMPOS>
   <TRACK name="Mélodie" program="keys"><NOTELIST>
    <NOTE id="1" no="60" start="0" length="48" velocity="90"/>
    <NOTE id="2" no="64" start="0" length="48" velocity="80"/>
   </NOTELIST></TRACK>
   <TRACK name="Audio" program="audio"><NOTELIST/></TRACK>
   <TRACK name="Externe" program="midi"><NOTELIST><NOTE id="1" no="69" start="24" length="24" velocity="101"/></NOTELIST></TRACK>
  </SEQUENCE>
 </SEQUENCES>
 <SONGS><song id="song" name="Song"><step id="long" repeat="2"/><step id="local" repeat="1"/></song></SONGS>
</ROOT>
)xml";
    const auto write = [&](const fs::path& path, const std::string& data) {
        std::ofstream out(path, std::ios::binary);
        out << data;
        check(bool(out), "could not write native project fixture");
    };
    write(project, contents);
    if (!engine->importKickProject(project.u8string(), error, warnings, library.u8string()))
        throw std::runtime_error("KICK import: " + error);
    const auto state = engine->snapshot();
    const auto& pattern = state.sequences[0];
    const auto& second = state.sequences[1];
    constexpr int first = 64 * Steps;
    check(warnings.empty() && state.programs[0].name == "Drum & Bass" && pattern.bars == 65 &&
              pattern.firstPlaybackBar() == 64 && pattern.endPlaybackBar() == 65 &&
              state.tempoAtBar(0, 64) == 132.,
          "native XML project lost its length, loop, name or tempo");
    check(pattern.drum[0][first] && pattern.drumEvents[0][first].velocity == 99 &&
              pattern.drumEvents[0][first].length == 2 && pattern.drumEvents[0][first].ratchet == 2 &&
              pattern.drumEvents[0][first + 1].timingOffset == 25 &&
              pattern.drumEvents[0][first + 1].probability == 80 && pattern.tracks[0].pan == -.25 &&
              std::abs(pattern.tracks[0].level - 100. / 127.) < .001,
          "native drum notes lost timing, dynamics, duration or mix");
    check(fs::equivalent(fs::u8path(state.paths[0]), wave) && state.layers[0][0].reverse &&
              state.edits[0].start == .125 && state.edits[0].end == .5,
          "sample relinking or source trim did not survive native import");
    const auto* melody = second.melodyLane(0);
    const auto* external = second.melodyLane(2);
    check(second.signature == 2 && second.localTempo == 100. && melody && melody->melodyEvent(0, 60) &&
              melody->melodyEvent(0, 64) && external && external->melodyEvent(1, 69) &&
              second.tracks[2].programOverride == 3 && state.programs[3].midiChannel == 5 &&
              state.songLength == 2 && state.song[0].sequence == 0 && state.song[0].repeats == 2 &&
              state.song[1].sequence == 1,
          "native notes, MIDI routing, meter or Song was not imported");
    check(second.audioRegions.size() == 1 && second.audioRegions[0].step == 2 &&
              second.audioRegions[0].length == 8 && second.tracks[1].programOverride == 2,
          "native Audio region did not follow its Program and track");
    engine->setPlaying(true);
    std::array<float, Block * 2> rendered{};
    double peak = 0.;
    for (int block = 0; block < 5; ++block) {
        engine->render(rendered.data());
        for (float sample : rendered)
            peak = std::max(peak, std::abs(double(sample)));
    }
    check(peak > .02 && engine->snapshot().playBar == 64, "the imported loop did not produce audio");
    engine->stop();

    const auto saved = projectFolder / "Native.kicklab";
    check(engine->save(saved.u8string(), error), error.c_str());
    check(engine->open(saved.u8string(), error), error.c_str());
    check(engine->snapshot().sequences[0].drum[0][first] &&
              engine->snapshot().sequences[1].audioRegions.size() == 1,
          "converted native project failed to reopen as KICK Lab");
    std::ifstream originalFile(project, std::ios::binary);
    check(std::string(std::istreambuf_iterator<char>(originalFile), {}) == contents,
          "native project source was modified");

    auto missing = contents;
    const std::string sourceName = "Kick &amp; Bass.wav";
    for (size_t pos = 0; (pos = missing.find(sourceName, pos)) != std::string::npos;)
        missing.replace(pos, sourceName.size(), "Missing.wav");
    const auto broken = projectFolder / "broken.kickPrj";
    write(broken, missing);
    check(!engine->importKickProject(broken.u8string(), error, warnings, library.u8string()) &&
              error.find("WAV introuvable") != std::string::npos &&
              error.find("Missing.wav") != std::string::npos &&
              engine->snapshot().sequences[0].drum[0][first],
          "missing native audio changed the existing session");
    write(broken, "<ROOT manufacturer=\"Musictribe\" version=\"0.1\"><SEQUENCES>");
    check(!engine->importKickProject(broken.u8string(), error, warnings, library.u8string()) &&
              engine->snapshot().sequences[0].bars == 65,
          "malformed XML changed the existing session");
}

void testWorkspaceEditingAndSlide(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto sample = (directory / "unity.wav").u8string();
    check(engine.load(0, sample, error), error.c_str());
    engine.setPadLevel(0, .35);
    engine.setInsertEffect(0, 2, InsertEffect::PurestDrive);
    engine.setInsertParameter(0, 2, 0, .62);
    engine.toggle(0, 0);
    StepEvent hit;
    hit.velocity = 86;
    hit.timingOffset = 12;
    engine.setStepEvent(0, 0, hit);
    const auto copied = engine.captureEdit({EditScope::Kit, 0});
    engine.setPlaying(true);
    engine.setGroup(1);
    check(copied && engine.applyEdit({EditScope::Kit, 1}, copied.get(), error), error.c_str());
    check(engine.snapshot().sequence == 0, "editing queued B changed the running block");
    const auto b = engine.editingSnapshot(1, 0);
    check(b.paths[0] == sample && b.edits[0].gain == .35 && b.edits[0].inserts[2].parameters[0] == .62,
          "paste kit lost its sample, mix or FX");
    check(b.sequences[1].drum[0][0] && b.sequences[1].drumEvents[0][0].velocity == 86,
          "paste kit lost the pattern event");
    auto track = engine.captureEdit({EditScope::Track, 1, 0, 0});
    check(track && engine.applyEdit({EditScope::Track, 1, 0, 4}, track.get(), error), error.c_str());
    check(engine.editingSnapshot(1, 0).sequences[1].drumEvents[4][0].timingOffset == 12,
          "track paste lost groove timing");
    check(engine.editingSnapshot(1, 0).paths[4].empty(), "track paste replaced the destination sound");

    engine.stop();
    engine.setGroup(0);
    check(engine.setPerformanceMacroTarget(0, {QLinkParameter::PadGain, 0}), "macro target unavailable");
    check(engine.setPerformanceMacro(0, .42, false, 2), "macro could not write automation");
    MacroMotion motion;
    motion.wave = MacroWave::Triangle;
    motion.rate = 2.;
    motion.depth = .3;
    motion.curve = .25;
    check(engine.setMacroMotion(0, motion), "macro could not set LFO");
    const auto macro = engine.captureEdit({EditScope::Macro, 0, 0, 0, 0, 0, -1, 0});
    check(macro && engine.applyEdit({EditScope::Macro, 0, 0, 0, 0, 0, -1, 4}, macro.get(), error),
          error.c_str());
    check(engine.applyEdit({EditScope::Macro, 0, 0, 0, 0, 0, -1, 0}, nullptr, error), error.c_str());
    const auto state = engine.snapshot();
    check(state.macroMotion[4].wave == MacroWave::Triangle && state.macroMotion[4].depth == .3 &&
              state.sequences[0].macroAutomation[4][2] == 420 &&
              state.sequences[0].macroAutomation[0].count() == 0,
          "macro paste or erase lost independent automation and LFO");

    // B has a continuous 1-second hit. H is empty. The ribbon must change the
    // audio output even when A is the active editing/playback block.
    Engine slide;
    check(slide.loadForSequence(1, 0, sample, error), error.c_str());
    slide.toggle(0, 0, 1, 0);
    check(slide.configureBlockSlide({{1, 7}, 0., true}), "B/H Slide configuration failed");
    slide.setPlaying(true);
    std::array<float, Block * 2> audio{};
    double audible = 0., muted = 0.;
    for (int block = 0; block < 15; ++block) {
        slide.render(audio.data());
        for (float value : audio)
            audible += value * value;
    }
    check(slide.setBlockSlidePosition(1.), "could not move the Slide to H");
    for (int block = 0; block < 20; ++block) {
        slide.render(audio.data());
        if (block > 12)
            for (float value : audio)
                muted += value * value;
    }
    check(audible > 1. && muted < 1e-5 && slide.snapshot().sequence == 0,
          "Slide did not mix the selected blocks");
    const auto project = (directory / "workspace-slide.kicklab").u8string();
    check(slide.save(project, error), error.c_str());
    check(slide.open(project, error), error.c_str());
    check(slide.snapshot().blockSlide.blocks == std::array<int, 2>{1, 7},
          "Slide endpoints were not restored");
}

void testPadClipboard(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto sample = (directory / "layer-low.wav").u8string();
    const auto layer = (directory / "layer-high.wav").u8string();
    check(!engine.pastePadFromClipboard(3, error), "Paste Pad accepted an empty clipboard");
    check(engine.load(0, sample, error), error.c_str());
    check(engine.loadLayer(0, 1, layer, error), error.c_str());
    engine.setLayerVelocityRange(0, 0, 1, 63);
    engine.setLayerVelocityRange(0, 1, 64, 127);
    engine.setLayerReverse(0, 1, true);
    auto edit = engine.snapshot().edits[0];
    edit.gain = .73;
    edit.pan = -.2;
    edit.attack = .004;
    edit.inserts[2] = defaultInsertState(InsertEffect::Fracture);
    engine.setEdit(0, edit);
    engine.insertStepEvent(0, 0, false);
    float block[Block * 2]{};
    engine.triggerVelocity(0, 0, 100);
    engine.render(block); // The second layer now belongs to the active player.
    check(engine.copyPadToClipboard(0), "COPY PAD could not capture A1");
    engine.setPadLevel(0, .35);

    engine.setPlaying(true);
    engine.setGroup(1);
    check(!engine.pastePadFromClipboard(3, error), "Paste Pad overwrote A during a queued switch to B");
    engine.stop();
    engine.setGroup(1);
    check(engine.load(3, layer, error), error.c_str());
    engine.insertStepEvent(3, 4, false);
    check(engine.pastePadFromClipboard(3, error), error.c_str());
    auto state = std::make_unique<Snapshot>();
    engine.snapshotInto(*state);
    check(state->group == 1 && state->layers[3][0].path == sample && state->layers[3][1].path == layer &&
              state->layers[3][1].reverse && state->layers[3][0].velocityEnd == 63 &&
              state->layers[3][1].velocityStart == 64 && state->edits[3].gain == .73 &&
              state->edits[3].pan == -.2 && state->edits[3].attack == .004 &&
              state->edits[3].inserts[2].effect == InsertEffect::Fracture,
          "Cross-Program Paste Pad lost the captured sound or edits");
    check(state->sequences[1].drum[3][4] && !state->sequences[1].drum[3][0],
          "Paste Pad altered the destination pattern");
    engine.triggerVelocity(3, 0, 100);
    engine.render(block);
    check(std::any_of(std::begin(block), std::end(block), [](float s) { return std::abs(s) > 1e-4f; }),
          "The layer that was active in A did not play in B");
    engine.setGroup(0);
    check(engine.snapshot().edits[0].gain == .35, "Pasting the captured pad changed A1");

    const auto project = (directory / "pad-clipboard.kicklab").u8string();
    check(engine.save(project, error), error.c_str());
    check(engine.open(project, error), error.c_str());
    check(!engine.pastePadFromClipboard(3, error), "Opening a project retained the old clipboard");
    engine.setGroup(1);
    check(engine.snapshot().edits[3].gain == .73, "Saving and opening lost the pasted pad");
}

void testVst3AudioBridge(const std::filesystem::path& directory) {
    const auto sample = (directory / "host-kick.wav").u8string();
    wav(sample, Rate, 1, 4096);
    auto engine = std::make_unique<Engine>();
    std::string error;
    check(engine->load(0, sample, error), error.c_str());
    auto bridge = std::make_unique<HostAudio>(*engine);
    for (double sampleRate : {44100., 48000., 96000.}) {
        bridge->prepare(sampleRate);
        std::array<float, 511> left{}, right{};
        int at = 0, firstSignal = -1;
        double peak = 0.;
        for (int pass = 0; pass < 14; ++pass) {
            const int size = pass % 2 ? 511 : 127;
            if (pass == 0)
                bridge->note(0, 36, 110, 60);
            bridge->process(left.data(), right.data(), size);
            for (int i = 0; i < size; ++i) {
                check(std::isfinite(left[i]) && std::isfinite(right[i]), "invalid host audio sample");
                peak = std::max(peak, std::abs(double(left[i])));
                if (firstSignal < 0 && std::abs(left[i]) > .001f)
                    firstSignal = at + i;
            }
            at += size;
        }
        check(bridge->latency() > 0 && firstSignal >= bridge->latency() + 55 && peak > .06,
              "variable host blocks or resampling lost the MIDI hit");
    }
    bridge->prepare(48000.);
    engine->setSequenceBars(4);
    engine->setSequenceLoop(1, 3);
    check(engine->insertStepEvent(0, 2 * Steps, false), "could not stage a host-synced note");
    bridge->clock({136., 4., 96000, true, true}, 511, true);
    std::array<float, 511> left{}, right{};
    bridge->process(left.data(), right.data(), 511);
    auto snapshot = engine->snapshot();
    check(snapshot.playing && snapshot.playBar == 2 && snapshot.step == 0 && snapshot.hostTempo == 136. &&
              snapshot.tempo == 120.,
          "host tempo or position displaced the project grid");
    bridge->clock({136., 0., 0, true, true}, 511, true);
    bridge->process(left.data(), right.data(), 511);
    snapshot = engine->snapshot();
    check(snapshot.playBar == 1 && snapshot.step == 0,
          "host seek did not restart from the pattern's loop start");
    bridge->clock({136., 0., 0, false, true}, 511, true);
    bridge->process(left.data(), right.data(), 511);
    check(!engine->snapshot().playing, "host stop received but KICK kept running");
    std::stringstream state;
    check(engine->save(state, error), error.c_str());
    check(engine->open(state, error), error.c_str());
    snapshot = engine->snapshot();
    check(snapshot.hostTempo == 0. && snapshot.tempo == 120. && snapshot.sequences[0].drum[0][2 * Steps],
          "DAW project state lost the pattern or persisted the host BPM override");
}

void testMasterAndPerformanceMacros(const std::filesystem::path& directory) {
    Engine engine;
    std::string error;
    const auto sample = (directory / "unity.wav").u8string();
    check(engine.load(0, sample, error), error.c_str());
    check(engine.load(1, sample, error), error.c_str());
    engine.setVolume(1.);
    engine.setMasterStage(MasterStage::Gain, true);
    engine.setMasterControl(MasterControl::InputGain, .7);
    engine.setMasterStage(MasterStage::Eq, true);
    engine.setMasterControl(MasterControl::Low, .65);
    engine.setMasterStage(MasterStage::Compressor, true);
    engine.setMasterStage(MasterStage::Limiter, true);
    engine.setMasterControl(MasterControl::Ceiling, 0.);
    check(engine.setPerformanceMacroTarget(0, {QLinkParameter::TrackLevel, 0}),
          "could not assign performance macro");
    check(engine.setPerformanceMacro(0, .4) && engine.capturePerformanceScene(0),
          "could not capture scene A");
    check(engine.setPerformanceMacro(0, 1.) && engine.capturePerformanceScene(1),
          "could not capture scene B");
    engine.toggle(0, 0);
    engine.toggle(1, 0);
    engine.setViewBar(0);
    engine.setPlaying(true);
    check(engine.blendPerformanceScenes(.5), "could not blend performance scenes");
    auto state = engine.snapshot();
    check(state.playing && std::abs(state.sequences[0].tracks[0].level - .7) < 1.e-9,
          "scene morph stopped transport or changed the wrong value");
    std::array<float, Block * 2> block{};
    float peak = 0.f;
    for (int count = 0; count < 64; ++count) {
        engine.render(block.data());
        for (float value : block)
            peak = std::max(peak, std::abs(value));
    }
    state = engine.snapshot();
    check(peak > .15f && peak < .252f && state.mixPeak > 1.f && state.compressorReductionDb > 0 &&
              state.masterLimiterReductionDb > 0,
          "hot master bus did not pass through EQ, compression and the independent limiter");
    const auto project = (directory / "rack-and-scenes.kicklab").u8string();
    check(engine.save(project, error), error.c_str());
    Engine restored;
    check(restored.open(project, error), error.c_str());
    state = restored.snapshot();
    check(state.masterFx.enabled == engine.snapshot().masterFx.enabled &&
              state.masterFx.values == engine.snapshot().masterFx.values,
          "project did not restore the Master rack");
    check(restored.blendPerformanceScenes(0.) &&
              std::abs(restored.snapshot().sequences[0].tracks[0].level - .4) < 1.e-9,
          "project did not restore macros and their scene values");
    const auto audio = (directory / "master-ceiling.wav").u8string();
    check(restored.exportCurrentPatternWav(audio, error), error.c_str());
    std::ifstream file(std::filesystem::u8path(audio), std::ios::binary);
    file.seekg(44);
    char data[3]{};
    int32_t ceiling = 0;
    while (file.read(data, 3)) {
        int32_t value =
            uint8_t(data[0]) | (int32_t(uint8_t(data[1])) << 8) | (int32_t(uint8_t(data[2])) << 16);
        if (value & 0x800000)
            value |= ~0xffffff;
        ceiling = std::max(ceiling, std::abs(value));
    }
    check(ceiling > 1250000 && ceiling < 2120000, "the 24-bit WAV did not use the adjustable Master ceiling");
}

void testGroupBoundaryAndEditMeasure() {
    Engine engine;
    engine.setGroup(1);
    engine.setSequenceBars(2);
    engine.setGroup(0);
    engine.setSequenceBars(4);
    engine.setViewBar(2);
    engine.setTempo(120);
    engine.setPlaying(true);
    std::array<float, Block * 2> audio{};
    engine.render(audio.data());
    engine.setGroup(1);
    for (int frames = Block; frames < 8 * Rate; frames += Block)
        engine.render(audio.data());
    auto state = engine.snapshot();
    check(state.playing && state.group == 0 && state.playBar == 3 && state.viewBar == 2,
          "queued group cut the pattern early or moved the edit measure");
    engine.render(audio.data());
    state = engine.snapshot();
    check(state.playing && state.group == 1 && state.playBar == 0 && state.step == 0,
          "queued group missed the first beat of the next cycle");
}

void testGroupAudioTransition(const std::filesystem::path& directory) {
    Engine engine;
    constexpr int tempoA = 123, tempoB = 130;
    const auto source = (directory / "transition-ramp.wav").u8string();
    rampWav(source, Rate * 3);
    std::string error;
    const auto setup = [&](int bank, int pad, int tempo, double pan) {
        engine.setGroup(bank);
        check(engine.load(pad, source, error), error.c_str());
        auto edit = engine.snapshot().edits[pad];
        edit.loopSync = true;
        edit.sourceBpm = 120;
        edit.fadeMs = 0;
        engine.setEdit(pad, edit);
        engine.setTrackPan(pad, pan);
        engine.setBarTempo(0, tempo);
        engine.toggle(pad, 0);
    };
    setup(0, 0, tempoA, -1.);
    setup(1, 1, tempoB, 1.);
    setup(7, 2, tempoA, -1.);
    engine.setGroup(0);
    engine.setPlaying(true);
    std::array<float, Block * 2> output{};
    std::vector<float> audio;
    const auto renderTo = [&](int frame) {
        while (int(audio.size() / 2) <= frame) {
            engine.render(output.data());
            audio.insert(audio.end(), output.begin(), output.end());
        }
    };
    const auto sample = [&](int frame, int channel) {
        return std::abs(audio[frame * 2 + channel]);
    };
    const auto checkTransition = [&](int boundary, int oldChannel) {
        const int nextChannel = 1 - oldChannel;
        check(sample(boundary - 1, oldChannel) > .1f && sample(boundary - 1, nextChannel) < 1e-6f,
              "new bank played early or outgoing audio was cut before the boundary");
        check(sample(boundary + 1, nextChannel) > 1e-6f,
              "incoming loop missed the first beat inside the audio block");
        check(std::abs(sample(boundary, oldChannel) - sample(boundary - 1, oldChannel)) < .002f,
              "outgoing loop clicked at the bank boundary");
        check(sample(boundary + 60, oldChannel) > .01f && sample(boundary + 128, oldChannel) < 1e-6f,
              "outgoing loop did not fade smoothly across the audio block boundary");
        check(sample(boundary + 128, nextChannel) > .001f, "incoming loop did not continue after the fade");
    };
    const double durationA = 4. * 60. * Rate / tempoA;
    const int boundaryB = int(std::lround(durationA));
    const int boundaryH = int(std::lround(durationA + 4. * 60. * Rate / tempoB));
    renderTo(0);
    engine.setGroup(1);
    renderTo(boundaryB - Block);
    check(engine.snapshot().group == 0, "bank B replaced bank A before the end of the bar");
    renderTo(boundaryB + 128);
    checkTransition(boundaryB, 0);
    auto state = engine.snapshot();
    check(state.playing && state.group == 1 && state.program == 1 && state.step == 0,
          "bank B did not start at step 1");
    engine.setGroup(7);
    renderTo(boundaryH + 128);
    checkTransition(boundaryH, 1);
    state = engine.snapshot();
    check(state.playing && state.group == 7 && state.program == 7 && state.step == 0,
          "bank H did not start at step 1");

    engine.stop();
    audio.clear();
    engine.addSongStep(0, 1);
    engine.addSongStep(1, 1);
    engine.playSong();
    renderTo(boundaryB + 128);
    checkTransition(boundaryB, 0);
    state = engine.snapshot();
    check(state.songPlaying && state.sequence == 1 && state.program == 1 && state.step == 0,
          "Song advanced to bank B without its Program");
}

int main(int argc, char** argv) {
    try {
        SurfaceState surface;
        check(surface.displays[0].parameterForKnob(3) == 3, "left display Q-Link mapping failed");
        surface.setDisplayPage(1, 1);
        check(surface.displays[1].parameterForKnob(0) == 4, "right display page mapping failed");
        surface.selectPad(11);
        check(surface.selectedPad == 11 && surface.displays[0].pad == 11 && surface.displays[1].pad == 11,
              "display did not follow selected pad");
        surface.displays[1].followsSelectedPad = false;
        surface.displays[1].pad = 3;
        surface.selectPad(5);
        check(surface.displays[0].pad == 5 && surface.displays[1].pad == 3,
              "independent display binding failed");
        surface.bindDisplayToSelectedPad(1, DisplayModule::Browser);
        check(surface.displays[1].module == DisplayModule::Browser && surface.displays[1].pad == 5 &&
                  surface.displays[1].followsSelectedPad,
              "browser did not recover from a stale independent binding");
        surface.selectPad(14);
        check(surface.displays[1].pad == 14, "browser did not follow a later pad selection");
        surface.displays[0] = {DisplayModule::Inserts, 12, 3, 2, false};
        surface.bindDisplay(0, DisplayModule::Menu);
        check(surface.displays[0].module == DisplayModule::Menu && surface.displays[0].pad == 0 &&
                  surface.displays[0].slot == 0 && surface.displays[0].page == 0 &&
                  !surface.displays[0].followsSelectedPad,
              "new screen inherited stale display binding state");
        surface.bindDisplayToSelectedPad(0, DisplayModule::Sample);
        surface.selectPad(9);
        check(surface.displays[0].module == DisplayModule::Sample && surface.displays[0].pad == 9 &&
                  surface.displays[0].followsSelectedPad,
              "Pad Edit did not recover selected-pad following");
        surface.setDisplayPage(0, 2);
        check(surface.displays[0].parameterForKnob(1) == 9, "four-knob page mapping failed");
        surface.focusDisplay(1);
        check(surface.focusedDisplay == 1, "right display focus failed");
        surface.focusDisplay(-4);
        check(surface.focusedDisplay == 0, "display focus clamp failed");
        surface.menuSelections[0] = 3;
        surface.menuSelections[1] = 6;
        surface.focusDisplay(1);
        surface.focusDisplay(0);
        check(surface.menuSelections[0] == 3 && surface.menuSelections[1] == 6,
              "display menu cursors are not independent");
        check(midiCcDelta(MidiCcMode::Relative1, 1) == 1 && midiCcDelta(MidiCcMode::Relative1, 127) == -1,
              "relative 1/127 MIDI decoding failed");
        check(midiCcDelta(MidiCcMode::Relative65, 65) == 1 && midiCcDelta(MidiCcMode::Relative65, 63) == -1,
              "relative 63/65 MIDI decoding failed");
        check(midiAbsoluteDelta(-1, 64) == 0 && midiAbsoluteDelta(64, 65) == 1 &&
                  midiAbsoluteDelta(65, 63) == -2,
              "absolute 4D wheel decoding failed");
        check(midiEncoderDelta(MidiCcMode::Absolute, -1, 0) == 0 &&
                  midiEncoderDelta(MidiCcMode::Absolute, 0, 1) == 1 &&
                  midiEncoderDelta(MidiCcMode::Absolute, 9, 8) == -1,
              "absolute encoder direction failed");
        check(midiEncoderDelta(MidiCcMode::Absolute, 127, 127) == 1 &&
                  midiEncoderDelta(MidiCcMode::Absolute, 0, 0) == -1,
              "absolute encoder stopped at an endpoint");
        check(midiEncoderDelta(MidiCcMode::Relative1, -1, 1) == 1 &&
                  midiEncoderDelta(MidiCcMode::Relative1, 1, 127) == -1,
              "1/127 encoder direction failed");
        check(midiEncoderDelta(MidiCcMode::Relative1, -1, 65) == 1 &&
                  midiEncoderDelta(MidiCcMode::Relative1, 65, 63) == -1,
              "65/63 encoder direction failed");
        for (const auto ticks : {std::array<int, 2>{1, 127}, std::array<int, 2>{65, 63}}) {
            MidiCcBinding knob{0, 70, MidiCcMode::Auto};
            int level = 42;
            const auto turn = [&](int direction) {
                for (int i = 0; i < 140; ++i)
                    level = std::clamp(level + midiDisplayKnobDelta(knob, ticks[direction]), 0, 100);
            };
            turn(0);
            check(level == 100, "repeated relative values could not reach 100 percent");
            turn(1);
            check(level == 0, "repeated relative values could not reach zero");
            turn(0);
            check(level == 100, "relative knob stalled after reversing direction");
        }
        MidiCcBinding wrappingKnob{0, 70, MidiCcMode::Auto};
        check(midiDisplayKnobDelta(wrappingKnob, 126) == 0 && midiDisplayKnobDelta(wrappingKnob, 127) == 1 &&
                  midiDisplayKnobDelta(wrappingKnob, 0) == 1 && midiDisplayKnobDelta(wrappingKnob, 127) == -1,
              "the absolute display knob reversed direction at its wrap");
        MidiCcBinding centeredKnob{0, 70, MidiCcMode::Auto};
        check(midiDisplayKnobDelta(centeredKnob, 64) == 0 && midiDisplayKnobDelta(centeredKnob, 65) == 1 &&
                  midiDisplayKnobDelta(centeredKnob, 65) == 1 &&
                  midiDisplayKnobDelta(centeredKnob, 64) == 0 && midiDisplayKnobDelta(centeredKnob, 63) == -1,
              "an initial neutral CC froze a centered relative encoder");
        MidiCcBinding sparseKnob{0, 70, MidiCcMode::Auto};
        check(midiDisplayKnobDelta(sparseKnob, 1) == 0 && midiDisplayKnobDelta(sparseKnob, 2) == 1 &&
                  midiDisplayKnobDelta(sparseKnob, 126) == 1 && midiDisplayKnobDelta(sparseKnob, 127) == 1 &&
                  midiDisplayKnobDelta(sparseKnob, 118) == -1 && !sparseKnob.wraps,
              "an absolute sweep with skipped values was mistaken for a wrap");
        MidiCcBinding boundedKnob{0, 70, MidiCcMode::Absolute};
        check(midiDisplayKnobDelta(boundedKnob, 126) == 0 && midiDisplayKnobDelta(boundedKnob, 127) == 1 &&
                  midiDisplayKnobDelta(boundedKnob, 127) == 1 &&
                  midiDisplayKnobDelta(boundedKnob, 125) == -1 &&
                  midiDisplayKnobDelta(boundedKnob, 0) == -1 && midiDisplayKnobDelta(boundedKnob, 0) == -1 &&
                  midiDisplayKnobDelta(boundedKnob, 1) == 1,
              "bounded CC did not continue at the ends or respond immediately after reversal");
        check(midiToggleButtonPress(-1, 0) && midiToggleButtonPress(0, 127) &&
                  midiToggleButtonPress(127, 0) && !midiToggleButtonPress(0, 0),
              "Maschine toggle button decoding failed");
        check(midiCommandUsesGate(MidiCommandTarget::Shift) &&
                  midiCommandUsesGate(MidiCommandTarget::Select) &&
                  !midiCommandUsesGate(MidiCommandTarget::Browser),
              "MIDI command gate classification failed");
        bool commandPressed = false;
        check(midiCommandTransition(MidiButtonMode::Toggle, -1, 0, commandPressed) && !commandPressed,
              "first zero-valued toggle press was lost");
        check(midiCommandTransition(MidiButtonMode::Toggle, 0, 127, commandPressed) && commandPressed,
              "127-valued toggle press was lost");
        check(!midiCommandTransition(MidiButtonMode::Toggle, 127, 127, commandPressed),
              "unchanged toggle value retriggered");
        check(midiCommandTransition(MidiButtonMode::Gate, 0, 127, commandPressed) && commandPressed &&
                  midiCommandTransition(MidiButtonMode::Gate, 127, 0, commandPressed) && !commandPressed,
              "gate press/release decoding failed");
        MidiPadBinding padBinding{0, 12};
        check(padBinding.matches(0, 12) && !padBinding.matches(0, 13) && !padBinding.matches(1, 12),
              "learned pad matching failed");
        SurfacePadBindings padBanks{};
        learnMidiPad(padBanks, 12, 0, 12);
        learnMidiPad(padBanks, SurfacePads, 0, 12);
        check(midiPadInBank(padBanks, 0, 0, 12) == 12 && midiPadInBank(padBanks, 1, 0, 12) == SurfacePads &&
                  inferMidiPadBank(padBanks, 0, 12) == -1,
              "overlapping Maschine pad pages lost a binding");
        learnMidiPad(padBanks, 1, 0, 12);
        check(!padBanks[12].matches(0, 12) && padBanks[SurfacePads].matches(0, 12),
              "relearning a pad changed another page");
        auto dir = std::filesystem::absolute(argc > 1 ? argv[1] : "test-output");
        std::filesystem::create_directories(dir);
        testSampleImport(dir);
        testSwingAndVariation(dir);
        testSamplingAndSong(dir);
        testSampleEditor(dir / "editor");
        testTempoAndStretch(dir);
        testClipProgram(dir);
        testBarTiming(dir);
        testMidiProgram(dir);
        testAudioRegions(dir);
        testSliceAssignment(dir);
        testCustomQLinks(dir);
        testMicroTimingAndWarp(dir);
        testTrackRoutingAndReturns(dir);
        testIndependentMelodyTracks(dir);
        testVoiceEnvelopes(dir);
        testMetronome(dir);
        testLoopHistory(dir);
        testPatternLoopPoints(dir);
        testLongPattern(dir);
        testVst3AudioBridge(dir);
        if (argc > 2)
            testKickProjectImport(dir, std::filesystem::u8path(argv[2]));
        testMelodicRecording(dir);
        testPolyphonicMelody(dir);
        testKeygroups(dir);
        testChordProgressions(dir);
        testLibraryManagement(dir);
        auto path = [&](const char* n) {
            return (dir / n).u8string();
        };
        wav(path("mono.wav"), 48000, 1, 300);
        wav(path("resample.wav"), 44100, 2, 4410);
        wav(path("long.wav"), 48000, 2, 48000);
        wav(path("unity.wav"), 48000, 2, 48000, 997, 32760);
        wav(path("layer-low.wav"), 48000, 1, 4800, 220, 1000);
        wav(path("layer-high.wav"), 48000, 1, 4800, 220, 10000);
        rampWav(path("ramp.wav"), 4800);
        wav(path("Bass_Loop_130BPM.wav"), 48000, 2, int(std::llround(48000. * 240. / 130.)));
        std::filesystem::create_directories(dir / "packs" / "industrial" / "loops");
        auto nested = (dir / "packs" / "industrial" / "loops" / "extensible.wav").u8string();
        extensibleWav(nested, 48000, 2, 4800);
        testPadClipboard(dir);
        testWorkspaceEditingAndSlide(dir);
        testMasterAndPerformanceMacros(dir);
        testGroupBoundaryAndEditMeasure();
        testGroupAudioTransition(dir);
        Engine e;
        float block[Block * 2];
        std::string error;
        e.render(block);
        for (float v : block)
            check(v == 0, "empty engine is not silent");
        check(e.preview(path("mono.wav"), error), error.c_str());
        e.render(block);
        double previewEnergy = 0;
        for (float value : block)
            previewEnergy += value * value;
        check(previewEnergy > 1e-5, "browser preview is silent");
        auto previewState = e.snapshot();
        check(previewState.paths[0].empty(), "browser preview replaced a pad sample");
        e.stopPreview();
        e.render(block);
        for (float value : block)
            check(value == 0, "browser preview did not stop");
        {
            Engine second;
            check(second.preview(path("mono.wav"), error), error.c_str());
            second.render(block);
            double energy = 0;
            for (float value : block)
                energy += value * value;
            check(energy > 1e-5, "browser preview must be connected in a second engine");
        }
        check(e.load(0, path("mono.wav"), error), error.c_str());
        e.trigger(0);
        e.render(block);
        // The short clip keeps its 2 ms anti-click fades.
        double energy = 0;
        for (int n = 0; n < Block; ++n) {
            check(block[n * 2] == block[n * 2 + 1], "mono is not duplicated");
            energy += block[n * 2] * block[n * 2];
        }
        check(energy > 1e-5, "playback is silent with short fade");
        e.render(block);
        check(block[43 * 2] == 0, "end fade is not silent at boundary");
        for (int n = 44; n < Block; ++n)
            check(block[n * 2] == 0 && block[n * 2 + 1] == 0, "stale samples after EOF");
        e.render(block);
        for (float v : block)
            check(v == 0, "one-shot does not stop");
        check(e.load(1, path("resample.wav"), error), error.c_str());
        e.trigger(1);
        int active = 0;
        for (int b = 0; b < 24; ++b) {
            e.render(block);
            for (int n = 0; n < Block; ++n)
                if (std::abs(block[n * 2]) > .00001)
                    ++active;
        }
        check(active > 4500 && active < 4801, "44.1 kHz conversion duration incorrect");
        check(e.load(2, nested, error), error.c_str());
        check(e.snapshot().paths[2] == nested, "nested WAV Extensible path was not retained");
        e.trigger(2);
        e.render(block);
        double nestedEnergy = 0;
        for (float value : block)
            nestedEnergy += value * value;
        check(nestedEnergy > 1e-5, "nested WAV Extensible file is silent");
        e.stop();
        check(e.load(0, path("long.wav"), error), error.c_str());
        e.stop();
        e.trigger(0);
        for (int b = 0; b < 200; ++b)
            e.render(block);
        check(!e.snapshot().active[0], "manual pad audition looped after WAV end");
        // Metering must report three different gain stages without inventing gain:
        // track/mix before Master, PRE after Master and final limited OUT.
        {
            Engine metered;
            check(metered.load(0, path("unity.wav"), error), error.c_str());
            auto edit = metered.snapshot().edits[0];
            edit.fadeMs = 0;
            metered.setEdit(0, edit);
            metered.setVolume(.5);
            for (int b = 0; b < 32; ++b)
                metered.render(block);
            metered.stop();
            metered.trigger(0);
            for (int b = 0; b < 32; ++b)
                metered.render(block);
            auto levels = metered.snapshot();
            check(levels.trackPeaks[0] > .95f && levels.trackPeaks[0] <= 1.001f && levels.mixPeak > .95f &&
                      levels.mixPeak <= 1.001f,
                  "unity track or MIX meter has false gain");
            check(levels.preLimiterPeak > .48f && levels.preLimiterPeak < .53f && levels.peak > .48f &&
                      levels.peak < .53f && levels.limiterReductionDb < .01f,
                  "Master fader, PRE or OUT meter has false gain");
            metered.stop();
            metered.setTrackLevel(0, .5);
            metered.trigger(0);
            for (int b = 0; b < 32; ++b)
                metered.render(block);
            levels = metered.snapshot();
            check(levels.trackPeaks[0] > .47f && levels.trackPeaks[0] < .53f && levels.mixPeak > .47f &&
                      levels.mixPeak < .53f && levels.preLimiterPeak > .23f && levels.preLimiterPeak < .28f,
                  "Track level percentage is not reflected by the meters");
        }
        {
            Engine metered;
            check(metered.load(0, path("unity.wav"), error), error.c_str());
            metered.trigger(0);
            metered.render(block);
            metered.setTrackLevel(0, .03);
            for (int i = 0; i < 12; ++i)
                metered.render(block);
            const auto level = metered.snapshot().trackMeters[0];
            check(level > .027f && level < .031f, "a three percent fader must show a small post-fader level");
            metered.setTrackLevel(0, 0.);
            metered.render(block);
            const auto silent = metered.snapshot();
            check(silent.trackMeters[0] == 0.f && silent.trackPeaks[0] == 0.f,
                  "the track meter remained lit at zero fader level");
        }
        // The MIX meter must also reveal a real overload caused by summing tracks;
        // that overload is not to be confused with either track's 100% control.
        {
            Engine summed;
            check(summed.load(0, path("unity.wav"), error), error.c_str());
            check(summed.load(1, path("unity.wav"), error), error.c_str());
            auto edit0 = summed.snapshot().edits[0], edit1 = summed.snapshot().edits[1];
            edit0.fadeMs = edit1.fadeMs = 0;
            summed.setEdit(0, edit0);
            summed.setEdit(1, edit1);
            summed.setVolume(.25);
            for (int b = 0; b < 32; ++b)
                summed.render(block);
            summed.stop();
            summed.trigger(0);
            summed.trigger(1);
            for (int b = 0; b < 32; ++b)
                summed.render(block);
            const auto levels = summed.snapshot();
            check(levels.trackPeaks[0] > .95f && levels.trackPeaks[1] > .95f && levels.mixPeak > 1.9f,
                  "summed MIX meter did not report a genuine overload");
            check(levels.preLimiterPeak > .47f && levels.preLimiterPeak < .53f &&
                      levels.limiterReductionDb < .01f,
                  "Master attenuation did not preserve headroom after a hot floating-point MIX bus");
        }
        // A named loop keeps its source tempo and follows project BPM by playback
        // speed. A 130 BPM one-bar loop must last one 120 BPM bar after sync.
        Engine synced;
        check(synced.load(0, path("Bass_Loop_130BPM.wav"), error), error.c_str());
        auto loopEdit = synced.snapshot().edits[0];
        check(loopEdit.loopSync && std::abs(loopEdit.sourceBpm - 130) < .01, "loop BPM was not detected");
        synced.setTempo(120);
        synced.trigger(0);
        int syncBlocks = 0;
        do {
            synced.render(block);
            ++syncBlocks;
        } while (synced.snapshot().active[0] && syncBlocks < 500);
        check(syncBlocks >= 374 && syncBlocks <= 376, "loop did not stretch to the project tempo");
        check(synced.save(path("loop-sync.kicklab"), error), error.c_str());
        loopEdit.loopSync = false;
        loopEdit.sourceBpm = 90;
        synced.setEdit(0, loopEdit);
        check(synced.open(path("loop-sync.kicklab"), error), error.c_str());
        check(synced.snapshot().edits[0].loopSync &&
                  std::abs(synced.snapshot().edits[0].sourceBpm - 130) < .01,
              "KICKLAB 10 did not retain loop sync");
        // The original KICK Drum Program model: four velocity/cycle/random layers,
        // three sample play types, choke groups, reverse and pad colours.
        {
            Engine drum;
            check(drum.load(0, path("layer-low.wav"), error), error.c_str());
            check(drum.loadLayer(0, 1, path("layer-high.wav"), error), error.c_str());
            drum.setLayerVelocityRange(0, 0, 1, 63);
            drum.setLayerVelocityRange(0, 1, 64, 127);
            PadEdit drumEdit = drum.snapshot().edits[0];
            drumEdit.fadeMs = 0;
            drumEdit.layerPlay = LayerPlayType::Velocity;
            drumEdit.color = 9;
            drum.setEdit(0, drumEdit);
            drum.triggerVelocity(0, 0, 20);
            drum.render(block);
            double layerLowEnergy = 0;
            for (float value : block)
                layerLowEnergy += value * value;
            drum.stop();
            drum.triggerVelocity(0, 0, 110);
            drum.render(block);
            double layerHighEnergy = 0;
            for (float value : block)
                layerHighEnergy += value * value;
            check(layerHighEnergy > layerLowEnergy * 20,
                  "velocity layer selection did not choose the high layer");
            drumEdit.layerPlay = LayerPlayType::Cycle;
            drum.setEdit(0, drumEdit);
            drum.stop();
            drum.triggerVelocity(0, 0, 100);
            drum.render(block);
            double cycleA = 0;
            for (float value : block)
                cycleA += value * value;
            drum.stop();
            drum.triggerVelocity(0, 0, 100);
            drum.render(block);
            double cycleB = 0;
            for (float value : block)
                cycleB += value * value;
            check(std::max(cycleA, cycleB) > std::min(cycleA, cycleB) * 20,
                  "cycle layer mode did not alternate layers");
            check(drum.save(path("drum-v11.kicklab"), error), error.c_str());
        }
        {
            Engine restoredDrum;
            check(restoredDrum.open(path("drum-v11.kicklab"), error), error.c_str());
            auto drumRestored = restoredDrum.snapshot();
            check(drumRestored.layers[0][0].path == path("layer-low.wav") &&
                      drumRestored.layers[0][1].path == path("layer-high.wav") &&
                      drumRestored.layers[0][0].velocityEnd == 63 &&
                      drumRestored.layers[0][1].velocityStart == 64 &&
                      drumRestored.edits[0].layerPlay == LayerPlayType::Cycle &&
                      drumRestored.edits[0].color == 9,
                  "KICKLAB 11 did not retain Drum Program layers and behaviour");
        }
        {
            Engine reverseEngine;
            check(reverseEngine.load(0, path("ramp.wav"), error), error.c_str());
            auto reverseEdit = reverseEngine.snapshot().edits[0];
            reverseEdit.fadeMs = 0;
            reverseEngine.setEdit(0, reverseEdit);
            reverseEngine.trigger(0);
            reverseEngine.render(block);
            double forwardEnergy = 0;
            for (float value : block)
                forwardEnergy += value * value;
            reverseEngine.stop();
            reverseEngine.setLayerReverse(0, 0, true);
            reverseEngine.trigger(0);
            reverseEngine.render(block);
            double backwardEnergy = 0;
            for (float value : block)
                backwardEnergy += value * value;
            check(backwardEnergy > forwardEnergy * 20,
                  "reverse layer playback did not start at the sample end");
        }
        {
            Engine playTypes;
            check(playTypes.load(0, path("long.wav"), error), error.c_str());
            auto playEdit = playTypes.snapshot().edits[0];
            playEdit.fadeMs = 0;
            playEdit.samplePlay = SamplePlayType::OneShot;
            playTypes.setEdit(0, playEdit);
            playTypes.trigger(0);
            playTypes.render(block);
            playTypes.release(0);
            playTypes.render(block);
            check(playTypes.snapshot().active[0], "one-shot incorrectly stopped on note-off");
            playTypes.stop();
            playEdit.samplePlay = SamplePlayType::NoteOn;
            playTypes.setEdit(0, playEdit);
            playTypes.trigger(0);
            playTypes.render(block);
            playTypes.release(0);
            playTypes.render(block);
            check(!playTypes.snapshot().active[0], "note-on mode ignored note-off");
            playEdit.samplePlay = SamplePlayType::NoteOff;
            playTypes.setEdit(0, playEdit);
            playTypes.trigger(0);
            playTypes.render(block);
            double beforeRelease = 0;
            for (float value : block)
                beforeRelease += value * value;
            playTypes.release(0);
            playTypes.render(block);
            double afterRelease = 0;
            for (float value : block)
                afterRelease += value * value;
            check(beforeRelease < 1e-10 && afterRelease > 1e-5, "note-off mode did not trigger on release");
        }
        {
            Engine choke;
            check(choke.load(0, path("long.wav"), error), error.c_str());
            check(choke.load(1, path("long.wav"), error), error.c_str());
            auto choke0 = choke.snapshot().edits[0], choke1 = choke.snapshot().edits[1];
            choke0.chokeGroup = 2;
            choke1.chokeGroup = 2;
            choke.setEdit(0, choke0);
            choke.setEdit(1, choke1);
            choke.trigger(0);
            choke.render(block);
            choke.trigger(1);
            choke.render(block);
            check(!choke.snapshot().active[0] && choke.snapshot().active[1],
                  "choke group did not stop the previous voice");
        }
        // Note Repeat is generated in the audio clock, not by the UI timer.
        Engine repeated;
        check(repeated.load(0, path("mono.wav"), error), error.c_str());
        repeated.setTempo(120);
        repeated.setRepeatDivision(16);
        repeated.setNoteRepeat(true);
        repeated.setRepeatVoice(0, 0, true);
        int energeticBlocks = 0;
        for (int b = 0; b < 55; ++b) {
            repeated.render(block);
            double repeatedEnergy = 0;
            for (float value : block)
                repeatedEnergy += value * value;
            if (repeatedEnergy > 1e-5)
                ++energeticBlocks;
        }
        check(energeticBlocks >= 3, "Note Repeat did not retrigger from the audio clock");
        repeated.stop();
        check(!repeated.snapshot().noteRepeat, "STOP did not clear Note Repeat");
        PadEdit preserved;
        preserved.gain = .37;
        preserved.semitones = -5;
        preserved.inserts[2] = defaultInsertState(InsertEffect::Chorus);
        e.setEdit(0, preserved);
        check(e.load(0, path("mono.wav"), error, true), error.c_str());
        auto preservedState = e.snapshot().edits[0];
        check(preservedState.gain == .37 && preservedState.semitones == -5 &&
                  preservedState.inserts[2].effect == InsertEffect::Chorus,
              "confirmed browser load reset pad editing");
        e.trigger(0);
        e.setVolume(0);
        e.render(block);
        for (float v : block)
            check(v == 0, "master mute failed");
        e.setVolume(.65);
        e.stop();
        for (int p = 0; p < Pads; ++p)
            check(e.load(p, path("long.wav"), error), error.c_str());
        for (int p = 0; p < Pads; ++p)
            e.trigger(p);
        e.render(block);
        for (float v : block)
            check(std::isfinite(v) && std::abs(v) <= MasterCeiling + 1e-6f,
                  "master limiter exceeded its -1 dBFS ceiling");
        auto gainStage = e.snapshot();
        check(gainStage.preLimiterPeak > MasterCeiling && gainStage.peak <= MasterCeiling + 1e-6f &&
                  gainStage.limiterReductionDb > 0 && gainStage.trackPeaks[1] > 0,
              "master gain staging or per-track meter did not detect the summed overload");
        e.stop();
        e.demoPattern();
        e.setTempo(120);
        e.setPlaying(true);
        e.render(block);
        e.setPlaying(false);
        int paused = e.snapshot().step;
        for (int b = 0; b < 30; ++b)
            e.render(block);
        check(e.snapshot().step == paused, "pause advances sequencer");
        e.stop();
        e.setPlaying(true);
        std::ofstream raw(std::filesystem::u8path(path("demo.f32")), std::ios::binary);
        int transitions = 0, last = -1;
        double sum = 0;
        for (int b = 0; b < 375; ++b) {
            e.render(block);
            raw.write(reinterpret_cast<const char*>(block), sizeof(block));
            for (float v : block)
                sum += v * v;
            int s = e.snapshot().step;
            if (s != last) {
                ++transitions;
                last = s;
            }
        }
        check(transitions == 16, "sequencer timing failed");
        check(sum > 1, "sequencer is silent");
        e.stop();
        // The edit page is selected by the musician and must not chase the
        // transport.  Playback can enter bar 2 while bar 1 remains editable, and
        // can wrap to bar 1 while bar 2 remains editable.
        {
            Engine editPage;
            editPage.setSequenceBars(2);
            editPage.setViewBar(0);
            editPage.setPlaying(true);
            for (int b = 0; b < 380; ++b)
                editPage.render(block);
            auto state = editPage.snapshot();
            check(state.playBar == 1 && state.viewBar == 0, "playhead stole the selected edit bar");
            editPage.setViewBar(1);
            for (int b = 0; b < 380; ++b)
                editPage.render(block);
            state = editPage.snapshot();
            check(state.playBar == 0 && state.viewBar == 1,
                  "selected edit bar did not remain independent after transport wrap");
            editPage.stop();
        }
        // Copy/Paste Bar is independent from the Program and preserves all sixteen
        // tracks plus per-event metadata, as in KICK's copyTrackBars workflow.
        {
            Engine bars;
            bars.setSequenceBars(2);
            bars.insertStepEvent(3, 1);
            bars.setStepEvent(3, 1, StepEvent{77, 66, 3, 5});
            bars.insertStepEvent(9, 14);
            bars.setPerformanceMode(PerformanceMode::Chromatic);
            bars.insertStepEvent(61, 7, true);
            bars.setStepEvent(0, 7, StepEvent{88, 55, 2, 4}, true);
            check(bars.copyBar(0, 0, 0, 1), "bar copy was rejected");
            auto copied = bars.snapshot();
            check(copied.sequences[0].drum[3][17] && copied.sequences[0].drumEvents[3][17].velocity == 77 &&
                      copied.sequences[0].drumEvents[3][17].length == 5 && copied.sequences[0].drum[9][30] &&
                      copied.sequences[0].melody[23] == 61 &&
                      copied.sequences[0].melodyEvents[23].probability == 55,
                  "bar copy lost tracks, melody or Events metadata");
            check(bars.clearBar(0, 1), "bar clear was rejected");
            copied = bars.snapshot();
            check(!copied.sequences[0].drum[3][17] && !copied.sequences[0].drum[9][30] &&
                      copied.sequences[0].melody[23] < 0 && copied.sequences[0].drum[3][1] &&
                      copied.sequences[0].melody[7] == 61,
                  "bar clear changed the source bar or retained destination events");
        }
        // Export renders the active pattern through the real engine at an exact
        // musical length. One 4/4 bar at 120 BPM is 96,000 stereo frames.
        const auto exportedPath = path("pattern-export.wav");
        check(e.exportCurrentPatternWav(exportedPath, error), error.c_str());
        std::ifstream exported(std::filesystem::u8path(exportedPath), std::ios::binary | std::ios::ate);
        check(bool(exported), "exported WAV was not created");
        check(uint64_t(exported.tellg()) == 44ull + 96000ull * 6ull,
              "exported WAV duration or 24-bit frame size is incorrect");
        exported.seekg(0);
        std::vector<char> exportedBytes(size_t(44 + 96000 * 6));
        exported.read(exportedBytes.data(), std::streamsize(exportedBytes.size()));
        check(!std::memcmp(exportedBytes.data(), "RIFF", 4) &&
                  !std::memcmp(exportedBytes.data() + 8, "WAVE", 4) &&
                  !std::memcmp(exportedBytes.data() + 36, "data", 4),
              "exported WAV header is invalid");
        bool exportedSignal = false;
        int32_t exportedPeak = 0;
        for (size_t byte = 44; byte + 2 < exportedBytes.size(); byte += 3) {
            exportedSignal = exportedSignal || exportedBytes[byte] != 0 || exportedBytes[byte + 1] != 0 ||
                             exportedBytes[byte + 2] != 0;
            int32_t sample = uint8_t(exportedBytes[byte]) | (int32_t(uint8_t(exportedBytes[byte + 1])) << 8) |
                             (int32_t(uint8_t(exportedBytes[byte + 2])) << 16);
            if (sample & 0x800000)
                sample |= ~0xffffff;
            exportedPeak = std::max(exportedPeak, std::abs(sample));
        }
        check(exportedSignal, "exported WAV is silent");
        check(exportedPeak <= int32_t(std::ceil(MasterCeiling * 8388607.)),
              "exported 24-bit WAV exceeded the -1 dBFS ceiling");
        check(!e.snapshot().playing, "WAV export left transport running");
        e.setRepeatDivision(8);
        e.setNoteRepeat(true);
        e.setPlaying(true);
        check(e.exportCurrentPatternWav(path("pattern-export-running.wav"), error), error.c_str());
        auto afterRunningExport = e.snapshot();
        check(afterRunningExport.playing && afterRunningExport.noteRepeat &&
                  afterRunningExport.repeatDivision == 8,
              "WAV export did not restore running transport and performance state");
        e.stop();
        // KICK Pad Perform / Keygroup: one sample can be played and sequenced chromatically.
        e.selectSequence(0);
        e.setSequenceBars(2);
        e.setViewBar(1);
        e.setPerformanceMode(PerformanceMode::Chromatic);
        e.setMelodicSourcePad(12);
        e.setRootNote(48);
        e.toggle(7, 3);
        auto arrangement = e.snapshot();
        check(arrangement.sequences[0].bars == 2 &&
                  arrangement.sequences[0].mode == PerformanceMode::Chromatic,
              "Pad Perform mode was not stored");
        check(arrangement.sequences[0].melody[19] == 55 && arrangement.melody[3] == 55,
              "melodic step did not retain its note");
        check(e.performanceNote(7) == 55, "chromatic pad mapping is incorrect");
        e.setPerformanceMode(PerformanceMode::Major);
        check(e.performanceNote(7) == 60, "major scale pad mapping is incorrect");
        e.setPerformanceMode(PerformanceMode::Chromatic);
        // Live REC writes the running playhead to the selected quantized grid.
        e.stop();
        e.selectSequence(15);
        e.clearPattern();
        e.setSequenceBars(1);
        e.setPerformanceMode(PerformanceMode::Drum);
        e.setPlaying(true);
        e.render(block);
        check(e.recordHit(4, -1, 16, 83), "quantized drum recording was rejected");
        check(e.snapshot().sequences[15].drum[4][0] &&
                  e.snapshot().sequences[15].drumEvents[4][0].velocity == 83,
              "quantized drum hit or velocity was not written");
        e.setPerformanceMode(PerformanceMode::Chromatic);
        e.setMelodicSourcePad(12);
        e.setRootNote(48);
        check(e.recordHit(12, 55, 16, 61), "quantized melodic recording was rejected");
        check(e.snapshot().sequences[15].melody[0] == 55 &&
                  e.snapshot().sequences[15].melodyEvents[0].velocity == 61,
              "quantized melodic note or velocity was not written");
        e.stop();
        // Original KICK Events metadata: every note stores velocity, probability,
        // ratchet and length. Probability participates in playback and all four
        // values survive a KICKLAB 12 round trip.
        {
            Engine events;
            check(events.load(0, path("long.wav"), error), error.c_str());
            events.toggle(0, 0);
            StepEvent event{72, 0, 4, 3};
            events.setStepEvent(0, 0, event);
            events.setPlaying(true);
            events.render(block);
            check(!events.snapshot().active[0], "zero-probability event was triggered");
            events.stop();
            event.probability = 100;
            events.setStepEvent(0, 0, event);
            events.setPlaying(true);
            events.render(block);
            check(events.snapshot().active[0], "enabled event was not triggered");
            events.stop();
            events.setPerformanceMode(PerformanceMode::Chromatic);
            events.setMelodicSourcePad(0);
            events.toggle(5, 3);
            events.setStepEvent(0, 3, StepEvent{49, 64, 2, 6}, true);
            check(events.save(path("events-v12.kicklab"), error), error.c_str());
        }
        {
            Engine restoredEvents;
            check(restoredEvents.open(path("events-v12.kicklab"), error), error.c_str());
            const auto restored = restoredEvents.snapshot();
            const auto drumEvent = restored.sequences[0].drumEvents[0][0],
                       melodicEvent = restored.sequences[0].melodyEvents[3];
            check(drumEvent.velocity == 72 && drumEvent.probability == 100 && drumEvent.ratchet == 4 &&
                      drumEvent.length == 3,
                  "KICKLAB 12 did not retain drum Events");
            check(melodicEvent.velocity == 49 && melodicEvent.probability == 64 &&
                      melodicEvent.ratchet == 2 && melodicEvent.length == 6,
                  "KICKLAB 12 did not retain melodic Events");
        }
        // KICK List Edit inserts, moves and removes the same note data exposed by
        // Events. Moves preserve all note properties and reject occupied targets.
        {
            Engine listEdit;
            check(listEdit.insertStepEvent(3, 2), "List Edit could not insert a drum event");
            StepEvent listed{91, 73, 3, 5};
            listEdit.setStepEvent(3, 2, listed);
            check(listEdit.moveStepEvent(3, 2, 7, 9), "List Edit could not move a drum event");
            auto state = listEdit.snapshot();
            check(!state.sequences[0].drum[3][2] && state.sequences[0].drum[7][9],
                  "List Edit drum move left the source active or lost the destination");
            const auto moved = state.sequences[0].drumEvents[7][9];
            check(moved.velocity == 91 && moved.probability == 73 && moved.ratchet == 3 && moved.length == 5,
                  "List Edit drum move lost event properties");
            check(listEdit.insertStepEvent(4, 10) && !listEdit.moveStepEvent(7, 9, 4, 10),
                  "List Edit overwrote an occupied drum destination");
            check(listEdit.deleteStepEvent(7, 9), "List Edit could not delete a drum event");
            listEdit.setPerformanceMode(PerformanceMode::Chromatic);
            check(listEdit.insertStepEvent(64, 5, true), "List Edit could not insert a melodic event");
            listEdit.setStepEvent(0, 5, StepEvent{66, 88, 2, 7}, true);
            check(listEdit.moveStepEvent(0, 5, 69, 11, true), "List Edit could not move a melodic event");
            state = listEdit.snapshot();
            check(state.sequences[0].melody[5] < 0 && state.sequences[0].melody[11] == 69 &&
                      state.sequences[0].melodyEvents[11].length == 7,
                  "List Edit melodic move lost the note or metadata");
            check(listEdit.deleteStepEvent(0, 11, true), "List Edit could not delete a melodic event");
        }
        // Next Sequence waits for the complete sequence boundary.
        e.selectSequence(1);
        e.clearPattern();
        e.setSequenceBars(1);
        e.setPerformanceMode(PerformanceMode::Drum);
        e.toggle(0, 0);
        e.selectSequence(2);
        e.clearPattern();
        e.setSequenceBars(1);
        e.setPerformanceMode(PerformanceMode::Drum);
        e.toggle(1, 0);
        e.selectSequence(1);
        e.setPlaying(true);
        e.queueSequence(2);
        for (int b = 0; b < 400; ++b)
            e.render(block);
        arrangement = e.snapshot();
        check(arrangement.sequence == 2 && arrangement.queuedSequence == -1,
              "queued sequence did not switch at the boundary");
        e.stop();
        // Song chains complete sequences and honours repetitions.
        e.clearSong();
        e.addSongStep(1, 1);
        e.addSongStep(2, 2);
        e.playSong();
        for (int b = 0; b < 400; ++b)
            e.render(block);
        arrangement = e.snapshot();
        check(arrangement.songPlaying && arrangement.songPosition == 1 && arrangement.sequence == 2,
              "Song did not advance to its second step");
        for (int b = 0; b < 400; ++b)
            e.render(block);
        arrangement = e.snapshot();
        check(arrangement.songPosition == 1 && arrangement.songRepeat == 1,
              "Song repetition counter is incorrect");
        for (int b = 0; b < 400; ++b)
            e.render(block);
        arrangement = e.snapshot();
        check(!arrangement.playing && !arrangement.songPlaying && arrangement.songPosition == -1,
              "Song did not stop after its arrangement");
        // KICKLAB 5 keeps all sequences, melodic notes and Song data.
        e.selectSequence(0);
        e.setViewBar(1);
        check(e.save(path("pattern.kicklab"), error), error.c_str());
        e.clearPattern();
        check(e.open(path("pattern.kicklab"), error), error.c_str());
        e.setViewBar(0);
        check(e.snapshot().pattern[0][0] && e.snapshot().pattern[1][4], "pattern roundtrip failed");
        arrangement = e.snapshot();
        check(arrangement.sequences[0].bars == 2 &&
                  arrangement.sequences[0].mode == PerformanceMode::Chromatic &&
                  arrangement.sequences[0].sourcePad == 12 && arrangement.sequences[0].rootNote == 48,
              "sequence settings roundtrip failed");
        check(arrangement.sequences[0].melody[19] == 55 && arrangement.sequences[1].drum[0][0] &&
                  arrangement.sequences[2].drum[1][0],
              "multi-sequence roundtrip failed");
        check(arrangement.songLength == 2 && arrangement.song[0].sequence == 1 &&
                  arrangement.song[0].repeats == 1 && arrangement.song[1].sequence == 2 &&
                  arrangement.song[1].repeats == 2,
              "Song roundtrip failed");
        // A-H are complete linked blocks: each one recalls an independent kit and
        // pattern, and a running change waits for the current pattern boundary.
        Engine linked;
        check(linked.load(0, path("long.wav"), error), error.c_str());
        linked.toggle(0, 0);
        linked.setGroup(1);
        check(linked.snapshot().group == 1 && linked.snapshot().sequence == 1 &&
                  !linked.snapshot().pattern[0][0],
              "block B reused block A steps");
        check(linked.load(1, path("mono.wav"), error), error.c_str());
        linked.toggle(1, 4);
        linked.setGroup(0);
        check(linked.snapshot().group == 0 && linked.snapshot().sequence == 0 &&
                  linked.snapshot().pattern[0][0] && !linked.snapshot().pattern[1][4] &&
                  !linked.snapshot().paths[0].empty() && linked.snapshot().paths[1].empty(),
              "block A kit or pattern was not restored");
        linked.setPlaying(true);
        linked.setGroup(1);
        auto queuedBlock = linked.snapshot();
        check(queuedBlock.playing && queuedBlock.group == 0 && queuedBlock.queuedGroup == 1 &&
                  queuedBlock.queuedSequence == 1,
              "running A-H change stopped or switched early");
        for (int b = 0; b < 400; ++b)
            linked.render(block);
        auto switchedBlock = linked.snapshot();
        check(switchedBlock.playing && switchedBlock.group == 1 && switchedBlock.sequence == 1 &&
                  switchedBlock.queuedGroup == -1 && switchedBlock.pattern[1][4] &&
                  switchedBlock.paths[0].empty() && !switchedBlock.paths[1].empty(),
              "queued A-H kit/pattern did not switch at the boundary");
        linked.stop();
        linked.copySequence(1, 2);
        linked.setGroup(2);
        check(linked.snapshot().pattern[1][4], "Duplicate pattern copy failed");
        // KICKLAB 10 separates reusable Programs from patterns. Copying a pattern
        // preserves the destination Program, while assigning a Program makes its
        // kit immediately reusable by another pattern.
        Engine programs;
        check(programs.load(0, path("long.wav"), error), error.c_str());
        programs.toggle(0, 0);
        programs.setProgramColorModes(EmptyPadColorMode::Dim, PadOffColorMode::Off, PadOnColorMode::Full);
        const int copiedProgram = programs.duplicateProgram(0, "Industrial Copy");
        check(copiedProgram == 8, "Program duplication did not use the first free slot");
        check(programs.snapshot().programs[copiedProgram].emptyPadColor == EmptyPadColorMode::Dim &&
                  programs.snapshot().programs[copiedProgram].padOffColor == PadOffColorMode::Off &&
                  programs.snapshot().programs[copiedProgram].padOnColor == PadOnColorMode::Full,
              "Program duplication lost Color Editor modes");
        check(programs.assignProgramToSequence(1, copiedProgram),
              "Program could not be assigned to pattern B");
        programs.setGroup(1);
        auto programB = programs.snapshot();
        check(programB.program == copiedProgram && programB.paths[0] == path("long.wav") &&
                  !programB.pattern[0][0],
              "pattern B did not recall its assigned Program independently");
        programs.copySequence(0, 1);
        programs.setGroup(1);
        programB = programs.snapshot();
        check(programB.sequences[1].program == copiedProgram && programB.pattern[0][0],
              "copying a pattern also replaced its Program link");
        check(!programs.deleteProgram(copiedProgram), "a referenced Program was deleted");
        const int emptyProgram = programs.createProgram("Temporary");
        check(emptyProgram == 9 && programs.renameProgram(emptyProgram, "Temporary Renamed") &&
                  programs.deleteProgram(emptyProgram),
              "Program create/rename/delete lifecycle failed");
        check(programs.save(path("programs-v14.kicklab"), error), error.c_str());
        programs.resetProject();
        check(programs.open(path("programs-v14.kicklab"), error), error.c_str());
        auto restoredProgram = programs.snapshot();
        check(restoredProgram.program == copiedProgram &&
                  restoredProgram.sequences[1].program == copiedProgram &&
                  restoredProgram.programs[copiedProgram].used &&
                  restoredProgram.programs[copiedProgram].name == "Industrial Copy" &&
                  restoredProgram.paths[0] == path("long.wav") &&
                  restoredProgram.programs[copiedProgram].emptyPadColor == EmptyPadColorMode::Dim &&
                  restoredProgram.programs[copiedProgram].padOffColor == PadOffColorMode::Off &&
                  restoredProgram.programs[copiedProgram].padOnColor == PadOnColorMode::Full,
              "KICKLAB 14 Program metadata, Color Editor, link or kit did not roundtrip");
        // The final KICK edit workflow copies or deletes complete Program pads and
        // erases only the requested sequence/track/time range.
        {
            Engine editOps;
            check(editOps.load(2, path("layer-low.wav"), error), error.c_str());
            check(editOps.loadLayer(2, 1, path("layer-high.wav"), error), error.c_str());
            editOps.setLayerVelocityRange(2, 0, 1, 63);
            editOps.setLayerVelocityRange(2, 1, 64, 127);
            auto sourceEdit = editOps.snapshot().edits[2];
            sourceEdit.gain = .42;
            sourceEdit.color = 10;
            sourceEdit.inserts[2] = defaultInsertState(InsertEffect::Fracture);
            editOps.setEdit(2, sourceEdit);
            check(editOps.copyProgramPad(2, 7, error), error.c_str());
            auto copied = editOps.snapshot();
            check(copied.layers[7][0].path == path("layer-low.wav") &&
                      copied.layers[7][1].path == path("layer-high.wav") &&
                      copied.layers[7][0].velocityEnd == 63 && copied.layers[7][1].velocityStart == 64 &&
                      copied.edits[7].gain == .42 && copied.edits[7].color == 10 &&
                      copied.edits[7].inserts[2].effect == InsertEffect::Fracture,
                  "Copy Pad lost layers or Program pad settings");
            sourceEdit.color = 1;
            editOps.setEdit(2, sourceEdit);
            check(editOps.snapshot().edits[7].color == 10, "copied pad still shared source settings");
            check(editOps.deleteProgramPad(7), "Delete Pad rejected a populated destination");
            auto deleted = editOps.snapshot();
            check(deleted.paths[7].empty() && !deleted.layers[7][0].loaded && !deleted.layers[7][1].loaded &&
                      deleted.names[7] == "Vide" && deleted.edits[7].gain == 1 &&
                      deleted.edits[7].color == 3 && deleted.edits[7].inserts[2].effect == InsertEffect::None,
                  "Delete Pad retained sample data or Program pad settings");
            editOps.setSequenceBars(2);
            editOps.setPerformanceMode(PerformanceMode::Drum);
            editOps.insertStepEvent(4, 1, false);
            editOps.insertStepEvent(4, 8, false);
            editOps.insertStepEvent(4, 20, false);
            editOps.setStepEvent(4, 8, StepEvent{75, 84, 3, 6});
            check(editOps.eraseNotes(0, 4, 4, 15) == 1, "Erase Notes removed the wrong drum event count");
            auto erased = editOps.snapshot();
            check(erased.sequences[0].drum[4][1] && !erased.sequences[0].drum[4][8] &&
                      erased.sequences[0].drum[4][20] && erased.sequences[0].drumEvents[4][8].velocity == 127,
                  "Erase Notes changed events outside its drum range or retained metadata");
            editOps.selectSequence(1);
            editOps.setPerformanceMode(PerformanceMode::Chromatic);
            editOps.toggle(5, 2);
            editOps.toggle(7, 12);
            check(editOps.eraseNotes(1, 0, 0, 5) == 1, "Erase Notes removed the wrong melodic event count");
            erased = editOps.snapshot();
            check(erased.sequences[1].melody[2] < 0 && erased.sequences[1].melody[12] >= 0,
                  "Erase Notes changed melodic events outside its range");
        }
        // Maschine-style A-H groups keep independent samples and pad settings while
        // reusing the same sixteen active AudIO voices.
        e.setGroup(1);
        check(e.snapshot().group == 1 && e.snapshot().paths[0].empty(), "new group was not empty");
        check(e.load(0, path("mono.wav"), error), error.c_str());
        PadEdit groupEdit;
        groupEdit.gain = .23;
        groupEdit.semitones = 5;
        e.setEdit(0, groupEdit);
        e.setGroup(0);
        check(e.snapshot().group == 0 && !e.snapshot().paths[0].empty() && e.snapshot().edits[0].gain != .23,
              "group A was not restored");
        e.setGroup(1);
        check(e.snapshot().paths[0] == path("mono.wav") && e.snapshot().edits[0].gain == .23 &&
                  e.snapshot().edits[0].semitones == 5,
              "group B was not restored");
        check(e.save(path("groups.kicklab"), error), error.c_str());
        e.setGroup(2);
        check(e.load(0, path("resample.wav"), error), error.c_str());
        check(e.open(path("groups.kicklab"), error), error.c_str());
        check(e.snapshot().group == 1 && e.snapshot().paths[0] == path("mono.wav") &&
                  e.snapshot().edits[0].gain == .23,
              "pad group active roundtrip failed");
        e.setGroup(0);
        check(!e.snapshot().paths[0].empty(), "pad group A roundtrip failed");
        // A KICKKIT is the reusable Drum Program only: it recalls the current
        // sixteen-pad kit and its edits, but never the pattern or another A-H kit.
        const auto sampleRoot = dir / "sample-library";
        std::filesystem::create_directories(sampleRoot / "Kicks");
        const auto kitSample = (sampleRoot / "Kicks" / "Personal Kick.wav").u8string();
        wav(kitSample, 48000, 1, 1200);
        Engine kits;
        kits.toggle(3, 5);
        check(kits.load(0, kitSample, error), error.c_str());
        PadEdit kitEdit;
        kitEdit.gain = .41;
        kitEdit.pan = -.35;
        kitEdit.mute = true;
        kitEdit.semitones = -4;
        kitEdit.attack = .17;
        kitEdit.inserts[2] = defaultInsertState(InsertEffect::Fracture);
        kitEdit.inserts[2].parameters[1] = .73;
        kits.setEdit(0, kitEdit);
        kits.setProgramPadColor(0, 11);
        kits.setProgramColorModes(EmptyPadColorMode::Dim, PadOffColorMode::Off, PadOnColorMode::Full);
        kits.setGroup(1);
        check(kits.load(1, path("mono.wav"), error), error.c_str());
        kits.setGroup(0);
        const auto kitPath = path("personal.kickkit");
        check(kits.saveKit(kitPath, sampleRoot.u8string(), error), error.c_str());
        {
            std::ifstream saved(std::filesystem::u8path(kitPath));
            std::string text((std::istreambuf_iterator<char>(saved)), {});
            check(text.find("KICKKIT 4") != std::string::npos &&
                      text.find("COLOURS 1 0 2") != std::string::npos &&
                      text.find("Kicks/Personal Kick.wav") != std::string::npos &&
                      text.find(sampleRoot.u8string()) == std::string::npos,
                  "kit did not store Color Editor state or a portable sample-relative path");
        }
        check(kits.load(0, path("long.wav"), error), error.c_str());
        PadEdit changedKitEdit;
        changedKitEdit.gain = 1.7;
        kits.setEdit(0, changedKitEdit);
        kits.setProgramPadColor(0, 2);
        kits.setProgramColorModes(EmptyPadColorMode::Off, PadOffColorMode::Dim, PadOnColorMode::Velocity);
        check(kits.openKit(kitPath, sampleRoot.u8string(), error), error.c_str());
        auto restoredKit = kits.snapshot();
        const auto& restoredKitInfo = restoredKit.programs[restoredKit.program];
        check(restoredKit.paths[0] == std::filesystem::absolute(std::filesystem::u8path(kitSample))
                                          .lexically_normal()
                                          .u8string() &&
                  restoredKit.edits[0].gain == .41 && restoredKit.edits[0].pan == -.35 &&
                  restoredKit.edits[0].mute && restoredKit.edits[0].semitones == -4 &&
                  restoredKit.edits[0].color == 11 &&
                  restoredKit.edits[0].inserts[2].effect == InsertEffect::Fracture &&
                  restoredKit.edits[0].inserts[2].parameters[1] == .73 &&
                  restoredKitInfo.emptyPadColor == EmptyPadColorMode::Dim &&
                  restoredKitInfo.padOffColor == PadOffColorMode::Off &&
                  restoredKitInfo.padOnColor == PadOnColorMode::Full,
              "kit sample, Color Editor or pad settings roundtrip failed");
        check(restoredKit.pattern[3][5], "loading a kit changed the active pattern");
        kits.setGroup(1);
        check(kits.snapshot().paths[1] == path("mono.wav"), "loading a kit changed another A-H block");
        kits.setGroup(0);
        std::filesystem::rename(sampleRoot / "Kicks" / "Personal Kick.wav",
                                sampleRoot / "Kicks" / "Missing.wav");
        const auto beforeMissing = kits.snapshot().paths[0];
        check(!kits.openKit(kitPath, sampleRoot.u8string(), error), "kit with a missing WAV was accepted");
        check(kits.snapshot().paths[0] == beforeMissing, "failed kit load modified the current kit");
        std::filesystem::rename(sampleRoot / "Kicks" / "Missing.wav",
                                sampleRoot / "Kicks" / "Personal Kick.wav");
        // The original KICK Pad Mixer belongs to the Program, independently of
        // Track Mixer data. Pad Mute is immediate and follows shared mute groups.
        {
            Engine padMix;
            check(padMix.load(0, path("long.wav"), error), error.c_str());
            check(padMix.load(1, path("long.wav"), error), error.c_str());
            padMix.setPadLevel(0, .6);
            padMix.setPadPan(0, -1);
            padMix.trigger(0);
            padMix.render(block);
            double leftPad = 0, rightPad = 0;
            for (int n = 0; n < Block; ++n) {
                leftPad += std::abs(block[n * 2]);
                rightPad += std::abs(block[n * 2 + 1]);
            }
            check(leftPad > 0 && rightPad < leftPad * 1e-8, "Program pad pan is not audible");
            auto first = padMix.snapshot().edits[0], second = padMix.snapshot().edits[1];
            first.chokeGroup = 4;
            second.chokeGroup = 4;
            padMix.setEdit(0, first);
            padMix.setEdit(1, second);
            padMix.setPadMute(0, true);
            auto mutedPads = padMix.snapshot();
            check(mutedPads.edits[0].mute && mutedPads.edits[1].mute,
                  "Pad Mute group did not follow the original KICK grouping");
            padMix.stop();
            padMix.trigger(0);
            padMix.render(block);
            double mutedPadEnergy = 0;
            for (float value : block)
                mutedPadEnergy += std::abs(value);
            check(mutedPadEnergy < 1e-8, "Program Pad Mute is not audible");
            check(padMix.save(path("pad-mixer-v14.kicklab"), error), error.c_str());
        }
        {
            Engine restoredPadMix;
            check(restoredPadMix.open(path("pad-mixer-v14.kicklab"), error), error.c_str());
            const auto padMixState = restoredPadMix.snapshot();
            check(padMixState.edits[0].gain == .6 && padMixState.edits[0].pan == -1 &&
                      padMixState.edits[0].mute && padMixState.edits[1].mute,
                  "KICKLAB 14 did not retain Pad Mixer or Pad Mute state");
        }
        // KICK Track Mixer state is audible, sequence-local and persisted by KICKLAB 8.
        e.stop();
        e.selectSequence(0);
        e.clearPattern();
        e.setPerformanceMode(PerformanceMode::Drum);
        e.toggle(0, 0);
        e.selectTrack(0);
        e.setTrackLevel(0, .5);
        e.setTrackPan(0, -1);
        e.setTrackMute(0, false);
        e.setTrackSolo(0, true);
        e.setTrackArmed(0, true);
        e.setTrackProgram(0, ProgramType::Drum);
        e.setPlaying(true);
        e.render(block);
        double leftTrack = 0, rightTrack = 0;
        for (int n = 0; n < Block; ++n) {
            leftTrack += std::abs(block[n * 2]);
            rightTrack += std::abs(block[n * 2 + 1]);
        }
        check(leftTrack > 0 && rightTrack < leftTrack * 1e-8, "track pan is not audible");
        e.stop();
        e.setTrackMute(0, true);
        e.setPlaying(true);
        e.render(block);
        double mutedTrack = 0;
        for (float value : block)
            mutedTrack += std::abs(value);
        check(mutedTrack < 1e-8, "track mute is not audible");
        e.stop();
        e.setTrackMute(0, false);
        check(e.save(path("tracks.kicklab"), error), error.c_str());
        e.setTrackLevel(0, 1);
        e.setTrackPan(0, 0);
        e.setTrackSolo(0, false);
        e.setTrackArmed(0, false);
        check(e.open(path("tracks.kicklab"), error), error.c_str());
        auto trackState = e.snapshot();
        check(trackState.selectedTrack == 0 && trackState.sequences[0].tracks[0].level == .5 &&
                  trackState.sequences[0].tracks[0].pan == -1 && trackState.sequences[0].tracks[0].solo &&
                  trackState.sequences[0].tracks[0].armed,
              "KICKLAB 8 track state roundtrip failed");
        // KICK Track Automation is sequence-local, copied with a bar and applied
        // as a non-destructive override of the Track Mixer base value.
        {
            Engine automation;
            check(automation.load(0, path("long.wav"), error), error.c_str());
            automation.toggle(0, 0);
            automation.setTrackLevel(0, 1);
            automation.setTrackAutomationPoint(0, 0, TrackAutomationParameter::Level, 0);
            automation.setTrackAutomationPoint(0, 0, TrackAutomationParameter::Pan, 1);
            automation.setPlaying(true);
            double silent = 0;
            for (int b = 0; b < 8; ++b) {
                automation.render(block);
                for (float value : block)
                    silent += std::abs(value);
            }
            check(silent < 1e-8, "track level automation was not applied at the first step");
            automation.stop();
            automation.clearTrackAutomationPoint(0, 0, TrackAutomationParameter::Level);
            automation.setPlaying(true);
            double audible = 0;
            for (int b = 0; b < 8; ++b) {
                automation.render(block);
                for (float value : block)
                    audible += std::abs(value);
            }
            check(audible > 1e-4, "clearing track automation did not restore the mixer base value");
            automation.stop();
            automation.setTrackAutomationPoint(0, 3, TrackAutomationParameter::Level, .37);
            automation.setTrackAutomationPoint(0, 3, TrackAutomationParameter::Pan, .2);
            check(automation.copyBar(0, 0, 1, 1), "automation bar copy failed");
            auto copiedAutomation = automation.snapshot();
            check(copiedAutomation.sequences[1].trackAutomation[0].level[19] == 370 &&
                      copiedAutomation.sequences[1].trackAutomation[0].pan[19] == 200,
                  "bar copy lost track automation");
            check(automation.save(path("automation-v15.kicklab"), error), error.c_str());
        }
        {
            Engine restoredAutomation;
            check(restoredAutomation.open(path("automation-v15.kicklab"), error), error.c_str());
            const auto restored = restoredAutomation.snapshot();
            check(restored.sequences[0].trackAutomation[0].level[3] == 370 &&
                      restored.sequences[0].trackAutomation[0].pan[3] == 200 &&
                      restored.sequences[1].trackAutomation[0].level[19] == 370,
                  "KICKLAB 15 did not retain Track Automation");
        }
        // Effect automation is sparse, pattern-local and copied with a bar. It
        // overrides the Program value only while transport is running.
        {
            wav(path("high-auto.wav"), 48000, 2, 48000, 8000, 26000);
            Engine fxAutomation;
            check(fxAutomation.load(0, path("high-auto.wav"), error), error.c_str());
            auto fxEdit = fxAutomation.snapshot().edits[0];
            fxEdit.fadeMs = 0;
            fxEdit.inserts[0] = defaultInsertState(InsertEffect::Lowpass);
            fxEdit.inserts[0].bypass = false;
            fxEdit.inserts[0].parameters[0] = 1;
            fxAutomation.setEdit(0, fxEdit);
            fxAutomation.toggle(0, 0);
            fxAutomation.setEffectAutomationPoint(0, 0, 0, 0, .05);
            fxAutomation.setPlaying(true);
            double automatedEnergy = 0;
            for (int b = 0; b < 8; ++b) {
                fxAutomation.render(block);
                for (float value : block)
                    automatedEnergy += value * value;
            }
            fxAutomation.stop();
            fxAutomation.clearEffectAutomationPoint(0, 0, 0, 0);
            fxAutomation.setPlaying(true);
            double baseEnergy = 0;
            for (int b = 0; b < 8; ++b) {
                fxAutomation.render(block);
                for (float value : block)
                    baseEnergy += value * value;
            }
            fxAutomation.stop();
            check(baseEnergy > automatedEnergy * 2, "effect automation was not applied to the render chain");
            fxAutomation.setEffectAutomationPoint(0, 0, 0, 3, .42);
            check(fxAutomation.copyBar(0, 0, 1, 1), "effect automation bar copy failed");
            auto copiedFx = fxAutomation.snapshot();
            check(copiedFx.sequences[0].effectAutomation[0].values[3] == 420 &&
                      copiedFx.sequences[1].effectAutomation[0].values[19] == 420,
                  "bar copy lost effect automation");
            check(fxAutomation.save(path("automation-v16.kicklab"), error), error.c_str());
        }
        {
            Engine restoredFxAutomation;
            check(restoredFxAutomation.open(path("automation-v16.kicklab"), error), error.c_str());
            const auto restored = restoredFxAutomation.snapshot();
            check(restored.sequences[0].effectAutomation[0].pad == 0 &&
                      restored.sequences[0].effectAutomation[0].slot == 0 &&
                      restored.sequences[0].effectAutomation[0].parameter == 0 &&
                      restored.sequences[0].effectAutomation[0].values[3] == 420 &&
                      restored.sequences[1].effectAutomation[0].values[19] == 420,
                  "KICKLAB 16 did not retain Effect Automation");
        }
        {
            std::ofstream f(std::filesystem::u8path(path("broken.wav")), std::ios::binary);
            f << "RIFF";
        }
        check(!e.load(0, path("broken.wav"), error), "truncated WAV accepted");
        {
            std::ofstream f(std::filesystem::u8path(path("bad.kicklab")));
            f << "INVALID";
        }
        check(!e.open(path("bad.kicklab"), error), "invalid project accepted");
        {
            std::ofstream f(std::filesystem::u8path(path("sparse.kicklab")));
            f << "KICKLAB 1\n120 0.65\n";
            for (int p = 0; p < Pads; ++p)
                f << 0 << ' ' << std::quoted(p == 0 ? path("long.wav") : std::string{}) << '\n';
        }
        check(e.open(path("sparse.kicklab"), error), error.c_str());
        check(e.snapshot().paths[1].empty(), "loading sparse project retained old clip");
        // Trim, pitch and fades use actual rendered samples, not UI metadata.
        PadEdit edit;
        edit.start = .25;
        edit.end = .5;
        edit.fadeMs = 0;
        e.setEdit(0, edit);
        e.stop();
        e.trigger(0);
        int nonzero = 0;
        for (int b = 0; b < 60; ++b) {
            e.render(block);
            for (int n = 0; n < Block; ++n) {
                if (std::abs(block[n * 2]) > 1e-5)
                    ++nonzero;
                if (b * Block + n >= 12000)
                    check(block[n * 2] == 0, "trim leaked beyond end");
            }
        }
        check(nonzero > 11500 && nonzero < 12001, "trim duration incorrect");
        edit.start = 0;
        edit.end = 1;
        edit.semitones = 12;
        e.setEdit(0, edit);
        e.stop();
        e.trigger(0);
        int crossings = 0;
        float previous = 0;
        for (int b = 0; b < 100; ++b) {
            e.render(block);
            for (int n = 0; n < Block; ++n) {
                float v = block[n * 2];
                if (previous <= 0 && v > 1e-5)
                    ++crossings;
                previous = v;
                if (b * Block + n >= 24000)
                    check(v == 0, "pitch octave duration incorrect");
            }
        }
        check(crossings >= 438 && crossings <= 442, "octave pitch does not double frequency");
        edit.semitones = 0;
        e.setEdit(0, edit);
        e.stop();
        e.triggerPitch(0, 12);
        crossings = 0;
        previous = 0;
        for (int b = 0; b < 100; ++b) {
            e.render(block);
            for (int n = 0; n < Block; ++n) {
                float v = block[n * 2];
                if (previous <= 0 && v > 1e-5)
                    ++crossings;
                previous = v;
            }
        }
        check(crossings >= 438 && crossings <= 442, "per-note Pad Perform pitch is incorrect");
        wav(path("high.wav"), 48000, 2, 48000, 8000, 26000);
        auto measure = [&](const PadEdit& settings) {
            check(e.load(0, path("high.wav"), error), error.c_str());
            e.setEdit(0, settings);
            e.stop();
            e.trigger(0);
            std::vector<float> result;
            for (int b = 0; b < 96; ++b) {
                e.render(block);
                if (b >= 32)
                    result.insert(result.end(), block, block + Block * 2);
            }
            return result;
        };
        PadEdit dry;
        dry.fadeMs = 0;
        auto clean = measure(dry);
        double dryEnergy = 0;
        for (float v : clean)
            dryEnergy += v * v;
        auto half = dry;
        half.gain = .5;
        auto halfSignal = measure(half);
        double halfEnergy = 0;
        for (float v : halfSignal)
            halfEnergy += v * v;
        check(std::abs(halfEnergy / dryEnergy - .25) < 1e-5, "per-pad gain is incorrect");
        auto muted = dry;
        muted.gain = 0;
        auto silence = measure(muted);
        double muteEnergy = 0;
        for (float v : silence)
            muteEnergy += v * v;
        check(muteEnergy < dryEnergy * 1e-12, "per-pad mute leaves audible signal");
        auto filtered = dry;
        filtered.inserts[0].bypass = false;
        filtered.inserts[0].parameters[0] = .1;
        auto low = measure(filtered);
        double lowEnergy = 0;
        for (float v : low)
            lowEnergy += v * v;
        check(lowEnergy < dryEnergy * .2, "Airwindows lowpass does not attenuate highs");
        auto saturated = dry;
        saturated.inserts[1].bypass = false;
        saturated.inserts[1].parameters[0] = 1;
        auto drive = measure(saturated);
        double changed = 0;
        for (size_t i = 0; i < clean.size(); ++i) {
            check(std::isfinite(drive[i]), "drive output is not finite");
            changed += std::pow(clean[i] - drive[i], 2);
        }
        check(changed > dryEnergy * .0001, "Airwindows drive does not change waveform");
        auto lowThenDrive = dry;
        lowThenDrive.inserts[0].bypass = false;
        lowThenDrive.inserts[0].parameters[0] = .35;
        lowThenDrive.inserts[1].bypass = false;
        lowThenDrive.inserts[1].parameters[0] = 1;
        auto firstOrder = measure(lowThenDrive);
        auto driveThenLow = dry;
        driveThenLow.inserts[0] = lowThenDrive.inserts[1];
        driveThenLow.inserts[1] = lowThenDrive.inserts[0];
        auto secondOrder = measure(driveThenLow);
        double orderDifference = 0;
        for (size_t i = 0; i < firstOrder.size(); ++i)
            orderDifference += std::pow(firstOrder[i] - secondOrder[i], 2);
        check(orderDifference > dryEnergy * 1e-8, "insert slot order does not affect processing order");
        check(insertEffectCatalog().size() == 200, "effect catalog is incomplete");
        std::string silentEffects;
        for (const auto& info : insertEffectCatalog()) {
            check(info.parameterCount == insertParameterCount(info.effect),
                  "effect parameter count mismatch");
            auto settings = dry;
            settings.inserts = {};
            settings.inserts[0] = defaultInsertState(info.effect);
            auto signal = measure(settings);
            double effectEnergy = 0;
            for (float value : signal) {
                check(std::isfinite(value), "catalog effect output is not finite");
                effectEnergy += value * value;
            }
            if (effectEnergy <= 1e-8)
                silentEffects += std::string(" ") + info.name;
        }
        check(silentEffects.empty(), ("Catalog effects with silent defaults:" + silentEffects).c_str());
        check(e.load(0, path("mono.wav"), error), error.c_str());
        auto reverb = dry;
        reverb.inserts = {};
        reverb.inserts[0] = defaultInsertState(InsertEffect::Reverb);
        e.setEdit(0, reverb);
        e.stop();
        e.trigger(0);
        double lateTail = 0;
        for (int b = 0; b < 80; ++b) {
            e.render(block);
            if (b > 40)
                for (float value : block)
                    lateTail += value * value;
        }
        check(lateTail > 1e-8, "reverb tail was cut with the sample");
        saturated.insertsBypass = true;
        auto bypass = measure(saturated);
        double bypassDifference = 0;
        for (size_t i = 0; i < clean.size(); ++i)
            bypassDifference += std::pow(clean[i] - bypass[i], 2);
        check(bypassDifference < dryEnergy * 1e-8, "FX bypass changes dry signal");
        edit = {};
        edit.start = .12;
        edit.end = .83;
        edit.gain = .75;
        edit.semitones = -7;
        edit.fadeMs = 4.5;
        edit.attack = .2;
        edit.decay = .3;
        edit.sustain = .6;
        edit.release = .4;
        edit.insertsBypass = true;
        edit.inserts[0] = defaultInsertState(InsertEffect::Highpass);
        edit.inserts[0].parameters[0] = .4;
        edit.inserts[0].parameters[1] = .2;
        edit.inserts[0].parameters[2] = .7;
        edit.inserts[1] = defaultInsertState(InsertEffect::DrumSlam);
        edit.inserts[1].parameters[0] = .8;
        edit.inserts[2] = defaultInsertState(InsertEffect::Chorus);
        edit.inserts[2].parameters[0] = .35;
        edit.inserts[3] = defaultInsertState(InsertEffect::Reverb);
        edit.inserts[3].bypass = true;
        edit.inserts[3].parameters[0] = .65;
        edit.inserts[3].parameters[1] = .75;
        e.setEdit(0, edit);
        check(e.save(path("edited.kicklab"), error), error.c_str());
        e.setEdit(0, {});
        check(e.open(path("edited.kicklab"), error), error.c_str());
        auto restored = e.snapshot().edits[0];
        check(restored.start == edit.start && restored.end == edit.end && restored.semitones == -7 &&
                  restored.gain == .75 && restored.fadeMs == 4.5 && restored.attack == .2 &&
                  restored.decay == .3 && restored.sustain == .6 && restored.release == .4 &&
                  restored.insertsBypass,
              "edited project roundtrip failed");
        for (int slot = 0; slot < InsertSlots; ++slot) {
            check(restored.inserts[slot].effect == edit.inserts[slot].effect &&
                      restored.inserts[slot].bypass == edit.inserts[slot].bypass,
                  "insert identity roundtrip failed");
            for (int parameter = 0; parameter < insertParameterCount(edit.inserts[slot].effect); ++parameter)
                check(restored.inserts[slot].parameters[parameter] ==
                          edit.inserts[slot].parameters[parameter],
                      "insert parameter roundtrip failed");
        }
        check(e.open(path("sparse.kicklab"), error), error.c_str());
        restored = e.snapshot().edits[0];
        check(restored.inserts[0].effect == InsertEffect::Lowpass && restored.inserts[0].bypass &&
                  restored.inserts[1].effect == InsertEffect::PurestDrive && restored.inserts[1].bypass,
              "v1 project did not restore bypassed default inserts");
        {
            std::ofstream f(std::filesystem::u8path(path("legacy-v2.kicklab")));
            f << "KICKLAB 2\n120 0.65\n";
            for (int p = 0; p < Pads; ++p)
                f << 0 << ' ' << std::quoted(p == 0 ? path("long.wav") : std::string{})
                  << " 0.1 0.9 0.75 -3 4 0.4 0.8 1\n";
        }
        check(e.open(path("legacy-v2.kicklab"), error), error.c_str());
        restored = e.snapshot().edits[0];
        check(restored.insertsBypass && restored.inserts[0].effect == InsertEffect::Lowpass &&
                  !restored.inserts[0].bypass && restored.inserts[0].parameters[0] == .4 &&
                  restored.inserts[1].effect == InsertEffect::PurestDrive && !restored.inserts[1].bypass &&
                  restored.inserts[1].parameters[0] == .8,
              "v2 effect migration failed");
        {
            std::ofstream f(std::filesystem::u8path(path("legacy-v3.kicklab")));
            f << "KICKLAB 3\n120 0.65\n";
            for (int p = 0; p < Pads; ++p) {
                f << 0 << ' ' << std::quoted(p == 0 ? path("long.wav") : std::string{}) << " 0 1 1 0 2 0";
                for (int slot = 0; slot < InsertSlots; ++slot)
                    f << " 0 0 0";
                f << '\n';
            }
        }
        check(e.open(path("legacy-v3.kicklab"), error), error.c_str());
        restored = e.snapshot().edits[0];
        check(restored.attack == 0 && restored.decay == 0 && restored.sustain == 1 && restored.release == 0,
              "v3 project did not receive the default envelope");
        {
            std::ofstream f(std::filesystem::u8path(path("legacy-v4.kicklab")));
            f << "KICKLAB 4\n120 0.65\n";
            for (int p = 0; p < Pads; ++p) {
                f << 0 << ' ' << std::quoted(p == 0 ? path("long.wav") : std::string{})
                  << " 0 1 1 0 2 .1 .2 .7 .3 0";
                for (int slot = 0; slot < InsertSlots; ++slot)
                    f << " 0 0 0";
                f << '\n';
            }
        }
        check(e.open(path("legacy-v4.kicklab"), error), error.c_str());
        restored = e.snapshot().edits[0];
        check(restored.attack == .1 && restored.decay == .2 && restored.sustain == .7 &&
                  restored.release == .3,
              "v4 envelope migration failed");
        PadEdit envelope;
        envelope.fadeMs = 0;
        e.setEdit(0, envelope);
        e.stop();
        e.trigger(0);
        e.render(block);
        double immediateEnergy = 0;
        for (float value : block)
            immediateEnergy += value * value;
        envelope.attack = .5;
        e.setEdit(0, envelope);
        e.stop();
        e.trigger(0);
        e.render(block);
        double attackEnergy = 0;
        for (float value : block)
            attackEnergy += value * value;
        check(attackEnergy < immediateEnergy * .01, "amplitude envelope attack is ineffective");
        envelope.attack = 0;
        envelope.release = .1;
        envelope.samplePlay = SamplePlayType::NoteOn;
        e.setEdit(0, envelope);
        e.stop();
        e.trigger(0);
        e.render(block);
        e.release(0);
        for (int b = 0; b < 12; ++b)
            e.render(block);
        check(!e.snapshot().active[0], "amplitude envelope release did not stop the voice");
        e.setInsertEffect(0, 2, InsertEffect::PurestDrive);
        e.setInsertParameter(0, 2, 0, .42);
        e.setInsertBypass(0, 2, true);
        restored = e.snapshot().edits[0];
        check(restored.inserts[2].effect == InsertEffect::PurestDrive &&
                  restored.inserts[2].parameters[0] == .42 && restored.inserts[2].bypass,
              "insert control API failed");
        e.resetProject();
        auto reset = e.snapshot();
        check(reset.paths[0].empty() && !reset.pattern[0][0] && reset.songLength == 0 && reset.sequence == 0,
              "new project reset retained musical data");
        std::cout << "PASS: trim, Pad Perform pitch, ADSR, 100 Airwindows effects and four AudIO inserts\n";
        std::cout
            << "PASS: -1 dBFS limiter, Track/FX Automation, meters, editing, KICKLAB 16 and KICKKIT 4\n";
        // Batched driver completions across the ring boundary must preserve time order.
        AudioQueue<4> queue;
        std::array<bool, 4> ready = {true, true, true, false};
        std::vector<int> submitted;
        auto submit = [&](size_t b) {
            submitted.push_back(int(b));
            ready[b] = false;
            return true;
        };
        check(queue.refill([&](size_t b) { return ready[b]; }, submit), "initial refill failed");
        ready[3] = ready[0] = true;
        check(queue.refill([&](size_t b) { return ready[b]; }, submit), "wrap refill failed");
        check(submitted == std::vector<int>({0, 1, 2, 3, 0}), "driver completion reordered audio buffers");
        // UI snapshots/control edits must not insert silent blocks or pause audio time.
        e.stop();
        e.setVolume(.65);
        for (int b = 0; b < 32; ++b)
            e.render(block);
        constexpr int stressBlocks = 1200;
        std::vector<float> reference(stressBlocks * Block * 2);
        for (int b = 0; b < stressBlocks; ++b) {
            if (b % 32 == 0)
                e.trigger(0);
            e.render(reference.data() + b * Block * 2);
        }
        e.stop();
        std::atomic<bool> go{true};
        std::atomic<int> snapshots{0};
        std::vector<std::thread> ui;
        for (int t = 0; t < 3; ++t)
            ui.emplace_back([&] {
                while (go.load()) {
                    auto copy = e.snapshot();
                    e.setTempo(120);
                    ++snapshots;
                }
            });
        while (snapshots.load() < 20)
            std::this_thread::yield();
        bool continuous = true;
        for (int b = 0; b < stressBlocks; ++b) {
            if (b % 32 == 0)
                e.trigger(0);
            e.render(block);
            for (int n = 0; n < Block * 2; ++n)
                if (std::abs(block[n] - reference[b * Block * 2 + n]) > 1e-6f)
                    continuous = false;
        }
        go = false;
        for (auto& thread : ui)
            thread.join();
        check(continuous, "UI activity changed audio samples or dropped blocks");
        std::cout << "PASS: queue wraparound and concurrent UI/audio continuity (" << snapshots
                  << " snapshots)\n";
        std::cout
            << "PASS: silence, WAV playback, mono, EOF, resampling, mute, 16-pad mixing, sequencer, save/load, invalid input\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\n";
        return 1;
    }
}
