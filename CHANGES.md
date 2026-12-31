Fork of [PolyGlide-DreamSynth](https://github.com/Magenta-6/PolyGlide-DreamSynth) 1.0.0 by Magenta-6.
The sound engine, parameters, plugin ID and preset format are the same: projects and presets made with the
original keep working.

## 1.1.0 (2026-12-31)

**New**

- Runs on Linux as well as on Windows.
- Preset menu, sorted by kind of sound, with two arrows to step through. Before, every preset had to be
  opened with a file dialog.
- The 49 presets are inside the plugin. Presets you save appear in the menu under "My presets".

**Fixed**

- A new instance showed every knob at zero, and a project saved without touching the knobs was silent when
  it was opened again. The plugin now begins with its intended start values.
- Windows: presets and WAV files in folders with umlauts or other special characters.

**Known**

- As in the original, chords only glide if all keys were released before the next chord and the old one still
  rings out. Legato playing does not glide.
- macOS is not offered; nobody has built or tried it there.
