Fork of [PolyGlide-DreamSynth](https://github.com/Magenta-6/PolyGlide-DreamSynth) 1.0.0 by Magenta-6.
The sound engine, parameters, plugin ID and preset format are the same: projects and presets made with the
original keep working.

## 1.1.0 (2026-12-31)

**New**

- Runs on Linux as well as on Windows.
- Preset menu, sorted by kind of sound, with ticks at the current preset and two arrows to step through.
  Before, every preset had to be opened with a file dialog.
- The 49 presets are inside the plugin. Presets you save appear in the menu under "My presets".
- "LOAD FILE" reads WAV, AIFF, FLAC, OGG and MP3. Short files are taken as a single cycle, as before. From a
  longer recording the plugin cuts out one cycle of the note; before, the whole recording was squeezed into
  one cycle, which only gave noise. Recordings of single notes work best.
- Double click or middle click on a knob or slider sets its default value. Right click offers the default value and the
  one of the preset.
- The name of the preset and of loaded waveforms is kept in the project, and a `*` shows that a knob was changed.

**Fixed**

- The three filter frequencies told the DAW wrong default values (37 Hz instead of 1800 Hz for filter 1).
- A new instance showed every knob at zero, and a project saved without touching the knobs was silent when
  it was opened again. The plugin now begins with its intended start values.
- Linux: while a file dialog was open, the whole DAW stood still, and with KDE the dialog could open behind the
  plugin window. Now the DAW keeps running and the dialog is in front. It only shows files of the right kind.
- Windows: presets and audio files in folders with umlauts or other special characters.

**Known**

- As in the original, chords only glide if all keys were released before the next chord and the old one still
  rings out. Legato playing does not glide.
- macOS is not offered; nobody has built or tried it there.
