// SPDX-License-Identifier: AGPL-3.0-or-later
// Tests of the MIDI decoding and screen bindings shared by the Windows app and
// the VST3 editor (control_surface.hpp). They run on every platform, so a
// change elsewhere cannot silently break behaviour that has been validated on
// the Maschine+ and the LPD8.
#include "control_surface.hpp"

#include <cstdio>
#include <string>

namespace {
int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

void relativeEncoders() {
    using lab::MidiCcMode;
    // 1/127 convention: 1..63 clockwise, 65..127 counter-clockwise.
    check(lab::midiCcDelta(MidiCcMode::Relative1, 1) == 1, "REL 1/127: 1 is +1");
    check(lab::midiCcDelta(MidiCcMode::Relative1, 127) == -1, "REL 1/127: 127 is -1");
    check(lab::midiCcDelta(MidiCcMode::Relative1, 3) == 3, "REL 1/127: 3 is +3");
    check(lab::midiCcDelta(MidiCcMode::Relative1, 125) == -3, "REL 1/127: 125 is -3");
    check(lab::midiCcDelta(MidiCcMode::Relative1, 0) == 0, "REL 1/127: 0 is no move");
    check(lab::midiCcDelta(MidiCcMode::Relative1, 64) == 0, "REL 1/127: 64 is no move");
    // 63/65 convention: centred on 64.
    check(lab::midiCcDelta(MidiCcMode::Relative65, 65) == 1, "REL 63/65: 65 is +1");
    check(lab::midiCcDelta(MidiCcMode::Relative65, 63) == -1, "REL 63/65: 63 is -1");
    check(lab::midiCcDelta(MidiCcMode::Relative65, 64) == 0, "REL 63/65: 64 is no move");
    // Large values are limited so one message never jumps across the range.
    check(lab::midiCcDelta(MidiCcMode::Relative65, 127) == 16, "REL 63/65: limited to +16");
    check(lab::midiCcDelta(MidiCcMode::Relative65, 0) == -16, "REL 63/65: limited to -16");
    check(lab::midiCcDelta(MidiCcMode::Absolute, 100) == 0, "ABS values are not relative ticks");
}

void centralEncoder() {
    using lab::MidiCcMode;
    // The 4D encoder accepts both relative conventions whatever the mode.
    check(lab::midiEncoderDelta(MidiCcMode::Relative1, -1, 1) == 1, "4D: 1 is +1");
    check(lab::midiEncoderDelta(MidiCcMode::Relative1, -1, 65) == 1, "4D: 65 is +1");
    check(lab::midiEncoderDelta(MidiCcMode::Relative65, -1, 127) == -1, "4D: 127 is -1");
    check(lab::midiEncoderDelta(MidiCcMode::Relative65, -1, 63) == -1, "4D: 63 is -1");
    // Absolute 4D: direction of the stream, and the end stops keep navigating.
    check(lab::midiEncoderDelta(MidiCcMode::Absolute, -1, 40) == 0, "4D ABS: first value does not move");
    check(lab::midiEncoderDelta(MidiCcMode::Absolute, 40, 41) == 1, "4D ABS: +1");
    check(lab::midiEncoderDelta(MidiCcMode::Absolute, 41, 40) == -1, "4D ABS: -1");
    check(lab::midiEncoderDelta(MidiCcMode::Absolute, 127, 127) == 1, "4D ABS: upper stop keeps going");
    check(lab::midiEncoderDelta(MidiCcMode::Absolute, 0, 0) == -1, "4D ABS: lower stop keeps going");
}

void displayKnobs() {
    using lab::MidiCcMode;
    lab::MidiCcBinding rel1{0, 70, MidiCcMode::Relative1};
    check(lab::midiDisplayKnobDelta(rel1, 1) == 1, "Q-Link REL 1/127: +1");
    check(lab::midiDisplayKnobDelta(rel1, 127) == -1, "Q-Link REL 1/127: -1");

    lab::MidiCcBinding rel65{0, 71, MidiCcMode::Relative65};
    check(lab::midiDisplayKnobDelta(rel65, 65) == 1, "Q-Link REL 63/65: +1");
    check(lab::midiDisplayKnobDelta(rel65, 63) == -1, "Q-Link REL 63/65: -1");

    // AUTO recognises a 1/127 encoder from two consecutive ticks.
    lab::MidiCcBinding autoRel1{0, 72, MidiCcMode::Auto};
    lab::midiDisplayKnobDelta(autoRel1, 1);
    check(lab::midiDisplayKnobDelta(autoRel1, 1) == 1, "Q-Link AUTO: 1/127 clockwise");
    check(autoRel1.detectedMode == MidiCcMode::Relative1, "Q-Link AUTO: detects REL 1/127");
    check(lab::midiDisplayKnobDelta(autoRel1, 127) == -1, "Q-Link AUTO: 1/127 counter-clockwise");

    // AUTO recognises a 63/65 encoder.
    lab::MidiCcBinding autoRel65{0, 73, MidiCcMode::Auto};
    lab::midiDisplayKnobDelta(autoRel65, 65);
    check(lab::midiDisplayKnobDelta(autoRel65, 65) == 1, "Q-Link AUTO: 63/65 clockwise");
    check(autoRel65.detectedMode == MidiCcMode::Relative65, "Q-Link AUTO: detects REL 63/65");
    check(lab::midiDisplayKnobDelta(autoRel65, 63) == -1, "Q-Link AUTO: 63/65 counter-clockwise");

    // A first absolute value never moves the parameter by itself.
    lab::MidiCcBinding absolute{0, 74, MidiCcMode::Absolute};
    check(lab::midiDisplayKnobDelta(absolute, 37) == 0, "Q-Link ABS: first value does not jump");
    check(lab::midiDisplayKnobDelta(absolute, 38) > 0, "Q-Link ABS: turning up raises");
    check(lab::midiDisplayKnobDelta(absolute, 37) < 0, "Q-Link ABS: turning down lowers");
}

void buttons() {
    using lab::MidiButtonMode;
    bool pressed = false;
    // Toggle: Controller Editor toggles send 0 then 127 without a release.
    check(lab::midiCommandTransition(MidiButtonMode::Toggle, -1, 127, pressed), "Toggle: first press");
    check(lab::midiCommandTransition(MidiButtonMode::Toggle, 127, 0, pressed), "Toggle: 0 is the next press");
    check(!lab::midiCommandTransition(MidiButtonMode::Toggle, 0, 0, pressed), "Toggle: repeated 0 ignored");
    check(lab::midiToggleButtonPress(-1, 0), "Toggle decoder: first message is a press");
    check(lab::midiToggleButtonPress(0, 127), "Toggle decoder: 0 -> 127 is a press");
    check(!lab::midiToggleButtonPress(127, 127), "Toggle decoder: repeated value ignored");
    // Gate (Shift, Select): press and release are both reported.
    check(lab::midiCommandTransition(MidiButtonMode::Gate, -1, 127, pressed) && pressed, "Gate: press");
    check(lab::midiCommandTransition(MidiButtonMode::Gate, 127, 0, pressed) && !pressed, "Gate: release");
    check(!lab::midiCommandTransition(MidiButtonMode::Gate, 0, 0, pressed), "Gate: no double release");
    check(lab::midiDefaultButtonMode(lab::MidiCommandTarget::Shift) == MidiButtonMode::Gate,
          "Shift is a gate by default");
    check(lab::midiDefaultButtonMode(lab::MidiCommandTarget::Select) == MidiButtonMode::Gate,
          "Select is a gate by default");
    check(lab::midiDefaultButtonMode(lab::MidiCommandTarget::PlayPause) == MidiButtonMode::Toggle,
          "Play is a toggle by default");
}

void maschineTemplate() {
    check(lab::maschineTemplateKnob(70) == 0, "Maschine template: CC 70 is knob 1");
    check(lab::maschineTemplateKnob(77) == 7, "Maschine template: CC 77 is knob 8");
    check(lab::maschineTemplateKnob(108) == 8, "Maschine template: CC 108 is knob 9");
    check(lab::maschineTemplateKnob(115) == 15, "Maschine template: CC 115 is knob 16");
    check(lab::maschineTemplateKnob(78) == -1, "Maschine template: CC 78 is not a knob");
    check(lab::maschineTemplateSoftButton(22) == 0, "Maschine template: CC 22 is soft 1");
    check(lab::maschineTemplateSoftButton(29) == 7, "Maschine template: CC 29 is soft 8");
    check(lab::maschineTemplateSoftButton(60) == 8, "Maschine template: CC 60 is soft 9");
    check(lab::maschineTemplateSoftButton(69) == 15, "Maschine template: CC 69 is soft 16");
    check(lab::maschineTemplateSoftButton(30) == -1, "Maschine template: CC 30 is not a soft button");
}

void padBanks() {
    lab::SurfacePadBindings pads{};
    lab::learnMidiPad(pads, 0, 0, 36);  // bank A, pad 1
    lab::learnMidiPad(pads, 1, 0, 37);  // bank A, pad 2
    lab::learnMidiPad(pads, 16, 1, 36); // bank B, pad 1 on channel 2
    check(lab::midiPadInBank(pads, 0, 0, 36) == 0, "Pads: A1 found in bank A");
    check(lab::midiPadInBank(pads, 1, 1, 36) == 16, "Pads: B1 found in bank B");
    check(lab::midiPadInBank(pads, 1, 0, 36) == -1, "Pads: A1 note is not in bank B");
    // Learning the same note again in the same bank moves it.
    lab::learnMidiPad(pads, 2, 0, 36);
    check(pads[0].note == -1, "Pads: relearned note leaves its old pad");
    check(lab::midiPadInBank(pads, 0, 0, 36) == 2, "Pads: relearned note lands on its new pad");
    // A note used in one bank only identifies that bank; a shared note does not.
    check(lab::inferMidiPadBank(pads, 1, 36) == 16, "Pads: unique note selects its bank");
    lab::learnMidiPad(pads, 17, 0, 37);
    check(lab::inferMidiPadBank(pads, 0, 37) == -1, "Pads: ambiguous note selects nothing");
}

void screens() {
    lab::SurfaceState surface;
    check(surface.displays[0].module == lab::DisplayModule::Menu, "Screens start on the menu (A)");
    check(surface.displays[1].module == lab::DisplayModule::Menu, "Screens start on the menu (B)");

    surface.bindDisplay(0, lab::DisplayModule::Inserts, 3, 2, 1, false);
    surface.bindDisplay(1, lab::DisplayModule::Sample, 0, 0, 0, true);
    surface.selectPad(5);
    check(surface.displays[0].pad == 3, "A screen bound to a fixed pad does not follow the selection");
    check(surface.displays[1].pad == 5, "A screen following the selection follows it");
    check(surface.displays[0].parameterForKnob(2) == 6, "Page 2, knob 3 is parameter 7");
    check(surface.displays[0].parameterForKnob(4) == -1, "Only four knobs per screen");

    // Opening a module declares its whole binding: no stale slot or page.
    surface.bindDisplay(0, lab::DisplayModule::Mixer);
    check(surface.displays[0].slot == 0 && surface.displays[0].page == 0, "New screen starts clean");
    check(!surface.displays[0].followsSelectedPad, "New screen does not inherit pad following");

    surface.openSection(lab::DisplayModule::Browser, lab::DisplayModule::Browser, 1);
    check(surface.focusedDisplay == 1, "openSection focuses the requested screen");
    surface.focusDisplay(7);
    check(surface.focusedDisplay == 1, "Focus is limited to the two screens");
    surface.selectPad(99);
    check(surface.selectedPad == lab::SurfacePads - 1, "Pad selection is limited to 16 pads");
}
} // namespace

int main() {
    relativeEncoders();
    centralEncoder();
    displayKnobs();
    buttons();
    maschineTemplate();
    padBanks();
    screens();
    if (failures) {
        std::printf("%d control surface check(s) failed\n", failures);
        return 1;
    }
    std::printf("PASS: MIDI decoding, buttons, Maschine template, pad banks and screen bindings\n");
    return 0;
}
