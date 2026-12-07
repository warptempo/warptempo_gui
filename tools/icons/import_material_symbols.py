#!/usr/bin/env python3
"""THE MATERIAL SYMBOLS IMPORTER (architect 2026-11-29: "we use material
icons for everything. Absolutely everything, and including the launcher and
logo").

A standalone tool, stdlib only, with no link path from any product target.
Its ONE LIST is material_symbols.txt beside it (its head states the
grammar): each glyph the chrome wears and the faces its wearers take, and
the one glyph the launcher icon wears. For every key glyph of the list, in
the list's order of first appearance, it fetches Material Symbols' own
Android vector drawables from github.com/google/material-design-icons AT
THE PINNED COMMIT (COMMIT below; THE SET'S STYLE IS ROUNDED, its folder
STYLE below (architect 2026-12-06: "most everything else uses rounded
style. Certainly, like the radio buttons, for example, the ruler the flags,
everything's rounded."), its file names' unnamed axes the defaults, weight
400 and grade 0, and `_24px` the optical size 24, the library's default
face), and writes each face any of the glyph's lines takes, AT BOTH GRADES
(GRADES below):

  - GRADE 0 into apk/res/drawable/, the light UI's face, the file names'
    unnamed grade;
  - GRADE -25 into apk/res/drawable-night/, the dark UI's face, UNDER THE
    SAME FILE NAME, each from the same folder's file whose name carries
    `gradN25` among its axes (the tree's own spelling: <glyph>_gradN25_24px,
    <glyph>_gradN25fill1_24px, <glyph>_wght600gradN25_24px).

THE GRADE FOLLOWS THE UI'S MODE (architect 2026-12-07: "agree both, ok to
redraw ours in -25"), Material 3's Icons page, Applying icons, Grade: "To
match the apparent icon size, the default grade for a dark icon on a light
background is 0, and -25 for a light icon on a dark background.", its
figure's captions "Icon button featuring a 0 default grade symbol in light
UI" and "Icon button featuring a negative grade symbol in dark UI": the
mode decides, for every icon in it, whatever container a state puts under
the glyph (a selected tonal pair member's dark glyph on its light container
wears -25 in the dark UI too). The platform's resource resolution picks the
face by the night qualifier, so no reader names a grade. The faces, each
written to both folders:

  - ic_<glyph>.xml, the outlined face (FILL 0), for an `outlined` or `lit`
    line, symbols/android/<glyph>/materialsymbolsrounded/<glyph>_24px.xml;
  - ic_<glyph>_filled.xml, the filled face (FILL 1, the same weight, grade
    and optical size), for a `filled` line, and for a `lit` line whose glyph
    has a filled face of its own, the same folder's <glyph>_fill1_24px.xml
    (the tree's own name for it);
  - ic_<glyph>_semibold.xml, the semibold face (weight 600, FILL 0, the same
    grade and optical size), for a `lit` line whose glyph HAS NO FILLED FACE
    OF ITS OWN, the same folder's <glyph>_wght600_24px.xml (the tree's own
    name; its FILL 1 twin, <glyph>_wght600fill1_24px.xml, holds the same
    drawing for such a glyph);
  - ic_<glyph>_toggle.xml, for a `lit` line, the selector a lit key wears,
    INTO apk/res/drawable/ ALONE: it names drawables, not a grade, and each
    name it names resolves to the mode's face by itself: the outlined face
    at rest and, while the view is checked, the filled face, or the
    semibold one where the glyph has no filled face (Material 3's Icon
    buttons guidelines: "The icon should become filled to represent
    selection. If a filled version of the icon doesn't exist, use semibold
    weight instead."; architect 2026-12-02: "just follow the spec"); the
    container and the glyph's color are the button's style's.

A GLYPH HAS NO FILLED FACE OF ITS OWN where its fetched FILL 1 drawing draws
what its outlined one draws: the android:pathData of every <path> element,
in order, the same (no_filled_face below). The run decides it from the
drawings alone, on the grade-0 pair, and the decision holds at both grades
(a glyph's lit face is the same face in both modes); the list names nothing.

For the list's one `launcher` line it writes apk/res/drawable/
ic_launcher_foreground.xml, THE LAUNCHER ICON'S FOREGROUND AND MONOCHROME
LAYER (apk/res/mipmap-anydpi-v26/ic_launcher.xml's head holds the adaptive
icon's rules and its two colors), from the glyph's outlined source drawing:
the source's <path> elements, their path data unchanged, in a 108 x 108 dp
vector whose viewport gives the ink LOGO_DP on its longer side and centers
it (launcher_layer below; the written file's head states the glyph's own
numbers), filled a color resource of the app (LAUNCHER_INK), never the
source's tint attribute: a launcher draws the icon outside the app's theme.
The layer is no icon of the chrome: one file, grade 0, no night twin.

A WRITTEN KEY DRAWING IS THE SOURCE FILE UNCHANGED under an XML declaration
and one head comment naming its source (HEAD below): the path data, the 960 box,
the tint attribute and any autoMirrored flag are the set's. A fetched file
that is not one <vector> element fails the run, naming it; so does a glyph
or a face the pinned tree does not hold (the fetch's 404), a semibold face
included, and so does a grade -25 face the tree does not hold.

IT WRITES ONLY THE LIST'S FILES and removes nothing: the folders' other
drawables are never opened, and a glyph or a face dropped from the list (a
lit glyph's filled face where its semibold one stands among them) leaves
its files behind, to be deleted by hand with their readers. Among the
folders' other drawables stand THE APP'S OWN DRAWINGS, ic_own_*.xml,
hand-kept beside the list's files, each at both grades (its grade-0 drawing
in apk/res/drawable/, its grade -25 twin under the same name in
apk/res/drawable-night/, its selector in apk/res/drawable/ alone), and named
in the list by its `#own` comment lines (the list's head says how), which
this run never reads or writes. A rerun against the same list reproduces
every file byte for byte, both folders.

    python3 -I tools/icons/import_material_symbols.py
"""

import math
import os
import re
import sys
import urllib.error
import urllib.request

COMMIT = '10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7'
RAW = 'https://raw.githubusercontent.com/google/material-design-icons/'
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
LIST = os.path.join(HERE, 'material_symbols.txt')
RES = os.path.join(REPO, 'apk', 'res')
FACES = ('outlined', 'filled', 'lit', 'launcher')
# THE SET'S STYLE, the tree's folder name for it under each glyph.
STYLE = 'materialsymbolsrounded'
# THE TWO GRADES, the module's head says why: each as (the tree's token for
# it among a file name's axes, the folder its faces are written to, the
# words a written file's head adds for it).
GRADES = (
    ('', 'drawable', ''),
    ('gradN25', 'drawable-night', ', grade -25'),
)

XML_DECL = '<?xml version="1.0" encoding="utf-8"?>\n'

# THE HEAD COMMENT of a written drawing: its source, its licence, its writer,
# and how it is tinted (the file's own android:tint, colorControlNormal,
# stands unless its view sets a tint; a MaterialButton's iconTint does).
HEAD = """<!-- Material Symbols, Rounded{kind}: {glyph}, copied unchanged from
     github.com/google/material-design-icons at commit
     {commit},
     {source} (Apache License 2.0).
     Written by tools/icons/import_material_symbols.py from its list,
     material_symbols.txt beside it, which names what the glyph serves; its
     tint is its view's where the view sets one (a button's iconTint), which
     replaces the file's own colorControlNormal. -->
"""

TOGGLE = """<?xml version="1.0" encoding="utf-8"?>
<!-- A lit key's drawing: the outlined {glyph} at rest and the FILLED one
     while the key is checked, the key lit, as Material 3 marks a selected
     toggle icon button (its container and the glyph's color are the
     button's style's). Both drawings are Material Symbols' own,
     ic_{glyph}.xml and ic_{glyph}_filled.xml beside this file; written by
     tools/icons/import_material_symbols.py. -->
<selector xmlns:android="http://schemas.android.com/apk/res/android">
    <item android:state_checked="true" android:drawable="@drawable/ic_{glyph}_filled" />
    <item android:drawable="@drawable/ic_{glyph}" />
</selector>
"""

# A lit key's drawing where the glyph has no filled face of its own (its
# FILL 1 drawing the outlined one's): the semibold face marks it lit.
TOGGLE_SEMIBOLD = """<?xml version="1.0" encoding="utf-8"?>
<!-- A lit key's drawing: the outlined {glyph} at rest and the SEMIBOLD one
     (weight 600) while the key is checked, the key lit. The glyph has no
     filled face of its own (its FILL 1 drawing is its outlined one), so it
     follows Material 3's Icon buttons guidelines: "If a filled version of the
     icon doesn't exist, use semibold weight instead." (architect 2026-12-02:
     "just follow the spec"). Both drawings are Material Symbols' own,
     ic_{glyph}.xml and ic_{glyph}_semibold.xml beside this file; written by
     tools/icons/import_material_symbols.py. -->
<selector xmlns:android="http://schemas.android.com/apk/res/android">
    <item android:state_checked="true" android:drawable="@drawable/ic_{glyph}_semibold" />
    <item android:drawable="@drawable/ic_{glyph}" />
</selector>
"""


def read_list(path):
    """The list's key glyphs in order of first appearance, each with the set
    of faces its lines ask ('outlined', 'filled', 'toggle': a `lit` line asks
    the outlined face and the toggle, whose checked face the drawings decide,
    main), and the glyph of its one `launcher` line."""
    takes = {'outlined': {'outlined'}, 'filled': {'filled'},
             'lit': {'outlined', 'toggle'}}
    glyphs = {}
    launcher = None
    with open(path, encoding='utf-8') as f:
        for number, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            fields = line.split(None, 2)
            if len(fields) < 3 or fields[1] not in FACES:
                sys.exit(f'{path}:{number}: want <glyph> outlined|filled|lit|launcher <serves>')
            glyph, faces = fields[0], fields[1]
            if not all(c.islower() or c.isdigit() or c == '_' for c in glyph):
                sys.exit(f'{path}:{number}: not a glyph name: {glyph}')
            if faces == 'launcher':
                if launcher is not None:
                    sys.exit(f'{path}:{number}: a second launcher line')
                launcher = glyph
                continue
            glyphs.setdefault(glyph, set()).update(takes[faces])
    if launcher is None:
        sys.exit(f'{path}: no launcher line')
    return glyphs, launcher


FETCHED = {}


def fetch(source):
    if source in FETCHED:
        return FETCHED[source]
    url = RAW + COMMIT + '/' + source
    try:
        with urllib.request.urlopen(url, timeout=30) as response:
            body = response.read().decode('utf-8')
    except urllib.error.HTTPError as error:
        sys.exit(f'{source}: {error.code} at the pinned commit')
    if not (body.startswith('<vector ') and body.endswith('</vector>\n')):
        sys.exit(f'{source}: not one <vector> element')
    FETCHED[source] = body
    return body

# THE LAUNCHER LAYER'S GEOMETRY, Android's "Adaptive icons" page
# (developer.android.com, develop/ui/views/launch/icon_design_adaptive): every
# layer 108 x 108 dp, its outer 18 dp a side reserved for the mask and the
# launcher's motion, so the inner 66 x 66 dp is the part no mask clips; a
# logo "at least 48x48 dp" that "must not exceed 66x66 dp". THE LOGO IS THE
# DOCUMENTATION'S MINIMUM, 48 dp on the ink's longer side (the port takes
# Android's own numbers, architect 2026-11-29: "let's take the default for
# all"; the page gives a range and no default, and its floor is the value
# inside it nearest the size he set for the note, about 40 dp of ink,
# architect 2026-11-22: "take the launcher's icon size down a little"), THE
# INK CENTERED on the canvas; the run fails where the ink's box would reach
# past the 66 dp circle.
LAYER_DP = 108
LOGO_DP = 48
SAFE_DP = 66
SOURCE_BOX = 960
# THE NOTE'S INK, a color resource of the app by name (ic_launcher.xml's head
# says what it resolves to and why).
LAUNCHER_INK = '@color/launcher_note'
SOURCE_FILL = 'android:fillColor="@android:color/white"'

LAUNCHER_HEAD = """<!-- THE LAUNCHER ICON'S FOREGROUND AND MONOCHROME LAYER
     (../mipmap-anydpi-v26/ic_launcher.xml's head holds the adaptive icon's
     rules and its colors): Material Symbols, Rounded: {glyph}, its path data
     copied unchanged from github.com/google/material-design-icons at commit
     {commit},
     {source} (Apache License 2.0),
     its fill the color resource {ink} in place of the
     source's white and the source's tint attribute left out (a launcher
     draws the icon outside the app's theme).
     THE GEOMETRY: the glyph's ink spans x {x0} .. {x1}, y {y0} .. {y1} of the
     source's {box} box ({w} x {h} units, its curves' extremes included);
     its longer side {longer} units is the logo's {logo} dp, so {k} units a dp:
     the {layer} dp layer is a {view} x {view} viewport, and the ink's center
     ({cx}, {cy}) is moved to the viewport's ({half}, {half}) by the group's
     translation ({tx}, {ty}). The ink is {wdp} x {hdp} dp; its box's
     farthest corner lies {far} dp from the center, inside the {safe} dp safe zone's
     {rsafe} dp radius by {spare} dp.
     Written by tools/icons/import_material_symbols.py from its list's
     launcher line (material_symbols.txt beside it). -->
"""


def num(value):
    """A number as the written file spells it: whole where it is whole,
    else three decimals at most."""
    rounded = round(value, 3)
    if rounded == int(rounded):
        return str(int(rounded))
    return f'{rounded:.3f}'.rstrip('0')


def quadratic_extremes(p0, p1, p2):
    """The coordinates a quadratic segment reaches between its ends."""
    denominator = p0 - 2 * p1 + p2
    if denominator == 0:
        return []
    t = (p0 - p1) / denominator
    if not 0 < t < 1:
        return []
    return [(1 - t) ** 2 * p0 + 2 * (1 - t) * t * p1 + t ** 2 * p2]


def ink_box(path_data, source):
    """The box of the ink a path's data draws: absolute M, L, H, V, Q and Z,
    the set's commands; any other fails the run."""
    tokens = re.findall(r'[A-Za-z]|-?(?:\d+\.?\d*|\.\d+)', path_data)
    xs, ys = [], []
    x = y = 0.0
    command = None
    i = 0
    while i < len(tokens):
        if tokens[i].isalpha():
            command = tokens[i]
            i += 1
            if command == 'Z':
                continue
        arity = {'M': 2, 'L': 2, 'H': 1, 'V': 1, 'Q': 4}.get(command)
        if arity is None:
            sys.exit(f'{source}: path command {command} is not one of M L H V Q Z')
        values = [float(v) for v in tokens[i:i + arity]]
        i += arity
        if command in 'ML':
            x, y = values
        elif command == 'H':
            x = values[0]
        elif command == 'V':
            y = values[0]
        else:
            xs.extend(quadratic_extremes(x, values[0], values[2]))
            ys.extend(quadratic_extremes(y, values[1], values[3]))
            x, y = values[2], values[3]
        xs.append(x)
        ys.append(y)
    return min(xs), min(ys), max(xs), max(ys)


def launcher_layer(glyph, source, body):
    """ic_launcher_foreground.xml's text from the fetched drawing."""
    if (f'android:viewportWidth="{SOURCE_BOX}"' not in body
            or f'android:viewportHeight="{SOURCE_BOX}"' not in body):
        sys.exit(f'{source}: not a {SOURCE_BOX} box')
    paths = re.findall(r'<path\b.*?/>', body, re.DOTALL)
    rest = re.sub(r'<path\b.*?/>', '', body, flags=re.DOTALL)
    rest = re.sub(r'^<vector\b[^>]*>', '', rest).replace('</vector>', '')
    if not paths or rest.strip():
        sys.exit(f'{source}: not <path> elements alone')
    boxes = []
    for path in paths:
        if path.count(SOURCE_FILL) != 1:
            sys.exit(f'{source}: a path not filled {SOURCE_FILL}')
        boxes.append(ink_box(re.search(r'android:pathData="([^"]*)"', path).group(1), source))
    x0 = min(b[0] for b in boxes)
    y0 = min(b[1] for b in boxes)
    x1 = max(b[2] for b in boxes)
    y1 = max(b[3] for b in boxes)
    longer = max(x1 - x0, y1 - y0)
    k = longer / LOGO_DP
    view = LAYER_DP * k
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    tx, ty = view / 2 - cx, view / 2 - cy
    far = math.hypot(x1 - x0, y1 - y0) / 2 / k
    if far > SAFE_DP / 2:
        sys.exit(f'{source}: the ink reaches {far:.2f} dp from the center, past the safe zone')
    head = LAUNCHER_HEAD.format(
        glyph=glyph, commit=COMMIT, source=source, ink=LAUNCHER_INK,
        x0=num(x0), x1=num(x1), y0=num(y0), y1=num(y1), box=SOURCE_BOX,
        w=num(x1 - x0), h=num(y1 - y0), longer=num(longer), logo=LOGO_DP,
        k=num(k), layer=LAYER_DP, view=num(view), cx=num(cx), cy=num(cy),
        half=num(view / 2), tx=num(tx), ty=num(ty),
        wdp=num((x1 - x0) / k), hdp=num((y1 - y0) / k), far=num(far),
        safe=SAFE_DP, rsafe=num(SAFE_DP / 2), spare=num(SAFE_DP / 2 - far))
    lines = [
        '<vector xmlns:android="http://schemas.android.com/apk/res/android"',
        f'    android:width="{LAYER_DP}dp"',
        f'    android:height="{LAYER_DP}dp"',
        f'    android:viewportWidth="{num(view)}"',
        f'    android:viewportHeight="{num(view)}">',
        '  <group',
        f'      android:translateX="{num(tx)}"',
        f'      android:translateY="{num(ty)}">',
    ]
    for path in paths:
        path = path.replace(SOURCE_FILL, f'android:fillColor="{LAUNCHER_INK}"')
        first, *rest = path.split('\n')
        lines.append('    ' + first)
        lines.extend('  ' + line for line in rest)
    lines.extend(['  </group>', '</vector>'])
    return XML_DECL + head + '\n'.join(lines) + '\n'


def path_data(body):
    """The android:pathData of a drawing's <path> elements, in order."""
    return [re.search(r'android:pathData="([^"]*)"', path).group(1)
            for path in re.findall(r'<path\b.*?/>', body, re.DOTALL)]


def no_filled_face(outlined, filled):
    """True where the FILL 1 drawing draws what the outlined one draws: the
    glyph is a line drawing with no filled face of its own."""
    return path_data(outlined) == path_data(filled)


def source_file(glyph, weight='', grade='', fill=''):
    """The tree's file of one face: its axes named in the tree's order,
    weight, grade, fill, an axis at its default unnamed."""
    axes = weight + grade + fill
    return (f'symbols/android/{glyph}/{STYLE}/'
            f'{glyph}{"_" + axes if axes else ""}_24px.xml')


def write(name, text, folder='drawable'):
    out = os.path.join(RES, folder)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, name), 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


def main():
    if len(sys.argv) != 1:
        sys.exit(__doc__)
    glyphs, launcher = read_list(LIST)
    semibold_glyphs = []
    counts = {folder: 0 for _, folder, _ in GRADES}
    for glyph, asked in glyphs.items():
        semibold = ('toggle' in asked
                    and no_filled_face(fetch(source_file(glyph)),
                                       fetch(source_file(glyph, fill='fill1'))))
        # Each face: its file name's suffix, its head's words, its axes.
        faces = []
        if 'outlined' in asked:
            faces.append(('', '', {}))
        if 'filled' in asked or ('toggle' in asked and not semibold):
            faces.append(('_filled', ', filled (FILL 1)', {'fill': 'fill1'}))
        if semibold:
            faces.append(('_semibold', ', semibold (weight 600)',
                          {'weight': 'wght600'}))
            semibold_glyphs.append(glyph)
        for grade, folder, grade_kind in GRADES:
            for suffix, kind, axes in faces:
                source = source_file(glyph, grade=grade, **axes)
                head = HEAD.format(kind=kind + grade_kind, glyph=glyph,
                                   commit=COMMIT, source=source)
                write(f'ic_{glyph}{suffix}.xml', XML_DECL + head + fetch(source),
                      folder)
                counts[folder] += 1
        written = [suffix[1:] or 'outlined' for suffix, _, _ in faces]
        if 'toggle' in asked:
            toggle = TOGGLE_SEMIBOLD if semibold else TOGGLE
            write(f'ic_{glyph}_toggle.xml', toggle.format(glyph=glyph))
            counts['drawable'] += 1
            written.append('toggle')
        print(f'{glyph:28} {" ".join(written)}')
    source = source_file(launcher)
    write('ic_launcher_foreground.xml', launcher_layer(launcher, source, fetch(source)))
    counts['drawable'] += 1
    print(f'{launcher:28} launcher')
    lit = sum('toggle' in asked for asked in glyphs.values())
    print(f'{len(glyphs)} glyphs, {lit} lit, the launcher {launcher}')
    print(f'{len(semibold_glyphs)} lit with no filled face, semibold: '
          f'{" ".join(semibold_glyphs)}')
    print(', '.join(f'{count} files to apk/res/{folder}/'
                    for folder, count in counts.items()))


if __name__ == '__main__':
    main()
