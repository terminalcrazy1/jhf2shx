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

Produces `jhf2shx.exe` (Unicode, per-monitor DPI aware, common controls v6 manifest, embedded app icon).

## Layout

- `src/jhf2shx.c` — whole app: JHF parser, SHX encoder/decoder, Win32 GUI, `--convert` CLI
- `res/` — resource script, v6 manifest + DPI awareness, app icon (`jhf2shx.ico`); `windres` compiles it into the exe
- `fonts/` — test fonts (`scriptc.jhf`, `timesr.jhf`) used for validation and preview checks
- `tools/` — PowerShell dev helpers: `validate_shx.ps1` (SHX round-trip validator), `shot.ps1` (GUI screenshot)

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
displacement. Y is measured up from the baseline: glyphs are shifted so pen starts at
x=0 and y=0 is the Hershey baseline (jhf y=9; caps reach +21, descenders go negative);
advance width = `(right - left) + 1`, emitted as the final pen-up move to `(advance, 0)`.
`above` = cap height (21), `below` = descent (7 for timesr/futural, 12 for scriptc) —
same baseline-anchored header convention as Autodesk's modern SHX fonts (romans.shx
21/7, scriptc.shx 21/12). Fusion and the preview scale glyphs by `text size / above`,
so 1 mm text height gives 1 mm cap height. Legacy AutoCAD Hershey SHX files instead
center glyphs on y=0 with `above=below=16`, which Fusion renders 21/16 = 1.31x too tall.

## Validation

`powershell -File tools/validate_shx.ps1 in.jhf out.shx` is an independent PowerShell
decoder: it re-parses the SHX, checks header/count/lengths/trailing bytes, `above`/`below`/`modes`,
glyph code set = 95 ASCII glyphs, and that every decoded stroke point and advance width equals
the JHF geometry.

```
powershell -File tools/validate_shx.ps1 fonts/scriptc.jhf scriptc.shx   # 9212 bytes
powershell -File tools/validate_shx.ps1 fonts/timesr.jhf timesr.shx     # 7660 bytes
```

`tools/shot.ps1` captures a screenshot of the running GUI for visual checks.
- `.shx` files written are binary; GitHub/`git diff` will not show them meaningfully
  (they are gitignored anyway).

See [SPEC.md](SPEC.md) for the original design notes.
