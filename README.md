# jhf2shx

Convert Hershey (`.jhf`) vector fonts to Autodesk single-line (`.shx`) fonts, with a live preview.
Plain Win32 API, C, single source file. No framework, no runtime dependencies.

```
jhf2shx.exe                     open the GUI
jhf2shx.exe font.jhf            open the GUI with a font loaded
jhf2shx.exe --convert in.jhf out.shx    headless conversion (exit 0 ok, 1 fail, 2 usage)
```

## GUI

- **Open .JHF...** loads a Hershey font
- **Text** edit: sample text drawn in the preview
- **Size** slider: text height in pixels (8..120)
- **Preview**: rendered from the encoded SHX bytes decoded back (not from the JHF directly)
- **Save .SHX...** writes the converted font
- Status line: font name, glyph count, SHX byte size, ascent/descent

## Build

Needs MinGW-w64 gcc + windres (tested with w64devkit 2.12.1, GCC 16.2.0):

```
make
```

Produces `jhf2shx.exe` (Unicode, per-monitor DPI aware, common controls v6 manifest).

## Formats

### JHF input

- One glyph per line: 5-char glyph code, 3-char pair count, then `count` 2-char pairs.
- Pair coordinate = `c - 'R'`. **Y axis points down** (ascenders negative y, descenders positive y).
- Line order maps to ASCII 32..126; the code field is decorative (`timesr.jhf` has junk codes).
- First pair is the left/right bearing. Remaining pairs are stroke points; a pair whose first
  char is space lifts the pen. Single-pair lines (space) are bearings only.

### SHX output (`AutoCAD-86 unifont 1.0`)

```
"AutoCAD-86 unifont 1.0\r\n\x1a"
u32  count = entries + 1
u16  infoLen
info: name\0 + above + below + modes(0) + 0,0,0
count-1 entries: u16 code, u16 len, data[len]
data: 0x00 (shape-name NUL) + commands
```

Commands used: `0x00` end, `0x01` pen down, `0x02` pen up, `0x08 dx dy` signed XY
displacement. Y is negated from JHF (SHX is y-up); glyphs are shifted so pen starts at
x=0; advance width = `(right - left) + 1`, emitted as the final pen-up move to `(advance, 0)`.
Layout verified byte-for-byte against a real Autodesk `SIMPLEX8.shx`.

## Validation

`tools/validate_shx.py in.jhf out.shx` is an independent Python decoder: it re-parses the
SHX, checks header/count/lengths/trailing bytes, `above`/`below`/`modes`, glyph code set =
95 ASCII glyphs, and that every decoded stroke point and advance width equals the JHF
geometry. Sample fonts: `scriptc.jhf` (9212 bytes), `timesr.jhf` (7660 bytes), both pass.

`tools/shot.ps1` captures a screenshot of the running GUI for visual checks.

## Scope / known limits

- Text fonts only: ASCII 32..126, horizontal writing mode (`modes = 0`).
- No SHX advanced codes (arcs, directional vectors, glyph references) are emitted or decoded.
- Not opened in AutoCAD itself (no CAD app on the build machine); compatibility is judged
  by layout match with the real Autodesk sample file and the independent validator.
- `.shx` files written are binary; GitHub/`git diff` will not show them meaningfully
  (they are gitignored anyway).

See [SPEC.md](SPEC.md) for the original design notes.
