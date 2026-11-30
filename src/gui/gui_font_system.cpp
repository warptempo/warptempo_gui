#include "gui_font.h"

// THE FACE OWNER'S ONE IMPLEMENTATION (gui_font.h): at the start, once, each
// use's face is ASKED OF THE SYSTEM through the NDK's font matcher
// (android/font_matcher.h, API 29, libandroid), its file is opened from the
// path the matcher names, its variation coordinates are set, and it becomes
// an FT face wrapped as a cairo font face — the FT-backed shape text_shape
// requires, since it shapes on the scaled font's own FT face through hb-ft.
// Nothing is bundled and nothing stands in for a face the system cannot
// give (architect 2026-11-29: the canvas wears the face the chrome wears).
//
// THE ASK (ask_system_face): AFontMatcher_create, AFontMatcher_setStyle(the
// asked weight, asked_weight below; upright),
// AFontMatcher_match(kGuiFaceFamily, one Latin digit) — the matcher
// itemizes the text it is handed and answers the font that draws its first
// run, so a digit asks for the family's own Latin file, the one the
// chrome's text is drawn from. What it answers is read off the AFont: the
// file's path, its index in a collection (a `.ttc` is possible), its
// weight, and the variation settings the system's font configuration lists
// for that entry.
//
// THE FILE IS OPENED FROM THE PATH (FT_New_Face with the collection index),
// never read into a buffer of this file's: FreeType owns its stream for the
// face's life (the dependency is built with FreeType's mmap stream,
// deps/20_freetype.sh, so the face reads the file's own pages, the ones
// every process that maps that system font shares, and HarfBuzz reads its
// tables from the same mapping), and there is no byte buffer whose lifetime
// this file would have to keep.
//
// THE WEIGHT — WHAT THE MATCHER REPORTS AND HOW THE ASKED WEIGHT IS REACHED
// (AOSP android-15.0.0_r1 and android-16.0.0_r1, read 2026-11-30:
// frameworks/base/native/android/system_fonts.cpp's AFontMatcher_match;
// minikin's FontCollection::getBestFont, FontFamily::getClosestMatch and
// getVariationFamilyAdjustment, FakedFont::typeface): the system's sans-serif
// is one variable file. Where the font configuration lists it as ONE ENTRY
// PER WEIGHT, each with its own `wght` (fonts.xml's shape), the closest
// match is the entry of the asked weight and the matcher reports that
// weight and that `wght`. Where it lists ONE ENTRY FOR THE WHOLE FAMILY
// (font_fallback.xml's `supportedAxes="wght,ital"`, Android 15's shape),
// minikin answers that one font with the asked weight as an ADJUSTMENT
// beside it (the FakedFont's fakery), which the platform applies when it
// draws, re-instancing the typeface at `wght` = the asked weight — and
// AFontMatcher_match reads the font alone (`getBestFont(...).font`, its
// baseTypeface()), so it reports the entry's own weight and axes and DROPS
// THE ADJUSTMENT. Android 16's readonly typeface redesign computes the same
// adjustment another way (FontFamily::getClosestMatch's merge) and the
// matcher drops it the same way. SO THE RULE HERE IS THE PLATFORM'S DRAW,
// NOT THE MATCHER'S REPORT (set_design_coordinates): every axis value the
// AFont reports is applied; then, where the file has a `wght` axis whose
// range holds the asked weight and the reported settings do not already
// put it there, `wght` IS SET TO THE ASKED WEIGHT. THE CANVAS'S TEXT IS
// DRAWN AT THE ASKED WEIGHT WHEREVER THE FILE CAN DRAW IT. An axis the
// file has and nobody names stays at the file's default; a file with no
// variation table is drawn as it is.
//
// THE COORDINATES ARE SET BEFORE CAIRO SEES THE FACE, ONE FT FACE PER USE,
// NEVER RE-COORDINATED (cairo 1.18.4, src/cairo-ft-font.c): cairo carries no
// variation of its own for a face it is handed.
// cairo_ft_font_face_create_for_ft_face builds its unscaled font from the
// FT face and SNAPSHOTS the face's design coordinates into it
// (_cairo_ft_unscaled_font_init: FT_Get_MM_Var, then
// FT_Get_Var_Design_Coordinates into `variations`); every lock of a scaled
// font made from it (cairo_ft_scaled_font_lock_face, and cairo's own glyph
// loads) runs cairo_ft_apply_variations, which starts from that snapshot,
// folds in the font options' variations string (none here), and calls
// FT_Set_Var_Design_Coordinates whenever the face's current coordinates
// differ from the result. So coordinates set on the FT face AFTER the cairo
// face exists are overwritten at the next lock, silently, and the Medium
// would draw the file's default weight; and one FT face shared by two uses
// at two coordinates would be re-coordinated at every lock. Hence the order
// in build_use — FT_Set_Var_Design_Coordinates, then the measures, then the
// cairo face — and A FACE OF ITS OWN FOR EACH USE (two uses of one file at
// one weight hold two FT faces, each opened from the path). With the
// snapshot equal to the face's coordinates a lock finds nothing to change
// and sets nothing. This is the mechanism's one statement; text_shape.cpp's
// hb_font_of says how the same coordinates reach HarfBuzz.
//
// THE MEASURES ARE THE VARIED FACE'S (FreeType 2.14.3): everything the
// install reads is read AFTER the coordinates are set, on the face itself.
// FT_Set_Var_Design_Coordinates (src/base/ftmm.c) sets the blend
// (truetype's TT_Set_Var_Design), then runs the metrics-variations service
// (tt_apply_mvar, src/truetype/ttgxvar.c): the face's ascender, descender
// and height take the `MVAR` table's hasc / hdsc / hlgp deltas;
// it then drops the autohinter's per-face data, so the light hinter's zones
// are recomputed from the varied outlines. A glyph load applies the `gvar`
// deltas to the UNSCALED outline before any scaling (src/truetype/
// ttgload.c: TT_Vary_Apply_Glyph_Deltas wherever the face is not at its
// default instance), so a FT_LOAD_NO_SCALE measure reads the varied design
// and every scaled, hinted load of the raster road draws it; an advance is
// the `hmtx` value under its `HVAR` delta (src/sfnt/ttmtx.c). The face's
// own max_advance_width is the default instance's (`hhea` has no variation),
// so the widest advance is measured over the glyphs instead (measure_use).
// THE LOG'S `HVAR` / `no HVAR` (has_hvar) says whether a varied face's
// advances are exact at a fractional em; no behavior follows from it:
// hb-ft takes every advance from FT_Get_Advance, whose fast road refuses a
// varied face with no `HVAR`, and the slow road it falls back on loads the
// glyph and scales its advance by the TrueType size's whole ppem.
//
// OUTLINES ONLY, NEVER A STRIKE (architect 2026-10-06; gui_font.h's head).
// The roads below run on whatever file the system gives, so a strike in it
// is closed off — and FreeType reads a strike on two roads, both closed
// here: (1) SIZE SELECTION — a TrueType face with strikes answers a size
// request whose ppem ROUNDS to a strike's by SELECTING the strike, scaling
// even the outline at the strike's whole ppem (measured 2026-10-06 on
// FreeType 2.14, a face with strikes at 8–16 ppem: asked for 15.19 ppem it
// gave 15.00), so build_use hides the strikes from FreeType (the face's
// fixed-sizes flag cleared and its count zeroed, the file's bytes
// untouched) and every size is the outline's own scale; (2) GLYPH LOADING —
// every load road passes FT_LOAD_NO_BITMAP: cairo's, as the cairo face's
// load flags; hb-ft's, set on each hb font (text_shape.cpp); the install's
// measurement loads take FT_LOAD_NO_SCALE, which implies it.
//
// THE CANVAS'S HINTER IS SLIGHT (architect 2026-10-02, kept 2026-10-06; the
// raster road is the canvas's own): cairo's SLIGHT is FreeType's light
// target, which grid-fits the VERTICAL direction alone. For a TrueType file
// that is the AUTOHINTER in its light mode (measured 2026-10-06, FreeType
// 2.14) — FreeType's TrueType driver does not hint lightly, so it hands the
// light target to the autohinter rather than to the bytecode interpreter
// (the load equals a forced autohint's; the face's instructions are never
// run on this road), and every x equals the unhinted outline's exactly. The
// hinter snaps the face's zones to whole rows — its rounding of the ink,
// which the per-em seats do not read (every label stands on the line box,
// gui_font_line_box_u). The advances stay unhinted (text_shape's come off
// hb-ft, which loads its own glyphs unhinted), so every scale measures one
// set of widths, and the hinter only decides how the ink sits on the pixel
// rows — fitted to whole rows at the origin, then slid by the baseline's
// own fraction (text_raster.h, the no-grid arc, 2026-11-15). THE GLYPHS ARE
// RASTERIZED GRAY BY FREETYPE ITSELF on that road, no subpixel order (a
// tablet ROTATES, so a subpixel order is not a face fact there); the scaled
// font's antialias, subpixel and hint-metrics options stay at cairo's
// defaults and no painter reads cairo's glyph extents.
//
// LIFETIME: the library, the faces, the scaled fonts and the font options
// are created once and never destroyed — the process's exit reclaims them,
// and there is no second install. The process ends with the activity
// (MainActivity.onDestroy; the rule at platform_android.cpp's android_main
// tail, 2026-10-07), so this once-per-process rule never meets a second
// android_main.

#include <android/font.h>
#include <android/font_matcher.h>

#include <cairo/cairo-ft.h>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_ADVANCES_H
#include FT_MULTIPLE_MASTERS_H
#include FT_TRUETYPE_TABLES_H
#include FT_TRUETYPE_TAGS_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

// One use's whole state: the FT face over the system's file at the use's
// coordinates, the cairo face the painters get, its scaled font at the
// use's em, and what the install measured on the varied face, per em (the
// head's THE MEASURES): the face's ascender and descender — the vertical
// metrics every seat reads — and the widest advance of any glyph
// (gui_font_advance_bound_px).
struct UseFace {
    FT_Face              ft     = nullptr;
    cairo_font_face_t*   face   = nullptr;
    cairo_scaled_font_t* scaled = nullptr;
    double em_px          = 0.0;
    double ascent_em      = 0.0;
    double descent_em     = 0.0;
    double max_advance_em = 0.0;
};

FT_Library            g_library = nullptr;
cairo_font_options_t* g_options = nullptr;
// The uses' faces, in GuiFace's order.
UseFace               g_use[kGuiFaceCount];

constexpr const char* kUseNames[kGuiFaceCount] = {"Small", "Label"};

std::size_t face_index(GuiFace face) { return static_cast<std::size_t>(face); }
const UseFace& use_of(GuiFace face) { return g_use[face_index(face)]; }

// WHAT THE MATCHER ANSWERED for one use (the head's THE ASK): copied off the
// AFont, which is closed before this returns.
struct SystemFace {
    std::string path;
    std::size_t collection_index = 0;
    int         weight           = 0;
    std::vector<std::pair<FT_ULong, float>> axes;   // tag, design value
};

SystemFace ask_system_face(int weight) {
    SystemFace out;
    AFontMatcher* matcher = AFontMatcher_create();
    AFontMatcher_setStyle(matcher, static_cast<uint16_t>(weight), false);
    const uint16_t text[1] = {u'0'};
    AFont* font = AFontMatcher_match(matcher, kGuiFaceFamily, text, 1, nullptr);
    AFontMatcher_destroy(matcher);
    if (font == nullptr) return out;
    if (const char* path = AFont_getFontFilePath(font)) out.path = path;
    out.collection_index = AFont_getCollectionIndex(font);
    out.weight           = AFont_getWeight(font);
    const std::size_t naxes = AFont_getAxisCount(font);
    for (std::size_t i = 0; i < naxes; ++i) {
        const auto index = static_cast<uint32_t>(i);
        out.axes.emplace_back(AFont_getAxisTag(font, index),
                              AFont_getAxisValue(font, index));
    }
    AFont_close(font);
    return out;
}

// One design coordinate, 16.16 as FreeType holds it, as text for the log:
// whole where it is whole.
std::string coordinate_text(FT_ULong tag, FT_Fixed value) {
    char buf[48];
    const double v = static_cast<double>(value) / 65536.0;
    std::snprintf(buf, sizeof buf, "%c%c%c%c=%g",
                  static_cast<char>((tag >> 24) & 0xff),
                  static_cast<char>((tag >> 16) & 0xff),
                  static_cast<char>((tag >> 8) & 0xff),
                  static_cast<char>(tag & 0xff), v);
    return buf;
}

// THE ASKED WEIGHT (gui_font.h's THE FAMILY AND THE WEIGHT; architect
// 2026-11-29, stock): the role's weight plus the system's font weight
// adjustment, clamped to [1, 1000] — a stock TextView's own rule
// (TextView.setTypeface, AOSP android-15.0.0_r1 and android-16.0.0_r1:
// min(max(weight + adjustment, FontStyle.FONT_WEIGHT_MIN),
// FONT_WEIGHT_MAX)), the adjustment 0 where the system has none
// (MainActivity.fontWeightAdjustment). The one weight the matcher's
// setStyle and the `wght` rule (set_design_coordinates) both take.
int asked_weight(int role_weight, int adjustment) {
    return std::min(std::max(role_weight + adjustment, 1), 1000);
}

// WHETHER THE FILE CARRIES `HVAR` (the head's THE MEASURES, the log's
// word): FT_Load_Sfnt_Table with no buffer and a length of 0 answers the
// table's length, or an error where the table is missing.
bool has_hvar(FT_Face ft) {
    FT_ULong length = 0;
    return FT_Load_Sfnt_Table(ft, TTAG_HVAR, 0, nullptr, &length) == 0 &&
           length > 0;
}

// THE USE'S DESIGN COORDINATES, SET ON THE FT FACE (the head's THE WEIGHT,
// its one rule): a file with no variation table takes none (`set` says
// "static"); otherwise every axis starts at the file's default, takes the
// value the matcher reported for its tag, and `wght` takes the asked
// weight (asked_weight) where its range holds it and the reported
// settings left it elsewhere; then FT_Set_Var_Design_Coordinates, whose
// refusal is the answer false. `set` is the coordinates as set, for the log.
bool set_design_coordinates(FT_Face ft, const SystemFace& sys, int weight,
                            std::string& set) {
    FT_MM_Var* mm = nullptr;
    if (FT_Get_MM_Var(ft, &mm) != 0) {
        set = "static";
        return true;
    }
    std::vector<FT_Fixed> coords(mm->num_axis);
    const auto asked = static_cast<FT_Fixed>(weight) * 65536;
    for (FT_UInt i = 0; i < mm->num_axis; ++i) {
        const FT_Var_Axis& axis = mm->axis[i];
        coords[i] = axis.def;
        for (const auto& [tag, value] : sys.axes)
            if (tag == axis.tag)
                coords[i] = static_cast<FT_Fixed>(
                    std::lround(static_cast<double>(value) * 65536.0));
        if (axis.tag == FT_MAKE_TAG('w', 'g', 'h', 't') &&
            axis.minimum <= asked && asked <= axis.maximum)
            coords[i] = asked;
        if (!set.empty()) set += ' ';
        set += coordinate_text(axis.tag, coords[i]);
    }
    const bool ok =
        FT_Set_Var_Design_Coordinates(ft, mm->num_axis, coords.data()) == 0;
    FT_Done_MM_Var(g_library, mm);
    return ok;
}

// THE MEASURES OF ONE USE (the head's THE MEASURES; called after the
// coordinates are set): the face's ascender and descender, and the widest
// advance over every glyph of the face, in font units (FT_Get_Advance
// under FT_LOAD_NO_SCALE, which implies FT_LOAD_NO_HINTING and
// FT_LOAD_NO_BITMAP, so the answer is the varied design's; a glyph that
// will not load has no advance to bound). False where the face has no
// ascent, `what` naming it.
bool measure_use(UseFace& u, const char*& what) {
    const FT_Face ft   = u.ft;
    const double  upem = static_cast<double>(ft->units_per_EM);
    u.ascent_em  = static_cast<double>(ft->ascender) / upem;
    u.descent_em = -static_cast<double>(ft->descender) / upem;
    if (!(u.ascent_em > 0.0)) {
        what = "the face has no ascent";
        return false;
    }
    FT_Fixed widest = 0;
    for (FT_Long g = 0; g < ft->num_glyphs; ++g) {
        FT_Fixed advance = 0;
        if (FT_Get_Advance(ft, static_cast<FT_UInt>(g), FT_LOAD_NO_SCALE,
                           &advance) == 0 &&
            advance > widest)
            widest = advance;
    }
    u.max_advance_em = static_cast<double>(widest) / upem;
    return true;
}

// BUILD ONE USE, in the head's order: the ask, the file, the strikes
// hidden, the coordinates, the measures, and only then the cairo face and
// its scaled font. False at the first refusal, `line` then the whole
// failure (what failed and the path); true with `line` the use's part of
// the start's log line.
bool build_use(std::size_t i, double em_px, int weight_adjustment,
               std::string& line) {
    UseFace&           u      = g_use[i];
    const GuiFaceRole& role   = kGuiFaceRoles[i];
    const int          weight = asked_weight(role.weight, weight_adjustment);
    const SystemFace   sys    = ask_system_face(weight);
    const auto fail = [&](const std::string& what) {
        line = std::string("the canvas's face (") + kUseNames[i] + ", " +
               kGuiFaceFamily + " " + std::to_string(weight) + "): " +
               what + ": " + (sys.path.empty() ? "no path" : sys.path) + "#" +
               std::to_string(sys.collection_index);
        return false;
    };
    if (sys.path.empty()) return fail("the font matcher named no file");
    if (const FT_Error e =
            FT_New_Face(g_library, sys.path.c_str(),
                        static_cast<FT_Long>(sys.collection_index), &u.ft)) {
        u.ft = nullptr;
        return fail("FT_New_Face error " + std::to_string(e));
    }
    // THE STRIKES HIDDEN FROM SIZE SELECTION (the head's road 1): with the
    // flag clear, a size request never matches a strike, so the size is the
    // outline's own scale and no strike is ever selected for a load. A
    // no-op on a file with no strike.
    u.ft->face_flags &= ~static_cast<FT_Long>(FT_FACE_FLAG_FIXED_SIZES);
    u.ft->num_fixed_sizes = 0;
    std::string set;
    if (!set_design_coordinates(u.ft, sys, weight, set))
        return fail("FT_Set_Var_Design_Coordinates refused " + set);
    const char* what = nullptr;
    if (!measure_use(u, what)) return fail(what);
    // Cairo's loads (the head's road 2), on the face AS COORDINATED (the
    // head's THE COORDINATES ARE SET BEFORE CAIRO SEES THE FACE).
    u.face = cairo_ft_font_face_create_for_ft_face(u.ft, FT_LOAD_NO_BITMAP);
    if (cairo_font_face_status(u.face) != CAIRO_STATUS_SUCCESS ||
        cairo_font_face_get_type(u.face) != CAIRO_FONT_TYPE_FT)
        return fail("cairo made no FT-backed face of it");
    // THE USE'S ONE SCALED FONT: its em is fixed for the process
    // (gui_font.h's THE SIZES), so it is built here and never rebuilt; the
    // em is the exact double, which cairo hands to FreeType at 26.6
    // (FT_Set_Char_Size), a 64th of a px. The hb font text_shape shapes with
    // hangs on it as cairo user data (text_shape.cpp's hb_font_of).
    cairo_matrix_t font_matrix;
    cairo_matrix_t ctm;
    cairo_matrix_init_scale(&font_matrix, em_px, em_px);
    cairo_matrix_init_identity(&ctm);
    u.scaled = cairo_scaled_font_create(u.face, &font_matrix, &ctm, g_options);
    if (cairo_scaled_font_status(u.scaled) != CAIRO_STATUS_SUCCESS)
        return fail("cairo made no scaled font of it");
    u.em_px = em_px;
    char buf[96];
    std::snprintf(buf, sizeof buf, " %gsp=%.2fpx ", role.sp, em_px);
    line += std::string(kUseNames[i]) + buf + sys.path + "#" +
            std::to_string(sys.collection_index) + " weight " +
            std::to_string(weight) +
            (weight_adjustment != 0
                 ? " (adjustment " + std::to_string(weight_adjustment) + ")"
                 : std::string()) +
            " (matcher " + std::to_string(sys.weight) + ") [" + set + "] " +
            (has_hvar(u.ft) ? "HVAR" : "no HVAR");
    return true;
}

} // namespace

bool gui_font_install_system(const double (&em_px)[kGuiFaceCount],
                             int weight_adjustment, std::string& report) {
    // Once per process (see LIFETIME above).
    if (g_library != nullptr) {
        report = "the canvas's faces: a second install in one process";
        return false;
    }
    if (FT_Init_FreeType(&g_library) != 0) {
        g_library = nullptr;
        report = "the canvas's faces: FreeType failed to initialize";
        return false;
    }
    // THE ONE OPTION, SLIGHT (the head's THE CANVAS'S HINTER). It rides the
    // scaled font for cairo's own readers; THE RASTERIZER READS IT AS ITS
    // LOAD TARGET — text_raster.cpp loads every glyph with
    // FT_LOAD_TARGET_LIGHT, cairo-ft's own translation of SLIGHT under gray
    // antialiasing, beside the face's FT_LOAD_NO_BITMAP — so a change of
    // this option is a change of that constant too.
    g_options = cairo_font_options_create();
    cairo_font_options_set_hint_style(g_options, CAIRO_HINT_STYLE_SLIGHT);
    std::string line = "the canvas's faces: ";
    for (std::size_t i = 0; i < kGuiFaceCount; ++i) {
        if (i != 0) line += "; ";
        std::string part;
        if (!build_use(i, em_px[i], weight_adjustment, part)) {
            report = std::move(part);
            return false;
        }
        line += part;
    }
    report = std::move(line);
    return true;
}

double gui_font_em_px(const GuiFont& f) {
    return use_of(f.face).em_px;
}

// THE LINE BOX IN U (gui_font.h): the face's ascender and descender times
// the use's exact em in U — its em in device px over the font's scale —
// each ceiled to a whole U (our rule; FreeType's size request rounds the
// same way at a whole-px size). The tolerance keeps a product that lands on
// a whole U from ceiling past it.
GuiLineBoxU gui_font_line_box_u(const GuiFont& f) {
    const UseFace& u = use_of(f.face);
    const auto up = [](double v) {
        return static_cast<int>(std::ceil(v - 1e-9));
    };
    const double em_u = u.em_px * 100.0 / static_cast<double>(f.percent);
    return GuiLineBoxU{up(u.ascent_em * em_u), up(u.descent_em * em_u)};
}

GuiStrikeBand gui_font_strike_band(const GuiFont& f) {
    // Stock's three numbers; the rule and its source are at the
    // declaration (gui_font.h).
    constexpr double kOffsetEm    = -6.0 / 21.0;
    constexpr double kThicknessEm = 1.0 / 18.0;
    constexpr double kTopEm       = kOffsetEm - 0.5 * kThicknessEm;
    const double em = gui_font_em_px(f);
    return GuiStrikeBand{kTopEm * em, std::max(kThicknessEm * em, 1.0)};
}

cairo_scaled_font_t* gui_outline_scaled_font(const GuiFont& f) {
    return use_of(f.face).scaled;
}

double gui_font_advance_bound_px(const GuiFont& f) {
    return use_of(f.face).max_advance_em * gui_font_em_px(f) +
           gui_tracking_px(f);
}
