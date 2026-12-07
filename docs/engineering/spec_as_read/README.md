# The spec as read: what Material's pages say, surface by surface

A REFERENCE, NOT A PLAN. These documents hold a reading of Material 3's written spec for every surface of the app's
chrome: each component the app uses, its sizes, shapes, colors, states and motion, each number with the page it was
read on. Beside the spec's number most tables carry the library's (Material Components for Android 1.14.0) and what
the port showed on the tablet, so a difference between the three can be seen in one row.

WHERE THEY COME FROM. They were written on 2026-12-01 as the specification of a custom-drawn rebuild of the chrome
(the look of Material 3 Expressive painted by the app itself, on the build from before the port). That rebuild was
tried for one round and left on 2026-12-02 (architect: "Keep the port, dump round 1, adopt the port"; "We're
committing to this to the port"; `../closed_questions.md`, The port adopted). Its plan, its list of what would
carry and its inventory of the old build are not kept. The reading is kept because it is the only place where the
spec's pages are set down per surface. THE PASS OF THE WHOLE CHROME AGAINST THE PAGES WAS MADE ON 2026-12-07
(session 226, read-only, three legs; `../ruled_not_built.md`, section 3): it started from these files, re-read
every value at the page, and is set down in `pass_2026_12_07/`, the three legs' findings whole and, in its README,
what became of each.

| Document | What it holds |
|---|---|
| `ledger/00_foundations.md` | The tables every component refers to: the color roles and the rule that makes them from a seed, the state layers, shape, elevation, motion, type, the system's numbers; its section 5 lists the spec pages that were not in hand when it was written (fetched since, barely read). |
| `ledger/01_main_page.md` | The main page: the key rows, the keys, the pairs, the families' menus, the dirty dots, the hover names. |
| `ledger/02_dialogs_notices_fields.md` | The dialogs, the notices, the text fields. |
| `ledger/03_pages_lists_scrubs.md` | The full-screen pages, the lists, the page feet, the scrubs. |
| `ledger/roles/` | The 49 color roles of the seed `6076AC` in dark (`roles_dark.txt`), each role's palette and tone (`roles_dark_tones.txt`), and the generator that wrote both from Material's own color utilities (`GenRoles.java`; its head holds the command). |
| `pass_2026_12_07/` | The spec pass over the chrome of 2026-12-07: the three legs' findings (the main page; the dialogs, notices and fields; the pages, lists, feet and scrubs), each property's spec beside the library's 1.14.0 default beside ours beside the glass, and its README, the classes, the counts and what became of each finding. |
| `resolutions.md` | The points the four sections left open, each closed in one line by the order of authority, and the architect's own rulings of 2026-12-01 on them. |

HOW TO READ THEM NOW.

- WHAT STANDS: every "Spec" table and its source, and every row that sets the spec's number beside the library's and
  the glass's. A line cites where its number was read: `spec:` a page of Material's written spec, `tokens:` a page's
  token table, `library:` / `lib:` Material Components for Android 1.14.0, `platform:` the Android Open Source
  Project at `android-15.0.0_r1`, `port:` the port's code at `ae03f145`, `glass:` a capture of the port on the
  tablet. READ and RECALLED are said beside each; a RECALLED number is not evidence.
- WHAT BINDS NOTHING: every sentence about what "the rebuild" draws, needs or takes; "Round" and its number;
  "frozen" (the freeze was the rebuild's rule: "we implement the spec now and we never change it"); the sections on
  the old build's own roads (the SVG icons at `f5481a41`, a keyboard under a custom chrome); the "Discrepancies ...
  which side the rebuild takes" columns, which are a custom painter's choices.
- WHAT THE PORT DOES WITH A DIFFERENCE (architect 2026-12-02; CLAUDE.md, Doctrine; `../ruled_not_built.md`, Let be): where the spec and the
  port differ, the port goes to the spec BY THE LIBRARY'S OWN MEANS OR OUR OWN LAYOUTS AND DRAWABLES (a style, an
  attribute, a component the library ships). NO CUSTOM COMPONENT IS BUILT TO REACH THE SPEC, the hover layer the one
  exception; where the spec could only be reached by working against the library, the library's stands and keeps
  its line in `../stock_deviations.md`. So a row of these files is a candidate, not an instruction: each is looked at
  for which side it falls on before anything is built.
- `resolutions.md`'s LAST SECTIONS ARE HIS RULINGS, made for the rebuild. They were built on the port on
  2026-12-02 (the filled faces, a timed notice's 4 s, every page foot 64 dp, the seed, the family keys, the two-action
  question, one dot on Save), the three the library cannot reach let be (the menus' look, the hover names' 12 sp, the
  slider's value label) and a dialog's width, checked in the pass of 2026-12-07 and no difference (470 and 532 dp
  on the glass, inside the spec's 280 to 560 dp); its "Open with the architect" item (the canvas's marks
  as dots) went with the rebuild.
- THE SEED. Section 1 of the foundations and `ledger/roles/` describe a palette computed from a seed color of the
  app's own. The port wears the tablet's own palette, whole, through the library's dynamic color by default (a
  seed's scheme stood on the glass for one evening of 2026-12-02 and left); the palette is one device setting of
  two (`palette`: `system`, the tablet's, the default, and `material`, the library's baseline; the tablet's as read
  once frozen into the APK left on 2026-12-05; `apk/res/values/themes.xml`'s head). No seed's scheme is in the theme:
  `tools/scheme/SchemeColors.java` is kept unrun for a later arbitrary seed, and `ledger/roles/` stays the dark
  reference its table was checked against, a reference for the seed's roles and no description of what the
  tablet wears (`docs/engineering/tablet_palette.md` is that).
- KNOWN WRONG OR STALE: a table that stands on the library's tokens where the page was not yet in hand (the
  foundations' section 5 names them) is to be re-read against the page first. The audit of 2026-12-01 took the list
  rows' 56 / 72 dp from Compose's tokens and was wrong against the page's own figure; read the figure of the variant
  in use.

PATHS UNDER `tmp/` IN THESE DOCUMENTS are the planning machine's working copies of the sources (the spec's pages,
the AOSP files, the captures, scratch evidence). `tmp/` is not tracked; the architect's host keeps the durable copy
of the spec's pages (62 fetched on 2026-12-01, 30 more the same day) and of the captures.
