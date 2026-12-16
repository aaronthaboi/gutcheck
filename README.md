# SUBCHOKE

A VST3 effect for a guitar/bass bus. It generates its own 808-style sine sub that chugs along with your playing, mixes it in, then hard-clips the whole lot so the 808 squares off and the guitars choke against it. It is built to be played live: the default **Live** mode adds 0 to 0.08 ms of latency.

```
Input (stereo bus) ─┬─────────────────────────────────┐
                    └─> Detector ─> 808 Generator ─> Mix ─> Clipper ─> Output
Kick sidechain ───────────────────────── duck ──┘
MIDI in ───> note / trigger / MIDI learn
```

**Install on Windows + Ableton:** see [`docs/INSTALL-WINDOWS.txt`](docs/INSTALL-WINDOWS.txt). The same file is included in the download.

## Getting the plugin (no compiling needed)

Every push to GitHub builds the Windows plugin automatically, tests it, and runs pluginval on it.

1. Open the repository on github.com and click the **Actions** tab.
2. Click the newest **Build SUBCHOKE (Windows)** run with a green tick.
3. Scroll to **Artifacts** at the bottom and click **SUBCHOKE-Windows** to download a zip. You must be logged in to GitHub.
4. Unzip it, then follow `INSTALL-WINDOWS.txt` inside.

## Controls

| Section | Control | Range | Notes |
|---|---|---|---|
| Global | Latency Mode | Live / Studio | Live: IIR oversampling, < 0.1 ms. Studio: linear-phase oversampling (~1–1.4 ms) and Track |
| Note | Note Source | Param / MIDI / Track | MIDI: last held note. Track: Studio only, YIN pitch tracking, adds ~70 ms |
| | Note, Octave | C–B, 0–3 | Default E1 = 41.2 Hz |
| | Glide | 0–200 ms | Smooth, phase-continuous pitch change |
| | Fine | ±50 cents | |
| Detector | Trigger | Guitar / MIDI / Both | |
| | Mode | Gate / Hit | Gate: the 808 follows the playing. Hit: each pick attack fires a full 808 note |
| | Cutoff | 60–400 Hz | Low-pass on the detector only (zero-latency IIR) |
| | Sens | −60–0 dB | Trigger threshold |
| | Hyst | 0–12 dB | How far the level must drop before the gate closes (stops string-noise chatter) |
| | Attack / Tail | 0.1–20 ms / 20–2000 ms | Tail = how long the 808 rings after the chug |
| 808 | Pitch Drop / Drop Time | 0–24 st / 5–150 ms | Starts above the note and falls into it |
| | 808 Drive | 0–24 dB | tanh saturation on the sine only |
| Mix | 808 Level | −inf to +12 dB | |
| | Dry | −inf to +6 dB | |
| | 808 Solo | on/off | For setup |
| | Kick Duck / Duck Rel | 0–24 dB / 10–300 ms | Needs the sidechain input connected |
| Clipper | **Drive** | 0–36 dB | The main automation control, smoothed |
| | Shape | Soft → Hard | Continuous knee from tanh to a brick-wall clip. Default Hard |
| | Ceiling | −12–0 dBFS | Output never exceeds this (with Output at 0 dB) |
| | Output | −24 to +6 dB | |
| | Auto-Gain | on/off | Matches the loudness after the clipper to the loudness going into it |
| | Oversampling | Off / 2x / 4x / 8x | Default 2x |

Every parameter can be automated. Right-click any control to **MIDI Learn** it. Factory presets: *GUTCHECK Choke*, *Clean Sub Only*, *Breakdown Max*, *Subtle Glue*. Presets never change your tuning or routing (Note, Octave, Note Source, Trigger, Latency Mode). SAVE writes your own presets to `Documents\SUBCHOKE Presets`.

## Verified behaviour

`subchoke_tests` runs automatically on every build:

| Test | Result (Linux build, 48 kHz) |
|---|---|
| Clipper never exceeds the Ceiling: 60 random configs, 44.1–192 kHz, random buffer sizes, full-scale square bursts, all oversampling modes | Peak ≤ ceiling, worst +0.0000 dB |
| Latency in Live mode | Off 0 / 2x 2 / 4x 3 / 8x 4 samples (max 0.083 ms) |
| Studio latency is reported correctly | Impulse arrives exactly where it is reported (49 / 61 / 65 samples) |
| No clicks on retrigger, gate or note change | Largest sample-to-sample step ≈ a clean sine's (≤ 0.02), where a click would be ≈ 0.5 |
| CPU at 48 kHz / 64-sample buffer | Default 0.5 %, 4x 0.7 %, 8x 1.0 %, Studio 8x 2.5 % (limit 3 %) |
| Real-time safety | 0 heap allocations inside processBlock (Live and Studio+Track) |
| Pitch | E1 41.20 Hz; MIDI A1 → 55.00 Hz, D2 → 73.42 Hz; fine tune; pitch drop lands on the note |
| Detector | 24 chugs → 24 triggers (back-to-back 16ths included); string noise → 0 |
| Kick duck | 12 dB setting → −12.0 dB measured |
| Track (YIN) | Strings 30 cents sharp snap to the right note |
| Mono / state | Mono bus works, identical L/R in gives identical L/R out, settings and MIDI map restore |
| Auto-Gain | Level moves 0.11 dB across Drive 0–36 dB (≈ 20 dB without it) |

**pluginval** at strictness 10, its highest level, passes on Linux and runs on every Windows build.

Note: the plugin adds no latency in Live mode, but the guitar detector takes about 2–4 ms to recognise a pick attack. That delay comes from the low-pass filter it has to use to ignore the highs.

## Render tool (compare against a reference)

`subchoke_render.exe` is included in the download. Open a Command Prompt in that folder:

```
subchoke_render --in guitars.wav --out result.wav --preset "GUTCHECK Choke"
subchoke_render --in guitars.wav --out result.wav --set drive=28 --set note=D --set trigMode=Hit
subchoke_render --in guitars.wav --out result.wav --midi notes.mid --kick kick.wav
subchoke_render --in guitars.wav --out result.wav --compare reference.wav
subchoke_render --make-test-riff riff.wav
subchoke_render --list
```

`--list` prints every parameter ID. The output is latency-compensated, so it lines up with the input sample for sample. `--compare` prints the null depth against your reference.

## Building from source (developers)

The only requirements are CMake 3.22+ and a C++17 compiler. JUCE 8.0.4 is downloaded automatically.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
build/subchoke_tests          # or build\Release\subchoke_tests.exe on Windows
```

Layout: `Source/dsp/` holds the DSP (Clipper, Detector + Ducker, SubGenerator, YinTracker). `Source/PluginProcessor.*` wires it together. `Source/PluginEditor.*` is the UI. The tests are in `tests/` and the render tool in `tools/`.
