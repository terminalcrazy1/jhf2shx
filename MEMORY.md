# jhf2shx memory

- Goal: simple GUI `.jhf` (Hershey) -> `.shx` (AutoCAD single-line) converter + preview. User approved spec 2026-12-28. DONE + validated.
- UI: raw Win32 API, C, single file `src/jhf2shx.c`. Build: `make` needs `~/tools/w64devkit/bin` on PATH (w64devkit 2.12.1, GCC 16.2.0). Links comctl32/comdlg32/gdi32/user32, manifest in `res/`. `-municode -mwindows`.
- **JHF is y-DOWN**, baseline y=+9 (caps y=-12). Encoder baseline-anchors: SHX y = baseline - jhf y (caps 0..21, descenders negative). Baseline derived as modal bottom ink y of A-Z (fallback 9). `above`=cap height 21, `below`=descent (7 timesr/futural, 12 scriptc) - matches Fusion modern fonts (romans 21/7, scriptc 21/12). Old centered convention (above=below=16, y=-jhf) was wrong for Fusion.
- Fusion SHX scaling: scale = text size / header `above` (SHFontParser.dll `divsd [rcx+0x190]`); old above=16 with 21-unit caps rendered cap = 21/16 = 1.31x requested height (1mm -> 1.31mm). Fixed 2026-12-30; output no longer byte-identical to legacy futural.shx (shifted +9, header 21/7).
- SHX target `AutoCAD-86 unifont 1.0`. Stream: 00 end, 01 pen down, 02 pen up, 08 dx dy. Advance = final pen-up X. Preview uses same size/above scale as Fusion.
- JHF lines -> ASCII 32+ in order; code field decorative (timesr junk). pair0 = bearings; space+R = pen up.
- `Font` struct ~6MB -> never put on stack (stack overflow crash); always calloc.
- `WINDOW/STATIC` handle assignment bug fixed (S.hStatus now assigned, status text shows).
- Validate: `powershell -File tools/validate_shx.ps1 in.jhf out.shx` (independent PS decoder; both test fonts OK, 95 glyphs, 9212/7660 bytes). No python tools: PS-only `tools/`.
- PS gotchas in validator: hashtable keys from `[BitConverter]::ToUInt16` are UInt16 -> cast `[int]` or lookup by int fails; don't name vars same as `[string]` params (coerces).
- CLI: `jhf2shx.exe --convert in.jhf out.shx` (argv[0] is "--convert", args at [1],[2]). GUI preload arg works with quoted spaces.
- Test fonts in repo: `fonts/scriptc.jhf`, `fonts/timesr.jhf` (copies of `~/Downloads/` originals).
- App icon: `res/jhf2shx.ico` (16/32/48 DIB + 256 PNG, white bold serif capital "A" on black, rendered from Times New Roman via PS System.Drawing 4x supersample), rc `1 ICON`, loaded via `LoadIconW(hInst, MAKEINTRESOURCEW(1))` + `hIconSm` via `LoadImageW`.
- Screenshots: `tools/shot.ps1 -Exe exe -Arg path -Out png` (PowerShell -File quote handling: pass unquoted path, script quotes if spaces). `PrintWindow` hwnd flags 2.
- git repo at ~/jhf2shx, commits lowercase plain. Pushed to https://github.com/terminalcrazy1/jhf2shx (public, main).
- History built component by component: spec, scaffolding, jhf parser (+info probe), shx encoder (+convert), shx decoder+preview, gui controls/dialogs, validator tool, shot helper, readme, memory; then PS-only tools, app icon, test fonts.
