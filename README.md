# Mohair

<p align="center"><img src="screenshot.png" width="300" alt="Mohair"></p>

**Mohair** emulates seven significant versions of the Electro-Harmonix
Big Muff Pi — the four-transistor fuzz with two diode-feedback clipping
stages and a passive tone control — as one LV2 / VST3 / CLAP plugin with a
modgui and a standalone JACK app.

The plugin, artwork, preset labels and branding are ours. The Big Muff Pi
name is used only in this documentation to say what circuit is modelled.

## The seven versions

| MODEL | Circuit | What it is |
|---|---|---|
| Triangle '69 | V1 | The original four-transistor circuit: rawer, more open and less compressed. |
| V2 '73 | Ram's Head (1973) | The classic V2. The default, and the Aion FX Halo reference build. |
| Op-Amp '78 | V4/V5 | The 1978 op-amp redesign: a 4558 input/gain pair and a 741 clipper. Billy Corgan's *Siamese Dream* sound. |
| Soviet '91 | Green Russian / Civil War | The Sovtek return: 390 Ω emitter resistors, 47 nF clipping caps, a huge low end, a slightly less scooped tone stack. |
| Soviet '98 | Black Russian | The later Russian circuit: 470 pF feedback caps and a leaner, grittier top end. |
| NYC 2000 | V9 reissue | The modern USA reissue sound: a deep V1-style scoop with Sovtek emitter resistors. |
| Wicker '08 | Tone Wicker | The 2008 transistor circuit with the tone-stack and wicker switches. |

The component sets come from the **Aion FX "Big Muff Versions" spreadsheet**
(compiled from Kit Rae's schematic archive), with the op-amp version from
Aion FX's **Corvus** documentation. Values that the sources leave open are
noted under *Deviations*.

## Controls

| Control | Range | Function |
|---|---|---|
| SUSTAIN | 0–10 | The stock input attenuator before the first clipper: gain and compression. |
| TONE | 0–10 | The passive high-pass / low-pass blend; noon is the classic mid scoop. |
| VOLUME | 0–10 | Output level. |
| MODEL | 7 positions | Selects the circuit version. |
| TONE BYPASS | 2 positions | Removes the tone stack. Stock on the op-amp V5 and the Tone Wicker; a documented extension on the others. |
| MIDS | Scoop / Flat / Hump | The Aion FX Halo midrange switch: stock scoop, flat mids, or a mid hump. |
| WICKER | Off / Half / Full | Opens the three 470 pF high-frequency filters. Stock on the Tone Wicker; a documented extension on the others. |

The op-amp path has no 470 pF filters, so WICKER has no effect on MODEL
Op-Amp '78.

## Signal path

The transistor versions are four common-emitter stages:

```
IN → R2/C1 → Q1 booster → SUSTAIN → Q2 clipper → Q3 clipper
   → tone stack (HP/LP blend) → Q4 recovery → VOLUME → OUT
```

* **Q1** has the 470 kΩ shunt feedback and the 470–500 pF Miller capacitor.
* **Q2 / Q3** each have the 470 kΩ feedback resistor and the anti-parallel
  1N914 pair in series with the 47 nF–1 µF clipping cap, with a 470–560 pF
  cap across the diodes. The clipping cap sets the band that is clipped;
  the 100 nF/1 µF values in the later versions are why the Russians sound
  fatter.
* The **tone stack** is the stock high-pass (series C, shunt R) blended
  with the low-pass (series R, shunt C) by the 100 kΩ TONE pot. The mid
  scoop is the overlap of the two filters.
* **Q4** is the 10 kΩ / 2.7 kΩ recovery stage, followed by the 100 kA
  VOLUME pot.

The **op-amp** version is a separate path: a 4558 inverting stage (×5.9), a
4558 non-inverting stage (×10), the 10 kΩ SUSTAIN pot, a 741 inverting
clipper (×57, three 1N914s each way in the feedback) and the 1978 passive
tone network.

### How it is solved

This is a circuit solver, not a fitted transfer function:

* Each transistor stage is an **Ebers-Moll NPN** (both junctions) on its own
  nodes, with the external network reduced analytically and a small Newton
  iteration per sample.
* Capacitors use **trapezoidal companions**; the coupling caps are modelled
  as DC-blocked high-passes so the stages keep their intended bias.
* The clipping stages add the anti-parallel diode pair and the C6/C5
  feedback network as a fourth node, solved per sample. The diode current is
  the sinh pair and is linearised in the Newton step.
* The tone stack is a four-node linear nodal solve with the TONE pot as a
  continuous conductance; the MIDS switch selects the HP/LP caps.
* The op-amp path uses the 741 feedback equation with the 330 pF cap and the
  three-plus-three diode string.

## Presets

The presets are data in [`presets/mohair.json`](presets/mohair.json);
`make presets` regenerates the checked-in DPF program table. Program 0 is
the default V2 '73 setting. The artist presets are house reconstructions of
documented rigs — no published knob positions exist for most of these
songs — and the table says so.

| Preset | Model | Source |
|---|---|---|
| V2 '73 — default | V2 '73 | Aion FX Halo 'Gilmour '73' component set |
| Gilmour — Animals | V2 '73 | Ram's Head-era V2; house reconstruction |
| Gilmour — The Wall | V2 '73 | Ram's Head into a clean Hiwatt-style backline; house reconstruction |
| Siamese Dream | Op-Amp '78 | Corgan's op-amp Muff; house reconstruction |
| Soviet Doom | Soviet '91 | Green Russian, tone down |
| Black Russian | Soviet '98 | Black Russian component set |
| NYC Wall | NYC 2000 | 2000 reissue component set |
| Wicker Bright | Wicker '08 | Wicker full |
| Wicker Half | Wicker '08 | Wicker half |
| Flat Mids | V2 '73 | Mids flat |
| Mid Hump Lead | V2 '73 | Mids hump |
| Tone Bypass Slam | V2 '73 | Tone bypass |
| Triangle Fuzz | Triangle '69 | Triangle component set |
| Clean Up | Triangle '69 | Sustain near minimum |
| Bass Muff | Soviet '91 | Green Russian, tone almost fully down |

## GUI

The faceplate is a scalable cairo drawing shared by the desktop UI and the
modgui (`plugins/Mohair/Artwork.hpp`); the modgui is rendered from the same
code at build time. The case is drawn as brushed mohair: a mottled pile, a
directional nap, a fuzzy case fringe and a fluffy rust band. The static case
is cached by the UI, so knob moves only repaint the controls. The UI keeps its aspect ratio and is resizable from 0.5×.
Linux UIs are `ui:X11UI`; Wayland works through XWayland, since LV2 has no
Wayland UI type.

## Building

```bash
git submodule update --init --recursive
make                 # LV2 + modgui, VST3, CLAP, JACK app in bin/
make NOUI=true       # DSP only
make install INSTALL_DIR=~/.lv2
make install-all     # also ~/.vst3, ~/.clap, ~/.local/bin
```

The DSP links no cairo/X11 libraries (`lv2_sep`), so the mod-host in Stom-Pi
can load the DSP binary on its own. Release builds use the
`tristantarrant/dpf-makefile-action` workflow: Linux x86_64 + arm64 (LV2,
VST3, CLAP), Windows x86_64 (VST3) and macOS x86_64 + arm64 (AU), 64-bit
only.

## Testing

`make test-all` runs:

* `test` — the raw LV2 C-API harness (`tests/mh_test.c`): the tone scoop,
  the tone sweep, bounded clipping, every model, the mids / tone-bypass /
  wicker switches, bypass-is-dry, 44.1–192 kHz and odd block sizes.
* `test-clap` — CLAP load, activate and process.
* `test-ui` — the real UI under Xvfb with XTest: host values, knob drags,
  wheel, double-click reset, model and switch clicks, the footswitch,
  resizing and a preset program change.
* `test-modgui` — headless Chrome against the cairo artwork, plus the port
  group check.

CPU: **2.96 % of one x86-64 core** at 48 kHz (default V2, 256-sample blocks),
or roughly 8–12 % of one Raspberry Pi 4 core.

## Layout

```
plugins/Mohair/
  PluginMohair.cpp     DPF wrapper
  MohairEngine.*       the circuit solver
  UIMohair.cpp         scalable cairo UI
  Artwork.hpp          the shared faceplate
  Presets.hpp          generated from presets/mohair.json
  BrandPath.hpp        the baked "dataforte" wordmark
presets/mohair.json    preset source of truth
tools/                 preset/brand/site/modgui generators
tests/                 LV2, CLAP, UI and modgui checks
site/                  website fragment (data + rendered hero)
```

## Sources

* **Aion FX Halo / "Big Muff Pi" documentation** and the *Big Muff Versions*
  spreadsheet — the traced component sets, the schematic topology and the
  midrange-switch values.
* **Aion FX Corvus** — the 1978 op-amp V4 schematic and parts list.
* **Kit Rae, The Big Muff π Page** — the version chronology, the component
  history and the schematic archive.
* **ElectroSmash, "Big Muff Pi Analysis"** — the stage-by-stage gains,
  the bias points, the clipping behaviour and the tone-stack description.
* **Coda Effects, "Big Muff tonestack: dealing with mids frequencies"** —
  the tone-stack corner frequencies and the version table.

## Deviations and estimates

* The transistors are a generic high-gain silicon NPN (Ebers-Moll, β 400),
  not the specific 2N5088 / BC550 / KT3102 parts. In this circuit the bias
  and gain are dominated by the passive network, so the difference is small.
* The diodes are a symmetric 1N914 pair (Is = 8e-15, n = 1); the vintage
  Russian and unbranded parts are no longer made.
* The **WICKER** switch is faithful on the Tone Wicker model and a
  documented brightening extension on the other transistor models; it is
  inactive on the op-amp model, which has no 470 pF filters.
* The **MIDS** switch follows the Aion Halo mod on the transistor circuits;
  the op-amp adaptation (C9/C10 selection) is our own, since the 1978 tone
  network does not have the same part positions.
* The **Tone Wicker** component set is the 2008 transistor circuit; the
  separate wicker high-pass is exposed as the WICKER switch rather than as
  a fixed part of the model.
* The clipper's small-signal input impedance and the stage-to-stage AC
  loading are approximated resistively; the DC bias and the nonlinear
  clipping are solved. The audible result is checked against the published
  stage gains and tone-stack corners.
* The op-amp 741's finite slew rate is not modelled; the 330 pF feedback
  cap and the diode clamp dominate its bandwidth.
* The **TONE BYPASS** level jump is the real insertion-loss change; it is
  not level-compensated, just as on the pedal.

## Licence

GPL-2.0-or-later. The Bitcount Grid Double font is SIL OFL 1.1
(`plugins/Mohair/fonts/OFL-Bitcount.txt`).
