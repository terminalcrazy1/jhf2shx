"""Independent validator for jhf2shx output.

Usage: python validate_shx.py in.jhf out.shx

Checks the SHX layout mirrors AutoCAD-86 unifont (as in real SIMPLEX8.shx) and
that decoded strokes/advance equal the source JHF geometry.
"""
import re
import sys

HDR = b"AutoCAD-86 unifont 1.0\r\n\x1a"
LINE_RE = re.compile(r'^\s*(\d+)\s+(\d+)(.*)$')


def parse_jhf(path):
    glyphs = {}
    idx = 0
    for line in open(path, 'rb').read().decode('latin1').splitlines():
        if not line.strip():
            continue
        if idx > 126 - 32:
            break
        m = LINE_RE.match(line)
        if not m:
            continue
        count = int(m.group(2))
        data = m.group(3)
        ascii_code = 32 + idx
        idx += 1
        if len(data) < count * 2:
            count = len(data) // 2
        left = right = 0
        strokes = []
        cur = None
        for i in range(count):
            cx, cy = data[2 * i], data[2 * i + 1]
            if i == 0:
                left = ord(cx) - 82
                right = ord(cy) - 82
            elif cx == ' ':
                cur = None
            else:
                if cur is None:
                    cur = []
                    strokes.append(cur)
                cur.append((ord(cx) - 82 - left, -(ord(cy) - 82)))
        glyphs[ascii_code] = (strokes, right - left + 1)
    return glyphs


def decode_stream(d):
    """Returns (strokes, advance_x). d = command bytes after shape-name NUL."""
    strokes = []
    cur = None
    pen = False
    x = y = 0
    i = 0
    while i < len(d):
        c = d[i]
        i += 1
        if c == 0:
            break
        elif c == 1:
            pen = True
            cur = [(x, y)]  # pen-down starts the stroke at the current point
            strokes.append(cur)
        elif c == 2:
            pen = False
            cur = None
        elif c == 8:
            assert i + 2 <= len(d), "truncated 08 command"
            dx = d[i] - 256 if d[i] > 127 else d[i]
            dy = d[i + 1] - 256 if d[i + 1] > 127 else d[i + 1]
            i += 2
            x += dx
            y += dy
            if pen:
                cur.append((x, y))
        else:
            raise AssertionError(f"unexpected command byte 0x{c:02x}")
    return strokes, x


def parse_shx(path):
    b = open(path, 'rb').read()
    assert b.startswith(HDR), "bad header"
    p = len(HDR)
    count = int.from_bytes(b[p:p + 4], 'little'); p += 4
    ilen = int.from_bytes(b[p:p + 2], 'little'); p += 2
    info = b[p:p + ilen]; p += ilen
    name, _, rest = info.partition(b'\x00')
    above, below, modes = rest[0], rest[1], rest[2]
    entries = {}
    for _ in range(count - 1):
        code = int.from_bytes(b[p:p + 2], 'little')
        ln = int.from_bytes(b[p + 2:p + 4], 'little')
        p += 4
        entries[code] = b[p:p + ln]
        p += ln
    assert p == len(b), f"trailing bytes: parsed {p} of {len(b)}"
    return name.decode('latin1'), above, below, modes, entries


def main(jhf_path, shx_path):
    glyphs = parse_jhf(jhf_path)
    name, above, below, modes, entries = parse_shx(shx_path)

    exp_above = max((y for st, _ in glyphs.values() for s in st for _, y in s), default=1)
    exp_below = max((0, -min((y for st, _ in glyphs.values() for s in st for _, y in s), default=0)))
    assert above == max(exp_above, 1), f"above {above} != {exp_above}"
    assert below == exp_below, f"below {below} != {exp_below}"
    assert modes == 0, f"modes {modes}"
    assert name, "empty font name"

    assert set(entries) == set(glyphs), (
        f"glyph code sets differ: extra={sorted(set(entries) - set(glyphs))[:5]} "
        f"missing={sorted(set(glyphs) - set(entries))[:5]}")
    for code, data in entries.items():
        assert data[:1] == b'\x00', f"glyph {code} missing name NUL"
        assert data[-1:] == b'\x00', f"glyph {code} missing end byte"
    assert len(entries) == 95, f"expected 95 glyphs, got {len(entries)}"

    bad = 0
    for code in sorted(glyphs):
        exp_strokes, exp_adv = glyphs[code]
        strokes, adv = decode_stream(entries[code][1:])
        # drop zero-length strokes normalization: compare as sets of point lists
        if strokes != exp_strokes or adv != exp_adv:
            bad += 1
            print(f"MISMATCH glyph {code}: adv {adv} vs {exp_adv}, "
                  f"strokes {strokes[:1]} vs {exp_strokes[:1]}")
    assert bad == 0, f"{bad} glyphs mismatch"
    print(f"OK: {name}, {len(entries)} glyphs, above={above} below={below}, "
          f"{len(open(shx_path, 'rb').read())} bytes, all strokes/advance match")


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
