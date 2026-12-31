# jhf2shx spec

Convert Hershey `.jhf` vector fonts to Autodesk single-line `.shx` fonts, with preview.
Win32 API, C, single file, MinGW-w64 gcc (same toolkit approach as Rufus: no framework).

## Formats

### JHF (Hershey / James Hurt format)

- Text lines, one glyph per line.
- Line = 5-char glyph code, 3-char vertex count, then `count` 2-char coordinate pairs.
- Pair value = `(c - 'R')`, so `'R'` = 0, y-down (baseline at y=+9, caps at y=-12, descenders positive).
- Glyph code field is decorative: lines map to ASCII 32, 33, ... in file order.
  (`libhersheyfont` indexes sequentially; `timesr.jhf` has junk codes `12345`.)
- First pair = left/right bearing. Remaining pairs = points; a pair starting with
  space = pen up (end of stroke). 1-pair lines (space) have bearings only.
- Only ASCII 32..126 kept as glyphs.

### SHX (AutoCAD-86 unifont)

```
"AutoCAD-86 unifont 1.0\r\n\x1a"
u32  count = entries + 1
u16  infoLen
info: name + NUL + above(u8) + below(u8) + modes(u8=0 horizontal) + 0,0,0
count-1 sequential entries:
    u16 code, u16 len, data[len]
data = 0x00 (shape-name NUL) + command stream (read forward)
```

Command stream bytes: `0x00` end, `0x01` pen down, `0x02` pen up,
`0x08 dx dy` signed XY displacement (draws iff pen down).
Advance width = X of pen after final pen-up move (AutoCAD native model).

### Conversion

- Baseline = modal bottom ink y of A-Z in JHF (9 for standard Hershey grids; fallback 9).
- Glyphs are baseline-anchored like Autodesk's modern SHX fonts: `x' = x - left`,
  `y' = baseline - y` (baseline = SHX y 0, caps to +21, descenders negative).
- `above` = cap height = `baseline - min uppercase y` (21);
  `below` = descent = `max glyph y - baseline` (7 timesr/futural, 12 scriptc).
  Matches modern Autodesk headers (romans.shx 21/7, scriptc.shx 21/12).
  Fusion scales SHX glyphs by `text size / above`, so cap height = requested text height.
- Legacy AutoCAD Hershey SHX files instead use `above=below=16` and glyphs centered on y=0;
  that made Fusion render caps at 21/16 = 1.31x the requested height.
- Each stroke: pen up, move to start via `08 dx dy`, pen down, then `08 dx dy` per point.
- End: pen up, move to `(advance, 0)` where `advance = (right - left) + 1`.
- Long displacements split into chunks of +-127.
- Empty glyphs (space) = pen up + advance move only.
- info name = uppercase JHF file stem.

## GUI (plain Win32, Unicode, wWinMain)

- `Open .JHF...` button + filename label
- Sample text edit (default all printable ASCII)
- Size slider (text height px, 8..120, default 40)
- Preview child window: draws from the **encoded SHX bytes re-decoded**, GDI lines,
  wraps text at window width, baseline per row
- `Save .SHX...` button (enabled after load)
- Status line: glyph count, SHX byte size

## CLI

`jhf2shx.exe --convert in.jhf out.shx` headless convert, exit 0/1.
`jhf2shx.exe file.jhf` opens GUI preloaded.

## Acceptance

1. Opens `scriptc.jhf` / `timesr.jhf`, status shows 95 glyphs, no crash on
   space/point-only/stray-code lines.
2. Exported `.shx` matches SIMPLEX8.shx layout invariants and parses/renders
   with independent Python validator; strokes match JHF geometry exactly.
3. Preview draws sample text (screenshot check).
4. Build: `make` in `src/` (w64devkit gcc).
