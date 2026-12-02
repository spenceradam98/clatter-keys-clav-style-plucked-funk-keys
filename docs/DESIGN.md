# Clatter Keys

A clav-style plucked keyboard for electrofunk: a string struck by a hammer, damped by a felt when the key
lifts, read by two pickups. Short notes give the choppy "clack"; the key-up thump is part of the sound.
Built to feed Quack Pedal (auto-wah), but finished on its own.

Instrument · VST3 + AU + Standalone · plugin code `Clk1`, manufacturer code `Cltk` · JUCE 8.0.4, C++17.

## How it differs from the other keyboards
- **Piano Rush** plays sampled-style stab engines (piano, organ, orchestra hits). Clatter Keys is one
  physical model of a struck, damped string and nothing else.
- **Bubble Organ** is a drawbar organ: sustained tonewheels, no strike, no damping.
- **Boogie Low** is a mono synth bass with a filter; Clatter Keys has no filter envelope, it's a
  polyphonic string model whose tone comes from pickups, felt and hammer.

## Sound engine (`Source/engine`, no JUCE)
- **String:** one waveguide loop per voice: integer delay + first-order allpass (fine tuning) + one-pole
  loss filter. The loop's phase delay at the fundamental is solved exactly every 8 samples, so strings
  are in tune within 3 cents from E1 to A6 at 44.1, 48 and 96 kHz, at any Mute or Brightness setting.
  Loss is set from a -60 dB time at the fundamental, shorter for higher strings.
- **Hammer:** a raised-cosine pulse whose width comes from Hammer Hardness plus velocity (0.06 ms hard,
  1.3 ms soft), with a little noise grit on hard strikes. Playing a key that's still ringing re-strikes
  the moving string instead of clearing it.
- **Felt and key-up:** on release the loss filter goes dark and the decay drops to Release Damping;
  the felt landing adds a soft negative pulse (a short muted "plunk"), and Key-Up Thump adds a low knock
  plus a felt click.
- **Pickups:** each pickup is a comb (string signal minus itself delayed by position x period). Both
  combs are centred on the same delay, so Both sums them in phase (fat) and Both Out-of-Phase takes the
  level-matched difference, which cancels the fundamental exactly: the hollow, nasal quack.
- **Polyphony:** 6 to 16 strings, oldest released string stolen first, then oldest held, with a 3 ms
  fade. Turning Polyphony down while playing fades the extras.
- **MIDI:** velocity (through the Velocity Curve), pitch bend (Bend Range), mod wheel adds Mute, sustain pedal.
- **Detune Drift:** each string has a fixed offset and a slow random wander, up to about ±13 cents at full.

## Controls
| Control | Range | What it does |
|---|---|---|
| Pickup | Neck, Bridge, Both, Both Out-of-Phase | Pickup selector (rocker switches in the UI) |
| Mute | 0–100% | Felt mute slider: damps strings even while held |
| Brightness | 0–100% | High-harmonic ring time and pickup tone |
| String Decay | 0.3–12 s | Ring time of a held string with Mute at zero |
| Hammer Hardness | 0–100% | Soft thud to sharp clack |
| Velocity Curve | soft – linear – hard | Velocity response |
| Key-Up Thump | 0–100% | Key knock and felt click on release |
| Release Damping | 4–400 ms | How fast the felt stops the string |
| Polyphony | 6–16 | Strings that can sound at once |
| Detune Drift | 0–100% | Per-string detune and wander |
| Tune | ±50 ct | Fine tune |
| Bend Range | 0–12 st | Pitch wheel range |
| Output Drive | 0–100% | Clean to gritty amp push |
| Output | -24 to +12 dB | Level |

14 factory presets (Clatter Keys, Strut Clack, Neck Plunk, Wah Food, Phase Quack, Felt Down, Open Strings,
Robot Soul, Breakin' Stab, Dusty Clav, Grit Box, Soft Touch, Mono Line, Wide Detune), user presets as
`.ckpreset` files, prev/next and save in the header.

## UI
1000 x 584, resizable 75–150%, theme and size saved with the session. Four themes that change the
rendering, not only colours: **Stage Red** (tolex grain, cream caps), **Walnut** (wood grain, chicken-head
knobs), **Chrome Strut** (brushed steel, knurled knobs), **Night Drive** (neon grid, ring knobs).
The pickup panel draws the string and lights the pickups in use (with +/- for out-of-phase); a strings
display shows every voice shaking with its level; a scope shows the output.

## Build
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release      # engine tests
```
`-DJUCE_DIR=/path/to/JUCE` uses a local JUCE checkout. `-DCLATTERKEYS_BUILD_SNAPSHOT=ON` builds the
UI snapshot and plugin smoke-test tool (`ClatterKeysSnapshot <outdir> [plugin.vst3 ...]`).
CI (`.github/workflows/build.yml`) builds universal macOS (11+) and Windows x64, runs the engine
tests, makes a `.pkg` and a `Setup.exe`, and publishes a Release on pushes to main.
