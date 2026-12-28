# Independent validator for jhf2shx output.
#
# Usage: powershell -File tools/validate_shx.ps1 in.jhf out.shx
#
# Checks the SHX layout mirrors AutoCAD-86 unifont (as in real SIMPLEX8.shx) and
# that decoded strokes/advance equal the source JHF geometry.

param(
    [Parameter(Mandatory = $true)][string]$JhfPath,
    [Parameter(Mandatory = $true)][string]$ShxPath
)

$ErrorActionPreference = 'Stop'

function Get-Canon($strokes) {
    $parts = foreach ($s in $strokes) { (@($s) -join ';') }
    return (@($parts) -join '|')
}

function Parse-Jhf([string]$path) {
    $text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($path))
    $glyphs = @{}
    $idx = 0
    $maxY = $null
    $minY = $null
    foreach ($raw in ($text -split "`n")) {
        $line = $raw.TrimEnd("`r")
        if ($line.Trim().Length -eq 0) { continue }
        if ($idx -gt (126 - 32)) { break }
        $m = [regex]::Match($line, '^\s*(\d+)\s+(\d+)(.*)$')
        if (-not $m.Success) { continue }
        $count = [int]$m.Groups[2].Value
        $data = $m.Groups[3].Value
        $code = 32 + $idx
        $idx++
        if ($data.Length -lt $count * 2) { $count = [int][math]::Floor($data.Length / 2) }
        $left = 0
        $right = 0
        $strokes = New-Object System.Collections.ArrayList
        $cur = $null
        for ($i = 0; $i -lt $count; $i++) {
            $cx = [int]$data[2 * $i]
            $cy = [int]$data[2 * $i + 1]
            if ($i -eq 0) {
                $left = $cx - 82
                $right = $cy - 82
            }
            elseif ($cx -eq 32) {
                $cur = $null
            }
            else {
                if ($null -eq $cur) {
                    $cur = New-Object System.Collections.ArrayList
                    [void]$strokes.Add($cur)
                }
                $px = $cx - 82 - $left
                $py = -($cy - 82)   # JHF is y-down, SHX is y-up
                [void]$cur.Add("$px,$py")
                if ($null -eq $maxY -or $py -gt $maxY) { $maxY = $py }
                if ($null -eq $minY -or $py -lt $minY) { $minY = $py }
            }
        }
        $glyphs[$code] = [pscustomobject]@{ Strokes = (Get-Canon $strokes); Adv = ($right - $left + 1) }
    }
    return [pscustomobject]@{ Glyphs = $glyphs; MaxY = $maxY; MinY = $minY }
}

function Decode-Stream([byte[]]$bytes, [int]$off, [int]$len) {
    $strokes = New-Object System.Collections.ArrayList
    $cur = $null
    $pen = $false
    $x = 0
    $y = 0
    $i = $off
    $end = $off + $len
    while ($i -lt $end) {
        $c = [int]$bytes[$i]
        $i++
        if ($c -eq 0) { break }
        elseif ($c -eq 1) {
            $pen = $true
            $cur = New-Object System.Collections.ArrayList
            [void]$cur.Add("$x,$y")   # pen-down starts the stroke at the current point
            [void]$strokes.Add($cur)
        }
        elseif ($c -eq 2) {
            $pen = $false
            $cur = $null
        }
        elseif ($c -eq 8) {
            if ($i + 2 -gt $end) { throw "truncated 08 command" }
            $dx = [int]$bytes[$i]; if ($dx -gt 127) { $dx -= 256 }
            $dy = [int]$bytes[$i + 1]; if ($dy -gt 127) { $dy -= 256 }
            $i += 2
            $x += $dx
            $y += $dy
            if ($pen) { [void]$cur.Add("$x,$y") }
        }
        else { throw ("unexpected command byte 0x{0:x2}" -f $c) }
    }
    return [pscustomobject]@{ Strokes = (Get-Canon $strokes); Adv = $x }
}

function Parse-Shx([string]$path) {
    $b = [IO.File]::ReadAllBytes($path)
    $hdr = [Text.Encoding]::ASCII.GetBytes("AutoCAD-86 unifont 1.0`r`n" + [char]26)
    if ($b.Length -lt $hdr.Length + 8) { throw "bad header" }
    for ($k = 0; $k -lt $hdr.Length; $k++) {
        if ($b[$k] -ne $hdr[$k]) { throw "bad header" }
    }
    $p = $hdr.Length
    $count = [BitConverter]::ToUInt32($b, $p); $p += 4
    $ilen = [BitConverter]::ToUInt16($b, $p); $p += 2
    if ($ilen -lt 1 -or $p + $ilen -gt $b.Length) { throw "bad info length" }
    $info = New-Object byte[] $ilen
    [Array]::Copy($b, $p, $info, 0, $ilen)
    $p += $ilen

    $nul = [Array]::IndexOf($info, [byte]0)
    if ($nul -lt 0 -or $nul + 3 -ge $ilen) { throw "bad info block" }
    $name = [Text.Encoding]::ASCII.GetString($info, 0, $nul)
    $above = [int]$info[$nul + 1]
    $below = [int]$info[$nul + 2]
    $modes = [int]$info[$nul + 3]

    $entries = @{}
    for ($n = 0; $n -lt ($count - 1); $n++) {
        if ($p + 4 -gt $b.Length) { throw "truncated entry header" }
        $code = [BitConverter]::ToUInt16($b, $p)
        $len = [BitConverter]::ToUInt16($b, $p + 2)
        $p += 4
        if ($p + $len -gt $b.Length) { throw "entry $code overruns file" }
        $entries[[int]$code] = [pscustomobject]@{ Off = $p; Len = $len }
        $p += $len
    }
    if ($p -ne $b.Length) { throw "trailing bytes: parsed $p of $($b.Length)" }
    return [pscustomobject]@{
        Bytes = $b; Name = $name; Above = $above; Below = $below; Modes = $modes; Entries = $entries
    }
}

try {
    $jhfInfo = Parse-Jhf $JhfPath
    $shxInfo = Parse-Shx $ShxPath

    $expAbove = if ($null -eq $jhfInfo.MaxY) { 1 } else { [math]::Max([int]$jhfInfo.MaxY, 1) }
    $expBelow = if ($null -eq $jhfInfo.MinY) { 0 } else { [math]::Max(0, -[int]$jhfInfo.MinY) }
    if ($shxInfo.Above -ne $expAbove) { throw "above $($shxInfo.Above) != $expAbove" }
    if ($shxInfo.Below -ne $expBelow) { throw "below $($shxInfo.Below) != $expBelow" }
    if ($shxInfo.Modes -ne 0) { throw "modes $($shxInfo.Modes)" }
    if (-not $shxInfo.Name) { throw "empty font name" }

    $extra = @($shxInfo.Entries.Keys | Where-Object { $_ -notin $jhfInfo.Glyphs.Keys } | Sort-Object)
    $missing = @($jhfInfo.Glyphs.Keys | Where-Object { $_ -notin $shxInfo.Entries.Keys } | Sort-Object)
    if ($extra.Count -or $missing.Count) {
        throw "glyph code sets differ: extra=$($extra -join ',') missing=$($missing -join ',')"
    }
    if ($shxInfo.Entries.Count -ne 95) { throw "expected 95 glyphs, got $($shxInfo.Entries.Count)" }

    $bad = 0
    foreach ($code in ($jhfInfo.Glyphs.Keys | Sort-Object)) {
        $e = $shxInfo.Entries[$code]
        $d = $e.Off
        if ($shxInfo.Bytes[$d] -ne 0) { throw "glyph $code missing name NUL" }
        if ($shxInfo.Bytes[$d + $e.Len - 1] -ne 0) { throw "glyph $code missing end byte" }
        $dec = Decode-Stream $shxInfo.Bytes ($d + 1) ($e.Len - 1)
        $exp = $jhfInfo.Glyphs[$code]
        if ($dec.Strokes -ne $exp.Strokes -or $dec.Adv -ne $exp.Adv) {
            $bad++
            Write-Output "MISMATCH glyph ${code}: adv $($dec.Adv) vs $($exp.Adv)"
        }
    }
    if ($bad -ne 0) { throw "$bad glyphs mismatch" }

    Write-Output ("OK: {0}, {1} glyphs, above={2} below={3}, {4} bytes, all strokes/advance match" -f `
            $shxInfo.Name, $shxInfo.Entries.Count, $shxInfo.Above, $shxInfo.Below, $shxInfo.Bytes.Length)
}
catch {
    Write-Error $_
    exit 1
}
