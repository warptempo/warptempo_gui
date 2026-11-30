#!/usr/bin/env python3
"""THE MATERIAL SYMBOLS IMPORTER (architect 2026-11-29: "we use material
icons for everything. Absolutely everything, and including the launcher and
logo").

A standalone tool, stdlib only, with no link path from any product target.
Its ONE LIST is material_symbols.txt beside it (its head states the
grammar): each glyph the chrome wears and whether it wants the faces of a
key that can stand lit. For every glyph of the list, in the list's order of
first appearance, it fetches Material Symbols' own Android vector drawable
from github.com/google/material-design-icons AT THE PINNED COMMIT (COMMIT
below; the set's style is Outlined at weight 400, optical size 24, the
library's default face), and writes into apk/res/drawable/:

  - ic_<glyph>.xml, the outlined face,
    symbols/android/<glyph>/materialsymbolsoutlined/<glyph>_24px.xml;
  - for a `lit` glyph, also ic_<glyph>_filled.xml, the filled face (FILL 1),
    the same folder's <glyph>_fill1_24px.xml (the tree's own name for it),
    and ic_<glyph>_toggle.xml, the selector a lit key wears: the filled face
    while the view is checked, the outlined one otherwise (architect
    2026-11-29: a lit key is "the filled glyph in the accent, no
    container"; Material 3's rule for a selected toggle icon button).

A WRITTEN DRAWING IS THE SOURCE FILE UNCHANGED under an XML declaration and
one head comment naming its source (HEAD below): the path data, the 960 box,
the tint attribute and any autoMirrored flag are the set's. A fetched file
that is not one <vector> element fails the run, naming it; so does a glyph
the pinned tree does not hold (the fetch's 404).

IT WRITES ONLY THE LIST'S FILES and removes nothing: the folder's other
drawables are never opened, and a glyph dropped from the list leaves its
files behind, to be deleted by hand with their readers. A rerun against the
same list reproduces every file byte for byte.

    python3 -I tools/icons/import_material_symbols.py
"""

import os
import sys
import urllib.error
import urllib.request

COMMIT = '10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7'
RAW = 'https://raw.githubusercontent.com/google/material-design-icons/'
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
LIST = os.path.join(HERE, 'material_symbols.txt')
OUT = os.path.join(REPO, 'apk', 'res', 'drawable')
FACES = ('outlined', 'lit')

XML_DECL = '<?xml version="1.0" encoding="utf-8"?>\n'

# THE HEAD COMMENT of a written drawing: its source, its licence, its writer,
# and how it is tinted (the file's own android:tint, colorControlNormal,
# stands unless its view sets a tint; a MaterialButton's iconTint does).
HEAD = """<!-- Material Symbols, Outlined{kind}: {glyph}, copied unchanged from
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
     toggle icon button (architect 2026-11-29: a lit key is "the filled glyph
     in the accent, no container"). Both drawings are Material Symbols' own,
     ic_{glyph}.xml and ic_{glyph}_filled.xml beside this file; written by
     tools/icons/import_material_symbols.py. -->
<selector xmlns:android="http://schemas.android.com/apk/res/android">
    <item android:state_checked="true" android:drawable="@drawable/ic_{glyph}_filled" />
    <item android:drawable="@drawable/ic_{glyph}" />
</selector>
"""


def read_list(path):
    """The list's glyphs in order of first appearance, each with True where
    any of its lines says `lit`."""
    glyphs = {}
    with open(path, encoding='utf-8') as f:
        for number, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            fields = line.split(None, 2)
            if len(fields) < 3 or fields[1] not in FACES:
                sys.exit(f'{path}:{number}: want <glyph> outlined|lit <serves>')
            glyph, faces = fields[0], fields[1]
            if not all(c.islower() or c.isdigit() or c == '_' for c in glyph):
                sys.exit(f'{path}:{number}: not a glyph name: {glyph}')
            glyphs[glyph] = glyphs.get(glyph, False) or faces == 'lit'
    return glyphs


def fetch(source):
    url = RAW + COMMIT + '/' + source
    try:
        with urllib.request.urlopen(url, timeout=30) as response:
            body = response.read().decode('utf-8')
    except urllib.error.HTTPError as error:
        sys.exit(f'{source}: {error.code} at the pinned commit')
    if not (body.startswith('<vector ') and body.endswith('</vector>\n')):
        sys.exit(f'{source}: not one <vector> element')
    return body


def write(name, text):
    with open(os.path.join(OUT, name), 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


def main():
    if len(sys.argv) != 1:
        sys.exit(__doc__)
    glyphs = read_list(LIST)
    for glyph, lit in glyphs.items():
        folder = f'symbols/android/{glyph}/materialsymbolsoutlined/'
        faces = [('', '', f'{glyph}_24px.xml')]
        if lit:
            faces.append(('_filled', ', filled (FILL 1)', f'{glyph}_fill1_24px.xml'))
        for suffix, kind, file in faces:
            source = folder + file
            head = HEAD.format(kind=kind, glyph=glyph, commit=COMMIT, source=source)
            write(f'ic_{glyph}{suffix}.xml', XML_DECL + head + fetch(source))
        if lit:
            write(f'ic_{glyph}_toggle.xml', TOGGLE.format(glyph=glyph))
        print(f'{glyph:28} {"lit" if lit else "outlined"}')
    print(f'{len(glyphs)} glyphs, {sum(glyphs.values())} lit')


if __name__ == '__main__':
    main()
