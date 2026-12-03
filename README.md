# IsoRoom

IsoRoom is a JUCE 8 audio plugin for equal-loudness monitoring and room calibration based on ISO 226:2003.

📖 **Documentation:** [Manuale Utente Completo (Italiano)](docs/MANUAL.md)

## Features

- **Control Room / Master Insert Listen Volume Coupling**: Turning the `Listen Volume` parameter (`-45.0` to `+10.0 dB`) directly adjusts the output listening level and simultaneously computes the effective monitoring loudness (`Reference + Listen Volume`, clamped to `20–90 phon`) to apply the exact ISO 226:2003 equal-loudness EQ curve in real time (`Link Vol` mode; or disable `Link Vol` for external hardware monitor controllers).
- **Safe EQ Bypass**: A/B the ISO 226:2003 EQ curve while preserving the active `Listen Volume` attenuation so your speakers never jump in level.
- ISO 226:2003 normal equal-loudness contour calculation across 20 Hz to 12.5 kHz (all 29 one-third-octave bands, interpolated smoothly in log-frequency space).
- 8-band minimum-phase double-precision IIR biquad filter bank fitted to the target ISO 226:2003 delta curve with smooth parameter updates.
- Optional 2nd-order Butterworth Sub-Bass Room Guard high-pass filter (20–60 Hz).
- Custom JUCE 8 UI with live contour + filter response plot, quick studio calibration presets, and calibration trim.
- Standalone C++20 unit tests via CTest and GitHub Actions workflows for macOS Universal (`arm64;x86_64`) and Windows `x64`.

## Build

### C++20 Tests Only

```bash
cmake -B build -DISOROOM_BUILD_PLUGIN=OFF -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build --output-on-failure -C Release
```

### JUCE 8 Plugin (macOS Universal)

```bash
cmake -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

### JUCE 8 Plugin (Windows x64)

```powershell
cmake -B build -A x64
cmake --build build --config Release
ctest --test-dir build --output-on-failure -C Release
```

## License

Licensed under GPLv3 (compatible with JUCE 8 open-source licensing).
