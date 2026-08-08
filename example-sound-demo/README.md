# example-sound-demo

**Endless Acid** demo for ofxKit — Vitling / AcidBox style.

- **ofxOpen303** — two generative **303-A** / **303-B** voices
- **ofx808** — TR-808 drums (AcidBox DSP + Vitling drum pattern gen)
- **Auto-Evolve** — break scheduler + melody/drum regen (Endless Acid Banger)
- **ofxPlayString** — optional `mine.wav` / `flag.wav` one-shots
- **ofxKit** — ImGui panel + 303 / 808 windows (View menu)

Inspired by [Vitling — The Endless Acid Banger](https://www.vitling.xyz/toys/acid-banger/)
and [copych/AcidBox](https://github.com/copych/AcidBox). For the full desktop AcidBox
(FX graph, Link, etc.) see `addons/ofxAcidBox/example-acidbox`.

## Usage

1. Run the app — Play All starts with Auto-Evolve on.
2. Open **Sound Demo** for master BPM, gen buttons, and evolve probs.
3. **View** menu: 303 sequencers/synths, 808 sequencer/pads/mixer.
4. `CTRL+E` toggles the ofKitty editor.

Sequencer clocks run on the audio thread, so dragging the window does not pause sound.

```bash
cd addons/ofxKit/example-sound-demo
make -j8
make run
```
