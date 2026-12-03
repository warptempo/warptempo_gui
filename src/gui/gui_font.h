#pragma once

// THE ONE FACE OWNER: every text the canvas shapes and rasters itself names
// its face here and nowhere else, so the painters never name a font. THE
// CANVAS WEARS THE FACE THE CHROME WEARS, ASKED OF THE SYSTEM AT START;
// NOTHING IS BUNDLED (architect 2026-11-29: "Roboto (the system face)",
// "stock for everything"): the chrome's text is the Material components'
// own, in the system's face, and the canvas column's two texts — the
// ruler's digits and the markers' labels — are drawn in the file the
// system's font matcher answers for the family and weight Material's type
// scale names for them, by ONE implementation, gui_font_system.cpp (the
// ask, the file, its variation coordinates), through FreeType. THE FACE IS
// WHATEVER THE MATCHER RETURNS: no file, family metric or glyph of it is a
// fact of this tree, and every number read off it is read at the install.
//
// THE USES AND THEIR ROLES — ONE TABLE, kGuiFaceRoles below, each use THE
// NEAREST ROLE OF MATERIAL 3'S TYPE SCALE, TAKEN WHOLE where the canvas has
// the quantity (its size, its weight, its letter spacing; the tokens are the
// Material Components for Android library's, 1.14.0, res/values/values.xml,
// styles TextAppearance.M3.Sys.Typescale.*): THE RULER'S DIGITS (`Small`)
// ARE LABEL SMALL and THE MARKERS' LABELS (`Label`, the history lane's with
// them) ARE LABEL MEDIUM. A role's lineHeight (16sp for both) is no canvas
// quantity: the lanes' heights are the canvas's own lengths (render.h), and
// a text is seated in its lane by THE LINE BOX below.
//
// THE FAMILY AND THE WEIGHT (kGuiFaceFamily, the role's weight): both roles
// name the family `sans-serif-medium` (the library's
// m3_ref_typeface_plain_medium), which the system's font configuration
// declares as an alias of `sans-serif` at weight 500. The native matcher is
// asked for THE FAMILY `sans-serif` AT THE WEIGHT 500, because the alias's
// weight never reaches the native collections: Typeface.java builds an
// alias as a weight-shifted copy of its family's Typeface over the SAME font
// collection (nativeCreateWeightAlias; hwui's
// Typeface::createWithDifferentBaseWeight), registers only the generic
// family names with the native side (setSystemFontMap's list: serif,
// sans-serif, cursive, fantasy, monospace, system-ui), and
// minikin's SystemFonts::findFontCollection answers any other name with the
// default collection, with no weight (AOSP android-15.0.0_r1 and
// android-16.0.0_r1, read 2026-11-30). THE WEIGHT ASKED IS THE ROLE'S
// PLUS THE SYSTEM'S "BOLD TEXT" ADJUSTMENT, clamped as stock text clamps it
// (gui_font_system.cpp's asked_weight; architect 2026-11-29, stock). What
// the matcher then reports, and how the asked weight is reached on a
// variable file, is gui_font_system.cpp's THE WEIGHT.
//
// THE SIZES ARE sp, CONVERTED AS STOCK TEXT CONVERTS THEM, THE SYSTEM'S FONT
// SCALE HONORED (architect 2026-11-29, stock): a use's EM IN DEVICE PX is
// its role's sp through TypedValue.applyDimension(COMPLEX_UNIT_SP, sp, the
// activity's display metrics), asked ONCE AT START by the backend's upcall
// (install_fonts_or_die, platform_android.cpp; MainActivity.spToPx) and
// handed to the install — the conversion is Java's because Android 14's
// non-linear font scaling lives inside it, per sp value. A change of the
// font scale relaunches the activity (it is no word of the manifest's
// configChanges), so the em stands for the process's life. NO FLOOR AND NO
// CLAMP ON THE FONT SCALE: stock text has none. THE EM IS THE CONVERSION'S
// EXACT ANSWER, never rounded: every reader takes it as a double (the
// scaled font's matrix, the per-em metrics), and the one grid it meets is
// FreeType's own 26.6 size, a 64th of a px, where cairo hands the em to
// FT_Set_Char_Size. THE sp NUMBERS HAVE ONE STATEMENT, the table.
//
// THE LINE BOX (architect 2026-11-19; whole while the em is exact,
// 2026-11-26): the face's ascent and descent AT THE EM IN U — the em in
// device px over the scale (gui_scale_percent(), render.h) — each rounded
// UP to a whole U, gui_font_line_box_u below. THE ROUNDING IS OUR RULE: it
// holds for any em, a fractional one included (at a whole-px size it is
// what FreeType's size request does, the ascender ceiled and the descender
// floored). render.h's line_box_baseline seats a text by it in a box of
// whole U; the box's numbers are the face's and the font scale's, so no
// comment states them.
//
// THE VERTICAL METRICS ARE THE FACE'S OWN (architect 2026-10-23: the
// face's own box is the truthful one): FreeType's ascender and descender
// of the file AS VARIED (gui_font_system.cpp's THE MEASURES), read once per
// use at the install, in em. Every text stands on the line-box rule's
// baseline (line_box_baseline).
//
// THE SHAPING IS THE FACE'S OWN, AS THE PLATFORM SHAPES A TEXT OF THE ROLE
// (architect 2026-11-29, stock; text_shape.h, the one shaping chokepoint):
// the face's own advances, kerning and substitutions, and THE ROLE'S LETTER
// SPACING between the clusters (gui_tracking_px below). No rule of this
// tree's own moves a glyph: the digits are whatever the face draws.
//
// EVERY FACE DRAWS ITS ANTIALIASED OUTLINE AT EVERY SIZE, NEVER AN EMBEDDED
// BITMAP STRIKE (architect 2026-10-06): the install hides any strike from
// FreeType and every glyph load passes FT_LOAD_NO_BITMAP
// (gui_font_system.cpp's head). Every run is shaped by HarfBuzz and
// painted under SLIGHT hinting through the raster road, each glyph at its
// exact place (text_shape.h, text_raster.h). THE HINTING IS IN Y ONLY
// (FT_LOAD_NO_BITMAP | FT_LOAD_TARGET_LIGHT, text_raster.cpp's kLoadFlags:
// FreeType's light target, the mechanism at gui_font_system.cpp's THE
// CANVAS'S HINTER): the outline is grid-fitted in y, every x is the unhinted
// outline's and every advance unhinted; the hinted glyph is then placed at
// its exact baseline, which may be fractional (text_raster.cpp translates
// the outline by the y phase). SO AN EXACT EM COSTS NO SHARPNESS ACROSS
// (2026-11-26): no column was ever fitted for a whole em to keep, and the
// rows are fitted at whatever em the outline is scaled to.

#include <cairo/cairo.h>

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

// THE USES (the head's table): the ruler's digits (`Small`) and the
// markers' labels (`Label`).
enum class GuiFace {
    Small, Label
};
inline constexpr std::size_t kGuiFaceCount = 2;

// THE FAMILY THE MATCHER IS ASKED FOR (the head's THE FAMILY AND THE
// WEIGHT): the generic family the roles' `sans-serif-medium` aliases.
inline constexpr const char* kGuiFaceFamily = "sans-serif";

// THE ROLE TABLE (the head): per use, in GuiFace's order, its Material 3
// type-scale role's three numbers as the library's style spells them
// (android:textSize in sp; the weight of the family the style names,
// `sans-serif-medium`, 500; android:letterSpacing in em). THE ONE STATEMENT
// OF EACH NUMBER: the backend converts `sp` (the head's THE SIZES), the
// install asks the matcher for `weight` under the system's adjustment (the
// head's THE FAMILY AND THE WEIGHT), and text_shape spaces the clusters
// by `letter_spacing_em` (gui_tracking_px).
struct GuiFaceRole {
    double sp                = 0.0;
    int    weight            = 0;
    double letter_spacing_em = 0.0;
};
inline constexpr GuiFaceRole kGuiFaceRoles[kGuiFaceCount] = {
    // Small, the ruler's digits: TextAppearance.M3.Sys.Typescale.LabelSmall
    {11.0, 500, 0.04545455},
    // Label, the markers' labels: TextAppearance.M3.Sys.Typescale.LabelMedium
    {12.0, 500, 0.04166667},
};
inline constexpr const GuiFaceRole& gui_face_role(GuiFace face) {
    return kGuiFaceRoles[static_cast<std::size_t>(face)];
}

// THE ONE SETUP CALL, with ONE CALLER, once before the first paint: the
// backend (install_fonts_or_die, platform_android.cpp) hands in each use's
// em in device px, in GuiFace's order (the head's THE SIZES), and the
// system's font weight adjustment (the head's THE FAMILY AND THE WEIGHT;
// 0 where the system has none), and the install asks the system for each
// use's face, opens its file, sets its variation coordinates and measures
// it (gui_font_system.cpp).
//
// THE RETURN IS THE INSTALL OBSERVED, not assumed, AND `report` IS ITS ONE
// LINE FOR THE LOG, written either way: true when every use's face selects
// as an FT-BACKED cairo face, which is what text_shape requires, and has
// the ascent every seat reads — `report` then names, per use, the file's
// path, its collection index, the em, the weight asked (and the adjustment
// in it where that is not 0) and the weight the matcher reported, the
// design coordinates set, and whether the file carries `HVAR`
// (gui_font_system.cpp's THE MEASURES); false at the first thing the
// system or the file refused, `report` naming what failed and the path. NO
// FALLBACK FACE AND NO RECOVERY: the caller logs the line and dies on
// false.
bool gui_font_install_system(const double (&em_px)[kGuiFaceCount],
                             int weight_adjustment, std::string& report);

// A FACE AT A SCALE: what every text consumer holds, the successor of a
// cairo scaled font. `percent` is the scale (gui_scale_percent(), render.h),
// the one thing of a font stated in U, its line box, is stated at
// (gui_font_line_box_u); THE EM IS THE FACE'S, fixed at the install
// (gui_font_em_px), so the value carries none. Every cache keyed on a
// GuiFont keys on its two fields (text_shape's run memo); the scaled font
// is one per face (gui_outline_scaled_font). THE ONE CONSTRUCTOR ROAD is
// render.h's gui_font(face); nothing else builds a GuiFont. The member
// defaults are a truthful Label at 100 %.
struct GuiFont {
    GuiFace face    = GuiFace::Label;
    int     percent = 100;
};

// THE USE'S EM IN DEVICE PX: its role's sp as the system converted it at
// the start (the head's THE SIZES), EXACT — NOT ROUNDED, and the same for
// the process's life. THE ONE READ OF THE EM IN PX: every px-domain font
// quantity takes it as a double (the scaled font's matrix, the per-em
// metrics, the strike, the letter spacing, the advance bound); FreeType
// receives it at its own 26.6, a 64th of a px (the head). Positive wherever
// the system's font scale is, which is all its readers need (cairo's font
// matrix must not be singular). Out of line: the em is the install's.
double gui_font_em_px(const GuiFont& f);

// THE LINE BOX IN U (the head's THE LINE BOX; architect 2026-11-19): the
// face's ascent and descent at the use's exact em IN U — its em in device
// px times 100 over the font's percent — each rounded up to a whole U (our
// rule; at a whole-px size FreeType's size request rounds them the same
// way), the line box their sum. Out of line: the face's metrics are the
// install's.
struct GuiLineBoxU {
    int ascent  = 0;
    int descent = 0;
    int line() const { return ascent + descent; }
};
GuiLineBoxU gui_font_line_box_u(const GuiFont& f);

// THE STRIKE'S BAND (architect 2026-10-26: "have coincident markers
// be shown as a strike through … They become one"), STOCK ANDROID'S
// STRIKE-THROUGH (architect 2026-11-29: stock wins wherever stock has a
// default): the rows of the bar a struck marker label wears through its
// run (show_flag_label, render.cpp, the one painter), relative to the run's
// baseline — [baseline + dy, baseline + dy + h), REAL EDGES (architect
// 2026-11-15, the no-grid arc: nothing rounded between the em and the bar;
// the painter lays it at exact coverage). THE BAND IS THE EM'S ALONE, as
// Paint.STRIKE_THRU_TEXT_FLAG draws it (AOSP android-15.0.0_r1 and
// android-16.0.0_r1, read 2026-11-30: libs/hwui/hwui/Paint.h's
// kStdStrikeThru_Offset = -6/21 em, kStdStrikeThru_Thickness = 1/18 em and
// kStdStrikeThru_Top = the offset less half the thickness;
// libs/hwui/hwui/Canvas.cpp's drawTextDecorations puts the top at the
// baseline plus Top times the text size, and DrawTextFunctor.h's
// drawStroke draws the rect max(thickness, 1 px) tall): dy = -(6/21 +
// 1/36) em, h = max(1/18 em, 1 px). No metric of the face is read: stock's
// strike reads none.
struct GuiStrikeBand {
    double dy = 0.0;   // the band's top edge less the baseline (negative: up)
    double h  = 0.0;   // the band's height, the stroke
};
GuiStrikeBand gui_font_strike_band(const GuiFont& f);

// THE FACE'S CAIRO SCALED FONT (the use's face at its em, SLIGHT, outlines
// only): borrowed, owned by the face owner, one per use for the process's
// life; GUI thread only. text_shape shapes and paints every glyph on it.
cairo_scaled_font_t* gui_outline_scaled_font(const GuiFont& f);

// THE LETTER SPACING, in DEVICE px: the role's letterSpacing, an em
// fraction, times the use's em (Android's own product: minikin's
// LayoutPiece computes paint.letterSpacing * size). text_shape's one
// reader lays it BETWEEN THE CLUSTERS of a run, as the platform lays a
// line of text (text_shape.h's THE LETTER SPACING).
inline double gui_tracking_px(const GuiFont& f) {
    return gui_face_role(f.face).letter_spacing_em * gui_font_em_px(f);
}

// AN UPPER BOUND ON ONE GLYPH'S ADVANCE at the font's scale, in device px:
// the widest advance of the use's face as varied (measured over every
// glyph at the install, gui_font_system.cpp's THE MEASURES) at its em, plus
// the letter spacing a glyph's advance may carry. A cull bound
// over-estimates by design; no layout reads this.
double gui_font_advance_bound_px(const GuiFont& f);
