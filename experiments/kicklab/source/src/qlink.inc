// SPDX-License-Identifier: AGPL-3.0-or-later
// Custom/Screen workflow adapted from KICK's knobedit page.
namespace {
bool validQLinkTarget(const QLinkTarget& target) {
    const int parameter = int(target.parameter);
    if (parameter < 0 || parameter > int(QLinkParameter::Insert) || target.pad < 0 || target.pad >= Pads ||
        target.slot < 0 || target.slot >= InsertSlots || target.control < 0 ||
        target.control >= InsertParameters)
        return false;
    if (target.parameter != QLinkParameter::Insert)
        return target.effect == InsertEffect::None;
    const int effect = int(target.effect);
    return effect > 0 && effect < int(InsertEffect::Count) &&
           target.control < insertParameterCount(target.effect);
}

template <typename State> auto linkParameter(State& state, const QLinkTarget& target) {
    // Both UI reads and the render-locked write use the same value and scale.
    struct Parameter {
        decltype(&state.volume) value = nullptr;
        double minimum = 0, maximum = 1;
    };
    auto& edit = state.edits[target.pad];
    auto& track = state.sequences[state.sequence].tracks[target.pad];
    switch (target.parameter) {
        case QLinkParameter::Master:
            return Parameter{&state.volume};
        case QLinkParameter::TrackLevel:
            return Parameter{&track.level};
        case QLinkParameter::TrackPan:
            return Parameter{&track.pan, -1, 1};
        case QLinkParameter::PadGain:
            return Parameter{&edit.gain, 0, 2};
        case QLinkParameter::PadPan:
            return Parameter{&edit.pan, -1, 1};
        case QLinkParameter::Pitch:
            return Parameter{&edit.semitones, -24, 24};
        case QLinkParameter::Attack:
            return Parameter{&edit.attack};
        case QLinkParameter::Decay:
            return Parameter{&edit.decay};
        case QLinkParameter::Sustain:
            return Parameter{&edit.sustain};
        case QLinkParameter::Release:
            return Parameter{&edit.release};
        case QLinkParameter::Insert: {
            auto& insert = edit.inserts[target.slot];
            if (insert.effect == target.effect)
                return Parameter{&insert.parameters[target.control]};
            return Parameter{};
        }
        default:
            return Parameter{};
    }
}
} // namespace

double customQLinkValue(const Snapshot& snapshot, int index) {
    if (index < 0 || index >= CustomQLinks)
        return -1;
    return qLinkValue(snapshot, snapshot.programs[snapshot.program].qLinks[index]);
}
double qLinkValue(const Snapshot& snapshot, const QLinkTarget& target) {
    if (!validQLinkTarget(target))
        return -1;
    const auto binding = linkParameter(snapshot, target);
    return binding.value ? (*binding.value - binding.minimum) / (binding.maximum - binding.minimum) : -1;
}

void Engine::setCustomQLinksEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    state.programs[state.program].customQLinks = enabled;
}
bool Engine::customQLinksEnabled() {
    std::lock_guard<std::mutex> lock(impl->mutex);
    const auto& state = impl->state;
    return state.programs[state.program].customQLinks;
}
bool Engine::setQLinkTarget(int index, QLinkTarget target, int expectedProgram) {
    if (index < 0 || index >= CustomQLinks || !validQLinkTarget(target))
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    if (expectedProgram >= 0 && state.program != expectedProgram)
        return false;
    if (target.parameter != QLinkParameter::None && !linkParameter(state, target).value)
        return false;
    state.programs[state.program].qLinks[index] = target;
    return true;
}
bool Engine::setCustomQLink(int index, double value, bool relative, int automationStep) {
    return setMappedQLink(index, value, relative, automationStep, false);
}
bool Engine::setPerformanceMacroTarget(int index, QLinkTarget target, int expectedProgram) {
    if (index < 0 || index >= CustomQLinks || !validQLinkTarget(target))
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    if (expectedProgram >= 0 && state.program != expectedProgram)
        return false;
    if (target.parameter != QLinkParameter::None && !linkParameter(state, target).value)
        return false;
    state.performanceMacros[index] = target;
    state.macroMotion[index].value = qLinkValue(state, target);
    for (auto& scene : state.performanceScenes)
        scene.values[index] = -1.;
    return true;
}
bool Engine::setPerformanceMacro(int index, double value, bool relative, int automationStep) {
    if (index < 0 || index >= CustomQLinks || !std::isfinite(value))
        return false;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& state = impl->state;
    const auto& target = state.performanceMacros[index];
    const double current = qLinkValue(state, target);
    if (current < 0.)
        return false;
    auto& motion = state.macroMotion[index];
    motion.value =
        std::clamp(relative ? (motion.value >= 0. ? motion.value : current) + value / 100. : value, 0., 1.);
    const double curved = std::pow(motion.value, std::exp2(motion.curve));
    if (!impl->applyQLink(target, curved, false, -1))
        return false;
    auto& sequence = state.sequences[state.sequence];
    const int step = state.playing && state.step >= 0 ? state.playBar * Steps + state.step
                                                      : state.viewBar * Steps + automationStep;
    if (automationStep >= 0 && sequence.activeStep(step))
        sequence.macroAutomation[index].set(step, int(std::lround(motion.value * AutomationResolution)));
    return true;
}
bool Engine::setMacroMotion(int index, MacroMotion motion) {
    if (index < 0 || index >= CustomQLinks || !std::isfinite(motion.rate) || !std::isfinite(motion.depth) ||
        !std::isfinite(motion.curve) || int(motion.wave) < 0 || int(motion.wave) > int(MacroWave::Saw))
        return false;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& state = impl->state;
    motion.rate = std::clamp(motion.rate, .1, 20.);
    motion.depth = std::clamp(motion.depth, 0., 1.);
    motion.curve = std::clamp(motion.curve, -1., 1.);
    motion.value = state.macroMotion[index].value;
    if (motion.value < 0.)
        motion.value = qLinkValue(state, state.performanceMacros[index]);
    state.macroMotion[index] = motion;
    if (motion.value >= 0.)
        impl->applyQLink(state.performanceMacros[index], std::pow(motion.value, std::exp2(motion.curve)),
                         false, -1);
    return true;
}
void Engine::clearMacroAutomation(int index, int sequence) {
    if (index < 0 || index >= CustomQLinks || sequence >= Sequences)
        return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    state.sequences[sequence < 0 ? state.sequence : sequence].macroAutomation[index].clear();
}
bool Engine::setMappedQLink(int index, double value, bool relative, int automationStep, bool performance) {
    if (index < 0 || index >= CustomQLinks || !std::isfinite(value))
        return false;
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& state = impl->state;
    const auto& target =
        performance ? state.performanceMacros[index] : state.programs[state.program].qLinks[index];
    return impl->applyQLink(target, value, relative, automationStep);
}
bool Engine::Impl::applyQLink(const QLinkTarget& target, double value, bool relative, int automationStep,
                              bool resetMeters) {
    const auto binding = linkParameter(state, target);
    if (!binding.value)
        return false;

    const auto parameter = target.parameter;
    const double scale = binding.maximum - binding.minimum;
    const double current = (*binding.value - binding.minimum) / scale;
    const double normalized = std::clamp(
        relative ? current + value / (parameter == QLinkParameter::Pitch ? 48. : 100.) : value, 0., 1.);
    const double applied = parameter == QLinkParameter::Pitch
                               ? std::round(binding.minimum + normalized * scale)
                               : binding.minimum + normalized * scale;
    if (!resetMeters && std::abs(applied - *binding.value) < 1e-8)
        return true;
    *binding.value = applied;

    const int pad = target.pad;
    auto& sequence = state.sequences[state.sequence];
    const int step = automationStep < 0                 ? -1
                     : state.playing && state.step >= 0 ? state.playBar * Steps + state.step
                                                        : state.viewBar * Steps + automationStep;
    if (parameter == QLinkParameter::TrackLevel || parameter == QLinkParameter::TrackPan) {
        if (sequence.activeStep(step)) {
            auto& lane = sequence.trackAutomation[pad];
            auto& points = parameter == QLinkParameter::TrackLevel ? lane.level : lane.pan;
            points.set(step, int(std::lround(normalized * AutomationResolution)));
        }
        if (resetMeters)
            clearPadMeters(pad);
    } else if (parameter == QLinkParameter::Master) {
        if (resetMeters) {
            state.preLimiterPeak = state.peak = state.limiterReductionDb = 0;
            preMeterHold = outMeterHold = 0;
        }
    } else {
        const auto& edit = state.edits[pad];
        banks[state.program][pad].edit = players[pad]->edit = edit;
        if (parameter == QLinkParameter::Insert) {
            players[pad]->effects->setEffectParameter(target.slot, target.control, float(normalized));
            appliedEffectAutomation[pad][target.slot][target.control] = -2;
            writeEffectPoint(sequence, pad, target.slot, target.control, step, normalized);
        }
        if (resetMeters)
            clearPadMeters(pad);
    }
    return true;
}

bool Engine::capturePerformanceScene(int index) {
    if (index < 0 || index >= 2)
        return false;
    std::lock_guard<std::mutex> lock(impl->mutex);
    auto& state = impl->state;
    auto& scene = state.performanceScenes[index];
    for (int macro = 0; macro < CustomQLinks; ++macro)
        scene.values[macro] = std::clamp(qLinkValue(state, state.performanceMacros[macro]), -1., 1.);
    return scene.hasValues();
}

bool Engine::blendPerformanceScenes(double ratio) {
    if (!std::isfinite(ratio))
        return false;
    ratio = std::clamp(ratio, 0., 1.);
    std::scoped_lock lock(impl->mutex, impl->audioMutex);
    auto& state = impl->state;
    bool applied = false;
    for (int macro = 0; macro < CustomQLinks; ++macro) {
        const double a = state.performanceScenes[0].values[macro],
                     b = state.performanceScenes[1].values[macro];
        if (a >= 0. && b >= 0.)
            applied |= impl->applyQLink(state.performanceMacros[macro], a + (b - a) * ratio, false, -1);
    }
    if (applied)
        state.sceneBlend = ratio;
    return applied;
}
