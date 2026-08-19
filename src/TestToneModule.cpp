// ============================================================================
// Olyze Test Tone Module
//
// The simplest possible module that satisfies AudioModuleContract.h:
// monophonic sine wave, responds to Note On/Off, one parameter (gain).
// Its ONLY purpose is validating the Host's full load->run->test->unload
// pipeline end-to-end with real audio output. It is NOT a synth product —
// it has no envelope, no filter, no polyphony. Do not extend this file;
// build the real instrument (OlySf2Sampler) as its own separate module.
// ============================================================================

#include "AudioModuleContract.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <atomic>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr int32_t kParamGain = 0;

struct TestToneState {
    OlyzeDiagnosticFn diagnosticFn = nullptr;
    void* diagnosticUserData = nullptr;

    int32_t sampleRate = 48000;

    // Simple monophonic voice state — realtime thread owns these directly,
    // no locking needed since only process() and the event list (also
    // consumed only inside process()) touch them.
    bool noteActive = false;
    int32_t currentNote = -1;
    double phase = 0.0;
    double phaseIncrement = 0.0;

    std::atomic<float> gain{0.3f}; // conservative default so it doesn't blast the speaker
};

float midiNoteToFrequency(int32_t note) {
    return 440.0f * std::pow(2.0f, (static_cast<float>(note) - 69.0f) / 12.0f);
}

void logInfo(TestToneState* state, const char* message) {
    if (state->diagnosticFn != nullptr) {
        state->diagnosticFn(state->diagnosticUserData, OLYZE_LOG_INFO, "TestToneModule", message);
    }
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

OlyzeModuleHandle moduleCreate() {
    return new TestToneState();
}

void moduleDestroy(OlyzeModuleHandle handle) {
    delete static_cast<TestToneState*>(handle);
}

OlyzeResult moduleInitialize(OlyzeModuleHandle handle, OlyzeDiagnosticFn diagnosticFn, void* diagnosticUserData) {
    auto* state = static_cast<TestToneState*>(handle);
    state->diagnosticFn = diagnosticFn;
    state->diagnosticUserData = diagnosticUserData;
    logInfo(state, "TestToneModule initialized");
    return OLYZE_OK;
}

OlyzeResult modulePrepare(OlyzeModuleHandle handle, OlyzeAudioConfig* config) {
    auto* state = static_cast<TestToneState*>(handle);
    state->sampleRate = config->sampleRate;
    state->noteActive = false;
    state->phase = 0.0;
    logInfo(state, "TestToneModule prepared for negotiated audio config");
    return OLYZE_OK;
}

OlyzeResult moduleReset(OlyzeModuleHandle handle) {
    auto* state = static_cast<TestToneState*>(handle);
    state->noteActive = false;
    state->phase = 0.0;
    return OLYZE_OK;
}

void moduleShutdown(OlyzeModuleHandle handle) {
    auto* state = static_cast<TestToneState*>(handle);
    logInfo(state, "TestToneModule shutting down");
}

// ---------------------------------------------------------------------------
// Realtime processing — MUST NOT allocate, lock, or do I/O.
// ---------------------------------------------------------------------------

OlyzeResult moduleProcess(OlyzeModuleHandle handle,
                           const float* const* /*inputChannels*/,
                           float* const* outputChannels,
                           int32_t numFrames,
                           const OlyzeModuleEvent* events,
                           int32_t numEvents) {
    auto* state = static_cast<TestToneState*>(handle);

    // Apply events at their frame offsets. This simple module only tracks
    // the single most recently triggered note (last-note-priority mono).
    for (int32_t i = 0; i < numEvents; ++i) {
        const OlyzeModuleEvent& ev = events[i];
        if (ev.type == OLYZE_EVENT_NOTE_ON) {
            state->currentNote = ev.note;
            state->noteActive = true;
            state->phase = 0.0;
            const float freq = midiNoteToFrequency(ev.note);
            state->phaseIncrement = 2.0 * kPi * static_cast<double>(freq) / static_cast<double>(state->sampleRate);
        } else if (ev.type == OLYZE_EVENT_NOTE_OFF) {
            if (ev.note == state->currentNote) {
                state->noteActive = false;
            }
        }
    }

    const float gain = state->gain.load(std::memory_order_relaxed);

    for (int32_t frame = 0; frame < numFrames; ++frame) {
        float sample = 0.0f;
        if (state->noteActive) {
            sample = static_cast<float>(std::sin(state->phase)) * gain;
            state->phase += state->phaseIncrement;
            if (state->phase > 2.0 * kPi) {
                state->phase -= 2.0 * kPi;
            }
        }
        // Mono voice duplicated to every output channel — this module
        // declares outputs generically via getMetadataJson(); the Host
        // configures channel count independently.
        for (int32_t ch = 0; outputChannels[ch] != nullptr && ch < 8; ++ch) {
            outputChannels[ch][frame] = sample;
        }
    }

    return OLYZE_OK;
}

// ---------------------------------------------------------------------------
// Parameters — a single "Gain" parameter, enough to exercise the contract.
// ---------------------------------------------------------------------------

int32_t moduleGetParameterCount(OlyzeModuleHandle /*handle*/) {
    return 1;
}

OlyzeResult moduleGetParameterInfo(OlyzeModuleHandle /*handle*/, int32_t index, OlyzeParameterInfo* outInfo) {
    if (index != kParamGain) return OLYZE_ERR_INVALID_ARGUMENT;
    outInfo->id = kParamGain;
    outInfo->name = "Gain";
    outInfo->unit = "";
    outInfo->minValue = 0.0f;
    outInfo->maxValue = 1.0f;
    outInfo->defaultValue = 0.3f;
    outInfo->isDiscrete = 0;
    return OLYZE_OK;
}

OlyzeResult moduleSetParameter(OlyzeModuleHandle handle, OlyzeParameterChange change) {
    auto* state = static_cast<TestToneState*>(handle);
    if (change.parameterId != kParamGain) return OLYZE_ERR_INVALID_ARGUMENT;
    float clamped = change.targetValue;
    if (clamped < 0.0f) clamped = 0.0f;
    if (clamped > 1.0f) clamped = 1.0f;
    // No ramping implemented in this test module — a real module should
    // smooth this over change.rampMs. Fine for a test tone.
    state->gain.store(clamped, std::memory_order_relaxed);
    return OLYZE_OK;
}

float moduleGetParameter(OlyzeModuleHandle handle, int32_t parameterId) {
    auto* state = static_cast<TestToneState*>(handle);
    if (parameterId != kParamGain) return 0.0f;
    return state->gain.load(std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// Presets — unsupported; this module has one parameter, not worth it.
// ---------------------------------------------------------------------------

OlyzeResult moduleLoadPreset(OlyzeModuleHandle /*handle*/, const uint8_t* /*data*/, size_t /*size*/) {
    return OLYZE_ERR_UNSUPPORTED;
}

OlyzeResult moduleSavePreset(OlyzeModuleHandle /*handle*/, const uint8_t** outData, size_t* outSize) {
    *outData = nullptr;
    *outSize = 0;
    return OLYZE_ERR_UNSUPPORTED;
}

// ---------------------------------------------------------------------------
// Metadata / UI
// ---------------------------------------------------------------------------

const char* moduleGetMetadataJson(OlyzeModuleHandle /*handle*/) {
    static const char* kMetadata =
        "{"
        "\"id\":\"com.yeivikas.olyze.testtone\","
        "\"displayName\":\"Olyze Test Tone\","
        "\"category\":\"SYNTH\","
        "\"version\":\"0.2.0-dev\","
        "\"description\":\"Minimal monophonic sine wave module for validating the Host load/run pipeline.\""
        "}";
    return kMetadata;
}

const char* moduleGetUiDescriptorJson(OlyzeModuleHandle /*handle*/) {
    static const char* kUi =
        "{"
        "\"controls\":["
        "{\"type\":\"knob\",\"parameterId\":0,\"label\":\"Gain\"}"
        "]"
        "}";
    return kUi;
}

} // namespace

// ---------------------------------------------------------------------------
// The single required export.
// ---------------------------------------------------------------------------

extern "C" OlyzeModuleDescriptor* olyze_module_entry() {
    static OlyzeModuleDescriptor descriptor = []() {
        OlyzeModuleDescriptor d{};
        d.structSize = sizeof(OlyzeModuleDescriptor); // required as of Host ABI major 2 — see AudioModuleContract.h
        d.abiVersionMajor = OLYZE_MODULE_ABI_VERSION_MAJOR;
        d.abiVersionMinor = OLYZE_MODULE_ABI_VERSION_MINOR;
        d.category = OLYZE_CATEGORY_SYNTH;
        d.moduleId = "com.yeivikas.olyze.testtone";
        d.displayName = "Olyze Test Tone";
        d.version = "0.2.0-dev"; // bumped: now sets structSize per Host ABI major 2

        d.vtable.create = moduleCreate;
        d.vtable.destroy = moduleDestroy;
        d.vtable.initialize = moduleInitialize;
        d.vtable.prepare = modulePrepare;
        d.vtable.reset = moduleReset;
        d.vtable.shutdown = moduleShutdown;
        d.vtable.process = moduleProcess;

        d.vtable.getParameterCount = moduleGetParameterCount;
        d.vtable.getParameterInfo = moduleGetParameterInfo;
        d.vtable.setParameter = moduleSetParameter;
        d.vtable.getParameter = moduleGetParameter;

        d.vtable.loadPreset = moduleLoadPreset;
        d.vtable.savePreset = moduleSavePreset;

        d.vtable.getMetadataJson = moduleGetMetadataJson;
        d.vtable.getUiDescriptorJson = moduleGetUiDescriptorJson;

        return d;
    }();
    return &descriptor;
}
