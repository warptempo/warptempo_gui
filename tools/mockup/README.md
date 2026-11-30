# tools/mockup — sheets onto the tablet's Gallery, and THE COLOR ROAD

THE COLOR ROAD (measured on the architect's glass 2026-10-22, after four sessions of flipping between roads on
screenshots; his word that day: "this problem was already solved. We're reinventing the wheel"): THE iCCP TAG SAYS
WHAT THE BYTES ARE. The judging viewer is SAMSUNG GALLERY (com.sec.android.gallery3d), fullscreen: byte-exact against
the file and matching the app of that day, its window a Display-P3 layer, on his glass (adb-proven 2026-10-30). FOSSIFY
GALLERY IS RETIRED FOR JUDGING (2026-10-30): it renders through a chroma-subsampled path, every pixel a little off and a
grey one-px line bleeding into its neighbor row (the "ghost line"). Both viewers honor a PNG's Display-P3 tag, so the
rule stands: a TAGGED file's bytes are shown as Display-P3 coordinates, an UNTAGGED file's as sRGB.

THE APP'S WINDOW IS AN ORDINARY sRGB LAYER AND NOTHING CONVERTS (architect 2026-11-29; `src/gui/platform_android.cpp`'s
head, `src/gui/render.h`'s palette block): every color it paints is its authored sRGB byte, as every Android app hands
its colors, so a tablet screencap holds the authored sRGB bytes, the hex a value read off it in GIMP or a browser
round-trips to. The device's screencap has written the 520-byte Skia Display-P3 iCCP over sRGB bytes before (every
capture of the app with its conversion off did, 2026-10-21 / 22); where it still writes that tag, the tag misstates the
bytes. So:

- `road.py capture` STRIPS THE TAG ALWAYS: the file it keeps is untagged, its bytes the authored hex.
- A RAW SCREENCAP taken any other way is right only with its tag stripped (`road.py srgb <in> <out> --bytes srgb`).
  Tagged, the Gallery reads its sRGB bytes as P3: oversaturated, redder — his "bright orange" of 2026-10-22 ~15:55 and
  his "wrong in every region" of 2026-10-21.
- A COLOR INSERTED INTO A MOCK is the plain sRGB byte, in an untagged file. A tagged file is the file verbs' business
  alone: a color into it goes through `road.py`'s `srgb_to_p3` (the standard's math, cited there). A P3 byte in an
  untagged file reads pale and desaturated (his word on the split sheet's right half); an sRGB byte in a tagged file
  reads oversaturated.

NOT MEASURED: whether an untagged file in the Gallery reads on the glass exactly as the app's ordinary sRGB window
does. The measurement of 2026-10-02 was that the panel treats a P3-tagged layer and an sRGB one differently, in closed
code; the Gallery's own layer kind for an untagged file is not on record. The first glass comparison of a capture
beside the live app decides; until then a capture's BYTES are the truth (they are the authored hex) and its look in
the Gallery is unproven.

THE PROOF OF 2026-10-22, the record of the tag's rule: two split sheets of one screen, the left half the app's
authored sRGB bytes and the right half the same screen converted sRGB -> P3 by the app (its window then a Display-P3
layer that converted every color), one file tagged and one untagged, beside the live app. His verdict: untagged — the
left (sRGB) half matches the app, the right reads less red and desaturated; tagged — the right (P3) half matches.
Everything else measured that day agrees: `road.py`'s `srgb_to_p3` reproduces the app's converted capture from an
unconverted one on 3,302,322 of 3,317,760 pixels (the rest antialiased edges within one step); a screencap of the
Gallery itself equals the file's bytes for every kind, so A SCREENCAP CANNOT SEE how the panel treats a layer (the
closed question of 2026-10-02) — the glass alone decides. The "paler than the GUI" verdict of 2026-10-22 ~12:55 that
reversed the road was on mocks whose every pixel but a FLAT marker lane was the app's own tagged P3 bytes: the flat
lane against the grainy brass, a design remark, not color management.

```
tools/mockup/road.py capture <name> [--device D]   screencap into /sdcard/Download/<name>.png and ./<name>.png, its
                                                   tag stripped always (the authored sRGB bytes, untagged)
tools/mockup/road.py srgb <in> <out> [--bytes srgb|p3]   an untagged sRGB file from any file (tagged input converted P3 -> sRGB)
tools/mockup/road.py p3 <in> <out> [--bytes srgb|p3]     a tagged P3 file from any file (untagged input converted sRGB -> P3)
                                                   `--bytes` names the input's bytes where its tag lies — a RAW tablet
                                                   screencap, sRGB bytes under the device's tag, is the one such file (`--bytes srgb`)
tools/mockup/road.py check <png...>                each file's kind and sample means
tools/mockup/push.sh <png...>                      each file in name order: pushed, touched, announced to the media
                                                   scanner, two seconds apart, so Gallery lists them in their names' order
tools/mockup/push.sh --delete <name...>            the superseded sheets (base names) off the tablet, the scanner told
```

`display_p3.icc` is the 520-byte Skia Display-P3 profile the tablet's screencap has written, kept here so `road.py p3`
tags a file exactly as the device does. The planner runs these; the coder never does. The mock-up renderer that lived
here retired on 2026-10-07 with the palette mock tool (both stay in the git history); the sheets since are ad-hoc numpy
scripts kept in the planner's scratch folder, drawn over his tablet captures under the road above.
