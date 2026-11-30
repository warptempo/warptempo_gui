#!/usr/bin/env python3
"""THE TABLET'S COLOR ROAD for captures and mocks (the rule measured on the architect's glass
2026-10-22; the record is tools/mockup/README.md).

THE RULE: THE iCCP TAG SAYS WHAT THE BYTES ARE. His viewer, Samsung Gallery, honors a
PNG's Display-P3 tag: a TAGGED file's bytes are shown as Display-P3 coordinates, an
UNTAGGED file's as sRGB. The app's window is an ordinary sRGB layer (architect
2026-11-29); the compositor converts it into the panel's Display-P3 output, and the
screencap holds THAT output under the device's 520-byte Display-P3 tag, so A TABLET
SCREENCAP'S TAG IS TRUE (measured by the planner 2026-11-29: the title bar's 2F343F reads
30343E, the body's 383C4A 393C49, the accent 5294E2 6292DC, each srgb_to_p3 of the
authored word; README.md). Hence:
  * capture keeps the file as the device wrote it, the bytes and the tag untouched (P3
    bytes, tagged: right as it is in the Gallery);
  * the authored hex is one verb away: `road.py srgb <capture> <out>` (the tag believed)
    gives back the authored sRGB bytes, untagged;
  * a color inserted into a TAGGED file goes through srgb_to_p3; into an UNTAGGED file (a
    fresh PIL canvas, or srgb's output) it is the plain sRGB byte. Never P3 bytes untagged
    (pale) or sRGB bytes tagged (hot).
Whether the tagged capture and its untagged sRGB conversion read in the Gallery on the
glass as the live app does is his eye's to say (README.md's NOT MEASURED): both are
expected to match.

    road.py capture <name> [--device D]   screencap the tablet to /sdcard/Download/<name>.png
                                          (the media scanner told) and ./<name>.png, kept as
                                          the device wrote it (P3 bytes, the device's tag);
                                          the printed line says which profile came
    road.py srgb <in.png> <out.png> [--bytes srgb|p3]
                                          an untagged sRGB file from any file (a tagged one
                                          converted P3 -> sRGB, clipped to the sRGB gamut)
    road.py p3 <in.png> <out.png> [--bytes srgb|p3]
                                          a tagged P3 file from any file (an untagged one
                                          converted sRGB -> P3, tagged with the device's profile)
    --bytes names the input's bytes where its tag misstates them, a general override
    (no known case today: a tablet screencap's tag is true since 2026-11-29). Without it
    the tag is believed.
    road.py check <png...>                each file's kind (tagged or not) and sample means

As a library: srgb_to_p3(arr) and p3_to_srgb(arr) on uint8 H x W x 3 arrays; TAG the
520-byte Skia Display-P3 profile the tablet's screencap writes (display_p3.icc beside
this file). Verified 2026-10-22: srgb_to_p3 reproduces the tablet's own sRGB -> P3
conversion of that day on 3,302,322 of 3,317,760 pixels of one screen, the rest
antialiased edges within one step (README.md's proof).
"""
import os
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
TAG = open(os.path.join(HERE, 'display_p3.icc'), 'rb').read()
DEVICE_DEFAULT = '192.168.1.87:5555'
DOWNLOAD = '/sdcard/Download'


# ---- sRGB <-> Display-P3, the file verbs' math. Both spaces D65 (0.3127, 0.3290) and both
# on IEC 61966-2-1's transfer curve, so no chromatic adaptation enters: decode each byte
# through the curve, one 3x3 on the linear triple, encode back through the same curve to
# the nearest byte. Each RGB -> XYZ matrix is the textbook construction from its primaries
# and the white (the primaries' XYZ as columns, each scaled so the white is their sum):
#   sRGB (IEC 61966-2-1)          R 0.64/0.33   G 0.30/0.60   B 0.15/0.06
#   Display-P3 (DCI-P3 primaries) R 0.680/0.320 G 0.265/0.690 B 0.150/0.060
def _rgb_to_xyz(rx, ry, gx, gy, bx, by, wx, wy):
    p = np.array([[rx / ry, gx / gy, bx / by], [1.0, 1.0, 1.0],
                  [(1 - rx - ry) / ry, (1 - gx - gy) / gy, (1 - bx - by) / by]])
    w = np.array([wx / wy, 1.0, (1 - wx - wy) / wy])
    s = np.linalg.inv(p) @ w
    return p * s[None, :]


_SRGB = _rgb_to_xyz(0.64, 0.33, 0.30, 0.60, 0.15, 0.06, 0.3127, 0.3290)
_P3 = _rgb_to_xyz(0.680, 0.320, 0.265, 0.690, 0.150, 0.060, 0.3127, 0.3290)
SRGB_TO_P3 = np.linalg.inv(_P3) @ _SRGB
P3_TO_SRGB = np.linalg.inv(_SRGB) @ _P3


def _decode(e):
    """IEC 61966-2-1's piecewise curve, encoded -> linear."""
    return np.where(e <= 0.04045, e / 12.92, ((e + 0.055) / 1.055) ** 2.4)


_DECODE = _decode(np.arange(256) / 255.0)
_LEVELS = _decode((np.arange(255) + 0.5) / 255.0)   # byte k | k+1 boundaries, linear


def _transform(arr, m):
    a = np.asarray(arr)
    assert a.dtype == np.uint8 and a.ndim == 3 and a.shape[2] == 3, 'uint8 H x W x 3'
    lin = _DECODE[a.astype(int)] @ m.T
    return np.searchsorted(_LEVELS, lin, side='right').astype(np.uint8)   # == upper_bound


def srgb_to_p3(arr):
    """sRGB bytes -> the Display-P3 bytes that present the same color (every
    sRGB color lies inside P3, so nothing clips)."""
    return _transform(arr, SRGB_TO_P3)


def p3_to_srgb(arr):
    """srgb_to_p3's inverse (clips outside the sRGB gamut)."""
    return _transform(arr, P3_TO_SRGB)


# ---- files
def load(path):
    im = Image.open(path)
    return np.asarray(im.convert('RGB')), im.info.get('icc_profile')


def save(path, arr, tagged):
    im = Image.fromarray(np.ascontiguousarray(arr), 'RGB')
    if tagged:
        im.save(path, icc_profile=TAG)
    else:
        im.save(path)


def kind(icc):
    return 'tagged (Display-P3 bytes)' if icc else 'untagged (sRGB bytes)'


def _bytes_are_p3(icc, override):
    if override is None:
        return bool(icc)
    assert override in ('srgb', 'p3'), '--bytes srgb|p3'
    return override == 'p3'


def to_srgb_file(src, dst, override=None):
    a, icc = load(src)
    p3 = _bytes_are_p3(icc, override)
    save(dst, p3_to_srgb(a) if p3 else a, tagged=False)
    print('%s: %s bytes -> %s untagged (sRGB)' % (src, 'P3' if p3 else 'sRGB', dst))


def to_p3_file(src, dst, override=None):
    a, icc = load(src)
    p3 = _bytes_are_p3(icc, override)
    save(dst, a if p3 else srgb_to_p3(a), tagged=True)
    print('%s: %s bytes -> %s tagged (P3)' % (src, 'P3' if p3 else 'sRGB', dst))


def check(paths):
    for p in paths:
        a, icc = load(p)
        h, w = a.shape[:2]
        rows = [(int(h * f), int(w * g)) for f, g in ((0.1, 0.5), (0.5, 0.5), (0.95, 0.15))]
        means = ' '.join('%02X%02X%02X' % tuple(a[y:y + 8, x:x + 8].reshape(-1, 3).mean(0).round().astype(int))
                         for y, x in rows)
        print('%-40s %dx%d %-28s samples %s' % (os.path.basename(p), w, h, kind(icc), means))


# ---- the tablet
def adb(device, *args, binary=False):
    r = subprocess.run(['adb', '-s', device, *args], capture_output=True, check=True)
    return r.stdout if binary else r.stdout.decode(errors='replace')


def capture(name, device):
    raw = adb(device, 'exec-out', 'screencap', '-p', binary=True)
    # THE FILE IS KEPT AS THE DEVICE WROTE IT (measured 2026-11-29; the docstring's
    # rule): the compositor's Display-P3 output under the device's true tag, written
    # byte for byte, never re-encoded; the line says which profile came.
    local = name + '.png'
    with open(local, 'wb') as f:
        f.write(raw)
    _, icc = load(local)
    found = 'the device profile' if icc == TAG else ('another profile' if icc else 'no profile')
    remote = '%s/%s.png' % (DOWNLOAD, name)
    adb(device, 'push', local, remote)
    adb(device, 'shell', 'touch', remote)
    adb(device, 'shell', 'am', 'broadcast', '-a', 'android.intent.action.MEDIA_SCANNER_SCAN_FILE',
        '-d', 'file://' + remote)
    print('%s: screencap with %s, %s, kept as written -> %s and %s' % (name, found, kind(icc), local, remote))


def main(argv):
    if len(argv) >= 2 and argv[0] == 'capture':
        device = DEVICE_DEFAULT
        if '--device' in argv:
            device = argv[argv.index('--device') + 1]
        capture(argv[1], device)
    elif len(argv) in (3, 5) and argv[0] in ('srgb', 'p3'):
        override = argv[4] if len(argv) == 5 and argv[3] == '--bytes' else None
        if len(argv) == 5 and override is None:
            sys.exit(__doc__)
        (to_srgb_file if argv[0] == 'srgb' else to_p3_file)(argv[1], argv[2], override)
    elif len(argv) >= 2 and argv[0] == 'check':
        check(argv[1:])
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main(sys.argv[1:])
