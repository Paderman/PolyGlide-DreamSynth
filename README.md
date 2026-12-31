# PolyGlide-DreamSynth for Linux and Windows

A fork of [PolyGlide-DreamSynth](https://github.com/Magenta-6/PolyGlide-DreamSynth) by Magenta-6, a free VST3
synthesizer with polyphonic chord glide. New here: a Linux version, a preset menu with arrows, all presets
inside the plugin, and waveforms from WAV, AIFF, FLAC, OGG and MP3 files. [What has changed](CHANGES.md)

![The window with the preset menu](Images/preset-menu.png)

## Download and install

1. Get the ZIP file for your system from [Releases](https://github.com/Paderman/PolyGlide-DreamSynth/releases) and unpack it.
2. Copy the folder `PolyGlide-DreamSynth.vst3` as a whole
   - **Linux** to `~/.vst3`
   - **Windows** to `C:\Program Files\Common Files\VST3`. If the original is there, delete it first:
     it is a single file with the same name.
3. Let your DAW scan for plugins again.

Nothing has to be compiled or installed besides. 64-bit Intel/AMD only; Linux from about 2022 on (Ubuntu 22.04,
Debian 12, Fedora 36 or newer). File dialogs on Linux use `kdialog` or `zenity`, one of which every common desktop has.

Building it yourself: see the first lines of [build.sh](build.sh).

---

# The original description

**Native 64-bit VST3 Synthesizer featuring a Polyphonic Chord Glide & 3-Filter Engine, built with the Steinberg VST3 SDK and VSTGUI for MuLab 10.**

---

## Main Idea & Purpose

Traditional portamento is almost always locked to monophonic leads, forcing chords to jump abruptly from one voicing to the next. **PolyGlide-DreamSynth** brings fluid, liquid pitch-gliding to full polyphony—allowing individual voices in a chord or drone arrangement to drift and resolve organically into new harmonies.

Designed specifically with ambient production, slow-moving chord progressions, and MuLab 10 workflows in mind, it pairs dual oscillators that load your own waveforms with a flexible 3-filter serial/parallel routing matrix, deep envelope/LFO modulation, and an integrated `README` reference right in the plugin header.

![Description](Images/PolyGlide-DreamSynth_GUi-01.jpg)

## Architecture & Key Features

* **Dual Oscillator Engine (`OSC 1` & `OSC 2`)**
  * Independent enable toggles (`ON`), waveform dropdowns, **`LOAD FILE`** custom waveform loading, `VOL`, `FINE` tuning (`ct`), and `AIPS` shaping.
* **Ring & Noise Aux**
  * Independent `RING` modulation and `NOISE` generator toggles with dedicated `LEVEL` controls for gritty harmonics and atmospheric air.
* **Pitch Env & LFO**
  * Dedicated pitch envelope (`ENV AMT` in semitones, `DECAY` in ms) and pitch LFO (`LFO HZ`, `LFO AMT` in cents).
* **3-Filter Routing Engine (`FILTER 1`, `FILTER 2`, `FILTER 3`)**
  * Three multimode resonant filters with `FREQ` (Hz) and `RESO` (Q) controls, Filter 1 envelope depth (`ENV`), and optional serial chaining (`SER F1` / `SER F2`).
  * Dedicated **Filter Env & LFO** (`ATK`, `DEC`, `SUS`, `REL`, `LFO HZ`, `LFO AMT`).
* **Polyphonic Chord Glide & Master**
  * `GLIDE ON` toggle, `GLIDE MS` portamento time, `MASTER` output trim (`dB`), and `DELAY` control.
* **Amp Envelope (ADSR) & Distortion**
  * Long-tail vertical ADSR faders (`ATTACK`, `DECAY`, `SUSTAIN`, `RELEASE`) and an output **Distortion Drive** stage (`ON` / `DRIVE`).
* **Custom Vector VSTGUI (`920×580`)**
  * Hardware-inspired dark-navy/cyan interface with custom `VectorKnob` rotaries, `VectorToggle` switches, inline editable `CTextEdit` value readouts, and an in-window **`README`** pop-out overlay.

---

## Preset File Format (`.pgpreset`)

* User patches saved and recalled via **`SAVE PRESET`** and the preset menu use the **`.pgpreset`** format.
* `.pgpreset` is a compact **binary IEEE-754 32-bit floating-point** parameter dump storing the plugin's state for portable patch recall alongside your DAW project state.
* Because it is raw binary data (not plain-text JSON or XML), **do not edit `.pgpreset` files in a text editor**.

---

## Building

The original was built with C++17 against the Steinberg VST3 SDK (`SMTG_AddVST3Library`) and VSTGUI, targeting Windows x64 (`PolyGlide-DreamSynth.vst3`) for MuLab 10.

## License
This project is licensed under the GNU Affero General Public License v3.0 - see the [LICENSE](LICENSE) file for details.
Parts by others: see [licenses](licenses) and [third_party](third_party/README.md).

## Attribution
PolyGlide-DreamSynth is made available at no cost. Please credit Magenta6/Google Lyria 3.5 
