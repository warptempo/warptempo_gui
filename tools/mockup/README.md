# tools/mockup — sheets onto the tablet's Gallery, and THE COLOR ROAD

THE COLOR ROAD (measured on the architect's glass 2026-10-22, after four sessions of flipping between roads on
screenshots; his word that day: "this problem was already solved. We're reinventing the wheel"): THE iCCP TAG SAYS
WHAT THE BYTES ARE. The judging viewer is SAMSUNG GALLERY (com.sec.android.gallery3d), fullscreen: byte-exact against
the file and matching the app of that day, its window a Display-P3 layer, on his glass (adb-proven 2026-10-30). FOSSIFY
GALLERY IS RETIRED FOR JUDGING (2026-10-30): it renders through a chroma-subsampled path, every pixel a little off and a
grey one-px line bleeding into its neighbor row (the "ghost line"). Both viewers honor a PNG's Display-P3 tag, so the
rule stands: a TAGGED file's bytes are shown as Display-P3 coordinates, an UNTAGGED file's as sRGB.

THE APP'S WINDOW IS AN ORDINARY sRGB LAYER (architect 2026-11-29; `src/gui/platform_android.cpp`'s head,
`src/gui/render.h`'s palette block), and A TABLET SCREENCAP'S TAG IS TRUE (measured by the planner on the tablet
2026-11-29, after send FFF's install): the compositor converts the app's sRGB layer into the panel's Display-P3 output,
and the screencap holds THAT output under the device's 520-byte Display-P3 tag. On a raw `adb exec-out screencap -p` of
that day's main page the title bar's ground reads 30343E (authored 2F343F), the body 393C49 (authored 383C4A), the accent
6292DC (authored 5294E2) on 17,841 pixels and 5294E2 on none — each exactly `road.py`'s `srgb_to_p3` of the authored
word; `road.py srgb` of that file (the tag believed) gives back the authored hex on every pixel of those tones counted
(2F343F 124,704 px, 383C4A 291,661 px, 5294E2 17,841 px). So:

- `road.py capture` KEEPS THE FILE AS THE DEVICE WROTE IT, the bytes and the tag untouched: P3 bytes, tagged, right as
  it is in the Gallery. Its printed line says which profile came (the device's, another, none).
- THE AUTHORED HEX IS ONE VERB AWAY: `road.py srgb <capture> <out>` (the tag believed) writes the untagged sRGB file,
  the hex a value read off it in GIMP or a browser round-trips to.
- A COLOR INSERTED INTO A MOCK follows the file's kind: into a tagged capture through `road.py`'s `srgb_to_p3` (the
  standard's math, cited there); into an untagged file (a fresh PIL canvas, or `road.py srgb`'s output) the plain sRGB
  byte. Never P3 bytes untagged — they read pale and desaturated (his word on the split sheet's right half) — or sRGB
  bytes tagged — they read oversaturated, redder (his "bright orange" of 2026-10-22 ~15:55, his "wrong in every
  region" of 2026-10-21).

SINCE ONE UI 9 (read 2026-12-11, Android 17) A TABLET SCREENCAP IS sRGB BYTES UNDER A PNG `sRGB` CHUNK, NO ICC PROFILE
(`road.py check` prints `untagged (sRGB bytes)`; the selected flag reads 94B8FF, the role's own word, on every pixel of
its fill). The rule stands (the tag says what the bytes are): `road.py capture` keeps the file as the device wrote it,
and `road.py srgb` is no longer needed for a 9.0 capture's authored hex. A capture kept from One UI 8.5 is still P3
bytes under its tag, and the measurements above are that case; a capture of 8.5 and one of 9 are not comparable byte for
byte even where the tones are equal.

MEASURED ON HIS GLASS 2026-11-29: the tagged capture (`fff_1_tagged.png`, the device's bytes and tag) and its
untagged sRGB conversion (`fff_2_srgb.png`, the authored hex) BOTH read in Samsung Gallery fullscreen as the live app
does (his word, asked whether both match the app: "yes"). So either kind of file is a faithful picture of the window
in the Gallery, as the compositor's conversion predicts. The measurement of 2026-10-02 (the panel treats a P3-tagged
layer and an sRGB one differently, in closed code, which a screencap cannot see) is why this needed his eye.

THE PROOF OF 2026-10-22, the record of the tag's rule: two split sheets of one screen, the left half the app's
authored sRGB bytes and the right half the same screen converted sRGB -> P3 by the app (its window then a Display-P3
layer that converted every color), one file tagged and one untagged, beside the live app. His verdict: untagged — the
left (sRGB) half matches the app, the right reads less red and desaturated; tagged — the right (P3) half matches.
Everything else measured that day agrees: `road.py`'s `srgb_to_p3` reproduces the app's converted capture from an
unconverted one on 3,302,322 of 3,317,760 pixels (the rest antialiased edges within one step); a screencap of the
Gallery itself equals the file's bytes for every kind, so A SCREENCAP CANNOT SEE how the panel treats a layer (the
closed question of 2026-10-02) — the glass alone decides. The "paler than the GUI" verdict of 2026-10-22 ~12:55 that
reversed the road was on mocks whose every pixel but a FLAT marker lane was the app's own tagged P3 bytes: the flat
lane against the grainy brass, a design remark, not color management. WHY THAT DAY'S TAG LIED (2026-10-21 / 22) AND
TODAY'S DOES NOT: the app's window was then a Display-P3 passthrough surface, and with its conversion off it held sRGB
bytes in a P3 layer that nothing converted, so the screencap copied those bytes under the P3 tag; that surface is gone
(send FFF 02, 2026-11-29).

```
tools/mockup/road.py capture <name> [--device D]   screencap into /sdcard/Download/<name>.png and ./<name>.png, kept
                                                   as the device wrote it (P3 bytes under the device's true tag)
tools/mockup/road.py srgb <in> <out> [--bytes srgb|p3]   an untagged sRGB file from any file (tagged input converted P3 -> sRGB)
tools/mockup/road.py p3 <in> <out> [--bytes srgb|p3]     a tagged P3 file from any file (untagged input converted sRGB -> P3)
                                                   `--bytes` names the input's bytes where its tag misstates them, a
                                                   general override with no known case today
tools/mockup/road.py check <png...>                each file's kind and sample means
tools/mockup/push.sh <png...>                      each file in name order: pushed, touched, announced to the media
                                                   scanner, two seconds apart, so Gallery lists them in their names' order
tools/mockup/push.sh --delete <name...>            the superseded sheets (base names) off the tablet, the scanner told
```

`display_p3.icc` is the 520-byte Skia Display-P3 profile the tablet's screencap writes, kept here so `road.py p3`
tags a file exactly as the device does. The planner runs these; the coder never does. The mock-up renderer that lived
here retired on 2026-10-07 with the palette mock tool (both stay in the git history); the sheets since are ad-hoc numpy
scripts kept in the planner's scratch folder, drawn over his tablet captures under the road above.
