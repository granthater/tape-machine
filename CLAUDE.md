# Tape Machine

16-track recorder that behaves like multitrack tape. Native Windows app, C++20 + JUCE 9.0.7.

## Decisions
- 16 tracks, 8 inputs at once (Focusrite 18i20, 7 drum mics), 30-minute reels at 48 kHz.
- Strict tape rules for now: no undo, no waveforms, the tape has to wind. Switches are in `src/Rules.h`. Erased takes go to a hidden `safety` folder in the reel.
- Tape sound will be printed while recording, never added afterwards.

## Layout
- `src/TapeStore` reel file and disk streaming, `src/TapeMachine` transport, record head and mixer (no JUCE in either), `src/Panel` + `src/Main` the JUCE app.

## Build and test (Windows only)
- Needs VS Build Tools 2022 (C++ workload) and JUCE 9.0.7 (`juce-9.0.7-windows.zip` from JUCE's GitHub releases) unpacked to `third_party/JUCE`. Not in git.
- `.\build.ps1` builds everything, `.\build.ps1 -EngineOnly` just the engine tests; run them with ctest.
- `Tape Machine.exe --selftest <folder>` presses the real buttons on a scratch reel without recording the mic.
- JUCE is used modules-only so its unsigned helper program never has to run.
- Cloud sessions run Linux: they can edit this code but can't build or hear it.

## Next
1. Tape sound  2. Mixer, bounce, mixdown to WAV  3. Varispeed
Not yet tested: real recorded audio, and the 18i20.
