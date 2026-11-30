#pragma once

// THE ONE FACE OWNER: every text surface names its face here and nowhere
// else, so the painters never name a font. THE PRODUCT'S FACE IS ITS OWN
// (architect 2026-10-02: "the app becomes its own thing; it has its own
// fonts"): LIBERATION SANS 2.1.5, Regular and Bold (fonts/README.md has the
// provenance and the licence), shipped as the APK's assets (the one carrier,
// architect 2026-10-30) and turned into faces by ONE implementation,
// gui_font_bundled.cpp, through FreeType. Nothing is asked for a face: the
// tablet has no fontconfig to consult. ONE FACE, HARD-CODED, no device key
// (architect 2026-10-12; no other family is proposed,
// docs/engineering/closed_questions.md).
//
// THE SIZES ARE ONE PIXEL TABLE: kGuiFaceSizes below, each use's EM IN U,
// SCALED WITH gui_scale AND NEVER ROUNDED (size_px = em_u · gui_scale /
// 100, exact: gui_font_em_px; one U = 2 device px on the tablet at its
// 200 %, render.h's scaled_px). A FACE'S EM IS ITS SOURCE'S EXACT NUMBER
// (architect 2026-11-26, the no-grid rule carried to the faces: "why are
// the fonts not following that rule of not snapping to integers"; GTK does
// not round an em): the whole-U rule is the AUTHORED LENGTHS' (render.h's
// scaled_px), and of the text's geometry only THE LINE'S BOX stays whole
// (THE LINE BOX below; GTK's line box is whole px). The table's sources
// happen to be whole U — 12 and 12 / 1.2 = 10 — so at the tablet's 200 %
// every em is a whole count of device px; at another scale an em may
// carry a fraction, and every reader takes it as a double (the scaled
// font's matrix, the per-em metrics; the one grid it still meets is
// FreeType's own 26.6 size, a 64th of a px, where cairo hands the em to
// FT_Set_Char_Size).
// THE USES — THE CANVAS COLUMN'S TWO TEXTS (the chrome's text is the
// Material chrome's own, in the system's face; architect 2026-11-29):
// LABEL 12 U, ARC'S 9 pt (architect 2026-11-18: "set it so that the font is
// actually at 9 point"; one Arc px laid as one U, Arc being drawn for 9 pt
// = 12 px; 24 device px on the tablet) — the cues' labels, the history
// lane's with them — in THE REGULAR (architect 2026-11-19: "yes, regular is
// good"); and SMALL 10 U (20 device px; Arc's `font-size: smaller`, 12 /
// 1.2: "the ruler, we should make the ruler font small still") — the
// ruler's digits — in THE BOLD, as GTK Arc sets a column header.
// Every length authored round the text follows these sizes (each length's
// own comment records its class).
//
// THE LINE BOX (architect 2026-11-19; GTK's seat; whole while the em is
// exact, 2026-11-26): what Pango lays a line in — the face's ascent and
// descent AT THE EM IN U, each rounded UP to a whole U, gui_font_line_box_u
// below. THE ROUNDING IS OUR RULE, GTK's line box being whole px: it holds
// for any em, a fractional one included (at a whole-px size it is what
// FreeType's size request does, the ascender ceiled and the descender
// floored). Liberation Sans Regular and
// Bold carry one hhea (ascender 1854, descender -434 of 2048 units): 10.86 +
// 2.54 at 12 U, so 11 + 3 = 14 U; 9.05 + 2.12 at 10 U, so 10 + 3 = 13 U.
// render.h's line_box_baseline seats a text by it in a box of whole U.
//
// THE VERTICAL METRICS ARE THE FACE'S OWN (architect 2026-10-23: the
// face's own box is the truthful one): the file's hhea ascender and
// descender, read once per file at the install, in em. Every text stands on
// the line-box rule's baseline (line_box_baseline).
// Horizontally the face keeps
// its own true advances, TRACKING 0 (the heights-only rule's "no manual
// kerning — let the spacing be set by the font", architect 2026-10-09), the
// one shaping chokepoint unchanged (text_shape.h) — the face's own kerning
// on every text but between two digits, which never kern (text_shape.h's
// THE DIGITS' RULE, architect 2026-11-27: every digit one slot of 0.556 em).
//
// EVERY FACE DRAWS ITS ANTIALIASED OUTLINE AT EVERY SIZE, NEVER AN EMBEDDED
// BITMAP STRIKE (architect 2026-10-06): the install hides any strike from
// FreeType, in every file, and every glyph load passes FT_LOAD_NO_BITMAP
// (gui_font_bundled.cpp's head). Every run is shaped by HarfBuzz and
// painted under SLIGHT hinting through the raster road, each glyph at its
// exact place (text_shape.h, text_raster.h). THE HINTING IS IN Y ONLY
// (FT_LOAD_NO_BITMAP | FT_LOAD_TARGET_LIGHT, text_raster.cpp's kLoadFlags:
// FreeType's light autohinter, the mechanism at gui_font_bundled.cpp's THE
// PRODUCT'S HINTER): the autohinter grid-fits the OUTLINE in y, the baseline,
// the cap height and the x-height a whole number of px apart in the
// outline's own frame, every x is the unhinted outline's and every advance
// unhinted; the hinted glyph is then placed at its exact baseline, which may
// be fractional (text_raster.cpp translates the outline by the y phase).
// SO AN EXACT EM COSTS NO SHARPNESS ACROSS (2026-11-26): no
// column was ever fitted for a whole em to keep, and the rows are fitted
// at whatever em the outline is scaled to.
//
// THE FOUR MATH SIGNS AND THE PIPE ARE LIFTED (gui_sign_axis below): the
// signs onto the hyphen's axis, downward (Arial's metrics draw them above
// it), the pipe onto the digits' band.


#include <cairo/cairo.h>

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>

// THE USES (the head's table): the ruler's digits (`Small`) and the cues'
// labels (`Label`).
enum class GuiFace {
    Small, Label
};
inline constexpr std::size_t kGuiFaceCount = 2;

// THE TWO FILES, THE INSTALL'S ONE ORDER (architect 2026-10-12, Liberation
// Sans alone): THIS LIST IS THE ONE PLACE THE NAMES ARE SPELLED - the APK's
// asset step (apk/build_apk.sh) reads the quoted names out of this
// initializer, so a file added here is packed with no second list; the
// backend hands the bytes in in this order, and a use names its file by its
// index here — the Regular read by the cues' labels, the Bold by the
// ruler's digits (the head). Both
// are TrueType
// (FT_New_Memory_Face).
inline constexpr std::size_t kGuiFontFileCount = 2;
inline constexpr const char* kGuiFontFiles[kGuiFontFileCount] = {
    "LiberationSans-Regular.ttf", // 0: the cues' labels
    "LiberationSans-Bold.ttf",    // 1: the ruler's digits
};

// THE PIXEL TABLE (the head): per use, in GuiFace's order, the file it is
// drawn from and its em in U, its source's exact number, never rounded
// (one U = one unscaled px: one px at gui_scale 100, 2 device px on the
// tablet at 200 %; gui_font_em_px; architect 2026-11-26).
struct GuiFaceSize {
    std::size_t file = 0;
    double      em_u = 0.0;
};
inline constexpr GuiFaceSize kGuiFaceSizes[kGuiFaceCount] = {
    {1, 10.0},   // Small: the ruler's digits
    {0, 12.0},   // Label: the cues' labels
};

// THE USE'S TABLE SIZE, its em in U — the one read of the table's sizes:
// every reader of a GuiFont's size takes it off the font's face here
// (gui_font_em_px, gui_font_line_box_u), the size riding in no value.
inline constexpr double gui_font_table_px(GuiFace face) {
    return kGuiFaceSizes[static_cast<std::size_t>(face)].em_u;
}

struct GuiFontBytes {
    const uint8_t* data = nullptr;
    size_t         len  = 0;
};

// THE ONE SETUP CALL, with ONE CALLER, once before the first paint: the
// backend (install_fonts_or_die, platform_android.cpp) hands in the files it
// read out of the APK's assets. The bytes are COPIED — the caller may free
// or unmap them the moment it returns.
//
// THE RETURN IS THE INSTALL OBSERVED, not assumed: true when each of the
// two files selects as an FT-BACKED cairo face, which is what text_shape
// requires, and carries the "x" the
// marker lane's band centers, the "l" and
// the OS/2 strikeout position the strike is measured on
// (gui_font_strike_band), and the hyphen, the "0" and the five marks the
// sign axis is measured on. Its producer is
// breach-only (the bytes are the repository's own, so a face that fails to
// build is a build defect), and each caller dies on false.
bool gui_font_install_bundled(const GuiFontBytes (&files)[kGuiFontFileCount]);

// A FACE AT A SCALE: what every text consumer holds, the successor of a
// cairo scaled font. `percent` is gui_scale; THE SIZE IS THE FACE'S, every
// use's em the table's (gui_font_table_px; architect 2026-11-26), so the
// value carries none and every cache keyed on a GuiFont keys on the face
// and the percent (the scaled font, gui_font_bundled.cpp's
// gui_outline_scaled_font, keyed on the em; text_shape's run memo, keyed on
// the two fields' bytes). THE ONE CONSTRUCTOR ROAD is render.h's
// gui_font(face); nothing else builds a GuiFont. The member defaults are a
// truthful Label at 100 %.
struct GuiFont {
    GuiFace face    = GuiFace::Label;
    int     percent = 100;
};

// THE USE'S EM IN DEVICE PX at the font's scale: its em in U times gui_scale
// over 100, EXACT — NOT ROUNDED (architect 2026-11-26, the head's THE SIZES:
// a face's em is its source's exact number; the whole-U rule and scaled_px's
// rounding are the authored lengths'): 24 on the tablet at 200 % for a 12-U
// face, 16.56 at 138 %. THE ONE
// READ OF THE EM IN PX: every px-domain font quantity takes it as a double
// (the scaled font's matrix and its cache key, the per-em metrics, the cap,
// the strike, the lifts, the advance bound, the ink band's memo); FreeType
// receives it at its own 26.6, a 64th of a px (the head). NO FLOOR: the
// smallest em any producer makes is 5 px — the table's least, 10 U, at
// gui_scale's least 50 % (device_config.h's is_gui_scale_percent, refused
// at the load) — so every em is positive, which is all its readers need
// (cairo's font matrix must not be singular).
inline double gui_font_em_px(const GuiFont& f) {
    return gui_font_table_px(f.face) * static_cast<double>(f.percent) / 100.0;
}

// THE LINE BOX IN U (the head's THE LINE BOX; architect 2026-11-19):
// the face's ascent and descent at the use's exact em IN U — its size at
// 100 % — each rounded up to a whole U (our rule, GTK's line box being
// whole px; at a whole-px size FreeType's size request rounds them the same
// way), the line box their sum. 11 + 3 at 12 U, 10 + 3 at 10 U
// (Liberation Sans, both files). Out of line: the file's metrics are the
// install's.
struct GuiLineBoxU {
    int ascent  = 0;
    int descent = 0;
    int line() const { return ascent + descent; }
};
GuiLineBoxU gui_font_line_box_u(const GuiFont& f);

// THE STRIKE'S BAND (architect 2026-10-26: "have coincident markers
// be shown as a strike through … They become one"; "it's the same thickness
// as the regular — for example, a T would have the same thickness"): the
// rows of the bar a struck cue label wears through its run (show_cue_label,
// render.cpp, the one painter), relative to the run's baseline —
// [baseline + dy, baseline + dy + h), REAL EDGES (architect 2026-11-15, the
// no-grid arc: nothing rounded between the face's metrics and the bar; the
// painters lay it at exact coverage). THE THICKNESS IS THE FACE'S STROKE AT
// THE SIZE: the use's file's "l" — one vertical stem — measured across its
// unscaled outline (xMax − xMin, per em, read at the install) times the em.
// THE HEIGHT IS THE FACE'S OWN
// STRIKEOUT POSITION (the file's OS/2 yStrikeoutPosition, per em, read at
// the install): the band centered on it above the baseline. The cues'
// labels are the Label face, the Regular file (2026-11-19);
// for the record, for Liberation Sans Regular (the "l" 180 of 2048 units, the strikeout 530):
// at a 21-px em a stroke of 1.85 px, centered 5.43 above the baseline; at
// 14 px 1.23, 3.62 above; at 10 px 0.88, 2.59 above.
struct GuiStrikeBand {
    double dy = 0.0;   // the band's top edge less the baseline (negative: up)
    double h  = 0.0;   // the band's height, the stroke
};
GuiStrikeBand gui_font_strike_band(const GuiFont& f);

// FIVE MARKS ON ONE RULE, EACH SEATED ON ITS TARGET (kGuiLiftedSigns, one
// table, one reader): a mark rises by its target's ink centre less its own,
// in every use and every run; the targets and every other glyph stay where
// the face drew them.
//   THE FOUR MATH SIGNS SIT ON THE HYPHEN'S AXIS: "+" (U+002B), "="
//   (U+003D), "<" (U+003C) and ">" (U+003E) take the hyphen's ink centre.
//   Liberation Sans keeps its hyphen at 0.386 of its cap but draws the four
//   on Arial's math axis, higher, so the lift is NEGATIVE, downward (the
//   planner's measurement in font units, 2026-10-09). NOTHING CLAMPS A LIFT
//   AT 0: the install stores the signed difference and the one reader adds
//   it whatever its sign.
//   THE PIPE SITS ON THE DIGITS' BAND (architect 2026-10-09: "the
//   pipe should be even"): "|" (U+007C) takes the "0"'s ink centre, so its
//   overhang above and below the digits beside it is the same — wherever
//   the face shows one (the labels' grammar).
// THE LIFTS ARE DERIVED at the install from each file's own unscaled
// outline bounds (gui_font_bundled.cpp), in em units. THE MATCH IS BY GLYPH
// ID after substitution (text_shape compares a shaped glyph's id against
// `glyph`), never by codepoint. The lift moves the ink alone — every
// advance and the run's width are untouched.
enum class GuiSignTarget { HyphenAxis, DigitBand };
struct GuiLiftedSign {
    char32_t      codepoint;
    GuiSignTarget target;   // whose ink centre the mark is seated on
};
inline constexpr std::size_t kGuiSignCount = 5;
inline constexpr GuiLiftedSign kGuiLiftedSigns[kGuiSignCount] = {
    {U'+', GuiSignTarget::HyphenAxis},
    {U'=', GuiSignTarget::HyphenAxis},
    {U'<', GuiSignTarget::HyphenAxis},
    {U'>', GuiSignTarget::HyphenAxis},
    {U'|', GuiSignTarget::DigitBand},
};
struct GuiSignLift {
    unsigned glyph   = 0;    // the face's glyph id for the mark
    double   lift_em = 0.0;  // up-positive, in em
};
struct GuiSignAxis {
    GuiSignLift signs[kGuiSignCount] = {};  // in kGuiLiftedSigns' order
};
// The axis of `face`'s file: its measured lifts.
const GuiSignAxis& gui_sign_axis(GuiFace face);

// The lift of one shaped glyph in DEVICE px at the font's scale, HarfBuzz's
// sense (up-positive), unrounded: the mark's lift times the em, 0 for every
// glyph that is not one of the five marks. text_shape's one reader.
inline double gui_sign_lift_px(const GuiFont& f, unsigned glyph) {
    const GuiSignAxis& axis = gui_sign_axis(f.face);
    for (std::size_t i = 0; i < kGuiSignCount; ++i) {
        const GuiSignLift& s = axis.signs[i];
        if (s.lift_em != 0.0 && s.glyph == glyph)
            return s.lift_em * gui_font_em_px(f);
    }
    return 0.0;
}

// THE FACE'S CAIRO SCALED FONT at this scale (the use's file at its em,
// SLIGHT, outlines only): borrowed, owned by the face owner and cached on
// the em (the scale and the face's table size, GuiFont above); GUI thread
// only.
// text_shape shapes and paints every glyph on it.
cairo_scaled_font_t* gui_outline_scaled_font(const GuiFont& f);

// THE TRACKING, in DEVICE px per glyph: 0 (the head; the mechanism stays,
// one number): every advance HarfBuzz returns is shortened by it, so a
// run's width stays the plain sum of its advances (text_shape.h).
inline double gui_tracking_px(const GuiFont&) {
    return 0.0;
}

// AN UPPER BOUND ON ONE GLYPH'S ADVANCE at the font's scale, in device px:
// the use's file's widest (its hhea maximum) at its em. A cull bound
// over-estimates by design; no layout reads this.
double gui_font_advance_bound_px(const GuiFont& f);

