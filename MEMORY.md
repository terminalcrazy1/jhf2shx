# jhf2shx memory

- Goal: simple GUI `.jhf` (Hershey) -> `.shx` (AutoCAD single-line) converter + preview. User approved spec 2026-12-28. DONE + validated.
- UI: raw Win32 API, C, single file `src/jhf2shx.c`. Build: `make` needs `~/tools/w64devkit/bin` on PATH (w64devkit 2.12.1, GCC 16.2.0). Links comctl32/comdlg32/gdi32/user32, manifest in `res/`. `-municode -mwindows`.
- **JHF is y-DOWN** (ascenders neg y, descenders pos y); SHX y-up -> negate y in encoder + extents. Easy to get wrong; preview upside-down if missed.
- SHX target `AutoCAD-86 unifont 1.0`, layout verified vs real SIMPLEX8.shx. Stream: 00 end, 01 pen down, 02 pen up, 08 dx dy. Advance = final pen-up X. `above`=16 `below`=21 (scriptc), 16/16 (timesr).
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
