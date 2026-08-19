# Olyze Test Tone Module

**Purpose:** validate Olyze Audio Module Host's full pipeline
(`dlopen` → ABI check → `initialize` → `prepare` → `process` → real audio
output → `shutdown` → `unload`) with an actual `.so` built against
`AudioModuleContract.h`.

**This is NOT a product.** It is a monophonic sine wave with a single gain
parameter — nothing else. It exists to prove the Host's module-loading
mechanism works before loading a real instrument (e.g. OlySf2Sampler,
built separately). Do not extend this module; if you need a real test
target, add a new one rather than growing this one.

## What it does

- Responds to Note On/Off from the Host's test keyboard
- Generates a sine wave at the corresponding MIDI note frequency
- Exposes one parameter: `Gain` (0.0–1.0, default 0.3 — deliberately quiet
  so it doesn't blast your speaker on first load)
- Logs `[INFO] TestToneModule initialized` / `prepared` / `shutting down`
  through the same diagnostics pipeline as the Host itself — useful to
  confirm the module's `OlyzeDiagnosticFn` callback is wired correctly

## Building

Push to `main` (or trigger manually) — `.github/workflows/build.yml`
cross-compiles for `arm64-v8a`, `armeabi-v7a`, and `x86_64` and uploads
each as a separate artifact named `olyze-test-tone-<abi>`.

Most Android phones are `arm64-v8a` — download that artifact unless you
know your device uses a different ABI.

## Loading it into the Host

1. Download the `olyze-test-tone-arm64-v8a` artifact from the Actions run
   (it contains `libolyze_test_tone_arm64-v8a.so`)
2. Open Olyze Audio Module Host → **Load Module** → pick that `.so` file
3. **Start Audio**
4. Press a key on the test keyboard → you should hear a sine tone
5. Open **Diagnostics** → confirm you see the module's own log lines
   alongside the Host's `AudioEngine` lines
6. **Unload Module** → confirm it returns to "No Module Loaded" cleanly,
   then try loading it again (repeated load/unload is exactly what this
   module exists to exercise)

## Why a separate repo instead of bundling into the Host

The Host (`OlyzeAudioModuleHost`) and every module it loads are
independently compiled artifacts by design — see the Host's
`docs/MODULE_LOADING.md`. Keeping this test module in its own repo, built
against a copied `AudioModuleContract.h`, is itself part of what's being
validated: that the ABI boundary actually holds across two separate build
pipelines, not just within one Gradle project.
