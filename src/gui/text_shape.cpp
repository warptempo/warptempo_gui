#include "text_shape.h"

#include "text_raster.h"   // the glyphs' exact-place raster road

#include <cairo/cairo-ft.h>
#include <hb-ft.h>
#include <hb.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <utility>

namespace text_shape {

namespace {

// HarfBuzz positions arrive in 26.6 fixed point here: hb-ft scales the font
// from the FT face's own size metrics, so every offset and advance is a
// pixel value times 64.
constexpr double k26Dot6 = 64.0;

// RAII over the FT face lock the shaping pass holds. The release is
// unconditional: the body allocates (the glyph vector), so no plain call at
// the end could be trusted to run, and the buffer (declared after it) goes
// before the unlock, which is what cairo requires.
//
// THE LOCK STAYS AROUND EVERY SHAPE, cached hb font or not: cairo's lock
// sets this scaled font's size on its FT face (and finds the face's
// variation coordinates as the face owner set them, gui_font_system.cpp),
// and hb-ft reads the face's live size for every advance at shape time.
class ScaledFontFace {
public:
    explicit ScaledFontFace(cairo_scaled_font_t* font)
        : font_(font), face_(cairo_ft_scaled_font_lock_face(font)) {}
    ~ScaledFontFace() { cairo_ft_scaled_font_unlock_face(font_); }
    ScaledFontFace(const ScaledFontFace&) = delete;
    ScaledFontFace& operator=(const ScaledFontFace&) = delete;
    FT_Face face() const { return face_; }

private:
    cairo_scaled_font_t* font_;
    FT_Face              face_;
};

// THE ONE HB FONT PER SCALED FONT (architect 2026-10-07: the stutter at full
// zoom-out on the phase-reset axis, 435 flag labels shaped per paint, is fixed
// by caching it). Building an hb font through hb_ft_font_create also builds a
// fresh hb face, so HarfBuzz re-read cmap/GSUB/GPOS and rebuilt its shape plan
// and advance cache for EVERY run — 5 to 6.5 us a label on the laptop at 300,
// nearly the whole cost of a shape; cached, a label costs under 1 us
// (measured 2026-10-07). So the hb font is built ONCE PER
// cairo_scaled_font_t and hung on it as cairo USER DATA, destroyed by cairo
// with it: KEYED ON THE SCALED FONT'S IDENTITY by construction. The face
// owner holds one scaled font per use for the process's life
// (gui_outline_scaled_font), so there is one hb font per use. Built inside
// the caller's lock, so hb-ft reads its scale off the face at this scaled
// font's own size.
//
// THE VARIATION COORDINATES REACH THE SHAPER THROUGH hb_ft_font_create
// ITSELF (HarfBuzz 14.3.1, src/hb-ft.cc): it ends in hb_ft_font_changed,
// which reads the FT face's CURRENT blend with FT_Get_Var_Blend_Coordinates
// and hands it to hb_font_set_var_coords_normalized — and the face's
// current blend, inside the lock, is the coordinates the face owner set
// before cairo's face was made (gui_font_system.cpp's THE COORDINATES ARE
// SET BEFORE CAIRO SEES THE FACE). So GSUB and GPOS are applied at those
// coordinates (the kerning's and the anchors' deltas off the tables'
// variation stores), and the advances, which hb-ft takes from FreeType
// (hb_ft_get_glyph_h_advances: FT_Get_Advance on the same face), are the
// varied face's `HVAR` advances; no hb_font_set_variations call is made
// here, and one would be wrong twice over, since hb-ft answers a changed
// hb font by pushing its coordinates back INTO the FT face
// (_hb_ft_hb_font_changed), behind cairo's snapshot. THE CACHE STAYS RIGHT
// BECAUSE NOTHING IT COPIED CAN MOVE: one FT face per use, coordinated once
// and never again, so the coordinates this hb font took at its build are
// the face's for the process's life; nothing changes the hb font after its
// build (hb_ft_font_set_load_flags touches hb-ft's own record, not the
// font's serial), so hb-ft never rewrites the face's size or coordinates
// from it, and its advance cache, filled at this scaled font's one size, is
// never stale.
//
// THE HB FONT LOADS OUTLINES ONLY (gui_font_system.cpp's head, the strike
// rule's glyph-load road): hb-ft's own default, unhinted, plus
// FT_LOAD_NO_BITMAP, so no advance is ever read off an embedded strike.
// GUI thread only, like the scaled font it hangs on.
cairo_user_data_key_t g_hb_font_key;

void destroy_hb_font(void* font) {
    hb_font_destroy(static_cast<hb_font_t*>(font));
}

hb_font_t* hb_font_of(cairo_scaled_font_t* scaled, FT_Face locked_face) {
    if (void* cached = cairo_scaled_font_get_user_data(scaled, &g_hb_font_key))
        return static_cast<hb_font_t*>(cached);
    hb_font_t* font = hb_ft_font_create(locked_face, nullptr);
    hb_ft_font_set_load_flags(
        font, FT_LOAD_DEFAULT | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP);
    cairo_scaled_font_set_user_data(scaled, &g_hb_font_key, font,
                                    destroy_hb_font);
    return font;
}

class HbBuffer {
public:
    HbBuffer() : buffer_(hb_buffer_create()) {}
    ~HbBuffer() { hb_buffer_destroy(buffer_); }
    HbBuffer(const HbBuffer&) = delete;
    HbBuffer& operator=(const HbBuffer&) = delete;
    hb_buffer_t* get() const { return buffer_; }

private:
    hb_buffer_t* buffer_;
};

// THE SCRIPTS THE PLATFORM NEVER LETTER-SPACES (text_shape.h's THE LETTER
// SPACING): minikin's isLetterSpacingCapableScript, its list as it stands
// (libs/minikin/LetterSpacingUtils.h), mostly the scripts with cursive
// connection.
bool letter_spacing_capable(hb_script_t script) {
    return !(script == HB_SCRIPT_ARABIC || script == HB_SCRIPT_NKO ||
             script == HB_SCRIPT_PSALTER_PAHLAVI ||
             script == HB_SCRIPT_MANDAIC || script == HB_SCRIPT_MONGOLIAN ||
             script == HB_SCRIPT_PHAGS_PA || script == HB_SCRIPT_DEVANAGARI ||
             script == HB_SCRIPT_BENGALI || script == HB_SCRIPT_GURMUKHI ||
             script == HB_SCRIPT_MODI || script == HB_SCRIPT_SHARADA ||
             script == HB_SCRIPT_SYLOTI_NAGRI ||
             script == HB_SCRIPT_TIRHUTA || script == HB_SCRIPT_OGHAM);
}

// THE ONE ROAD: shape `utf8` whole with HarfBuzz on `font`'s scaled font's
// own FT face, through the hb font cached on that scaled font (hb_font_of),
// and append the glyphs to `run`; each glyph's cluster is its byte index into
// the string. THE FEATURES AND THE LETTER SPACING ARE THE PLATFORM'S FOR THE
// FACE'S ROLE (text_shape.h, their owner): `liga` and `clig` off where the
// role's letter spacing exceeds 0.03 em and `chws` on, over the whole run,
// every other feature HarfBuzz's default; then one letter space
// (gui_tracking_px, gui_font.h) on the advance of the last glyph of every
// cluster but the run's last, none in a script the platform never spaces.
void append_glyphs(const GuiFont& font, std::string_view utf8,
                   ShapedRun& run) {
    cairo_scaled_font_t* scaled   = gui_outline_scaled_font(font);
    ScaledFontFace       locked(scaled);
    hb_font_t*           hb_font  = hb_font_of(scaled, locked.face());
    HbBuffer             buffer;

    hb_buffer_add_utf8(buffer.get(), utf8.data(),
                       static_cast<int>(utf8.size()), 0,
                       static_cast<int>(utf8.size()));
    // Direction is ours (LTR horizontal runs only); script and language are
    // guessed from the text, which leaves the already-set direction alone.
    hb_buffer_set_direction(buffer.get(), HB_DIRECTION_LTR);
    hb_buffer_guess_segment_properties(buffer.get());

    constexpr unsigned kWholeRun = HB_FEATURE_GLOBAL_END;
    const hb_feature_t features[3] = {
        {HB_TAG('c', 'h', 'w', 's'), 1, HB_FEATURE_GLOBAL_START, kWholeRun},
        {HB_TAG('l', 'i', 'g', 'a'), 0, HB_FEATURE_GLOBAL_START, kWholeRun},
        {HB_TAG('c', 'l', 'i', 'g'), 0, HB_FEATURE_GLOBAL_START, kWholeRun},
    };
    const bool no_optional_ligatures =
        std::fabs(gui_face_role(font.face).letter_spacing_em) > 0.03;
    hb_shape(hb_font, buffer.get(), features, no_optional_ligatures ? 3 : 1);

    const double letter_space =
        letter_spacing_capable(hb_buffer_get_script(buffer.get()))
            ? gui_tracking_px(font)
            : 0.0;

    unsigned            count = 0;
    const hb_glyph_info_t*     infos =
        hb_buffer_get_glyph_infos(buffer.get(), &count);
    const hb_glyph_position_t* positions =
        hb_buffer_get_glyph_positions(buffer.get(), &count);

    for (unsigned i = 0; i < count; ++i) {
        ShapedGlyph glyph;
        // After shaping, `codepoint` holds the substituted GLYPH ID.
        glyph.glyph_index  = infos[i].codepoint;
        // The byte index this glyph's cluster starts at (see ShapedGlyph).
        glyph.cluster      = infos[i].cluster;
        glyph.x_offset_px  = positions[i].x_offset / k26Dot6;
        glyph.y_offset_px  = positions[i].y_offset / k26Dot6;
        glyph.x_advance_px = positions[i].x_advance / k26Dot6;
        // The letter space after a cluster that another cluster follows.
        if (i + 1 < count && infos[i + 1].cluster != infos[i].cluster)
            glyph.x_advance_px += letter_space;
        run.width_px += glyph.x_advance_px;
        run.glyphs.push_back(glyph);
    }
}

} // namespace

ShapedRun shape_text_run(const GuiFont& font, std::string_view utf8) {
    ShapedRun run;
    run.font = font;
    if (utf8.empty()) return run;
    append_glyphs(font, utf8, run);
    return run;
}

SharedRun memoized_run(const GuiFont& font, std::string_view utf8) {
    // The contract, the premise identity rests on and the clear's harmlessness
    // are at the declaration. The key is the font's two fields' bytes — the
    // face, which fixes the file, the em and the role (gui_font.h's GuiFont),
    // and the scale the font was built at — then the text's: the uses'
    // faces differ in the first, so the ruler's timestamps and the cue
    // labels never collide.
    constexpr std::size_t kMemoCap = 4096;
    static std::unordered_map<std::string, SharedRun> memo;
    std::string key;
    key.reserve(utf8.size() + 2 * sizeof(int));
    const int face = static_cast<int>(font.face);
    key.append(reinterpret_cast<const char*>(&face), sizeof face);
    key.append(reinterpret_cast<const char*>(&font.percent),
               sizeof font.percent);
    key.append(utf8);
    const auto it = memo.find(key);
    if (it != memo.end()) return it->second;
    if (memo.size() >= kMemoCap) memo.clear();
    return memo
        .emplace(std::move(key), std::make_shared<const ShapedRun>(
                                     shape_text_run(font, utf8)))
        .first->second;
}

// THE RUN'S GLYPHS PLACED at the baseline origin (x, y) into `placed_glyphs`,
// emptied first and refilled — the one placement the painter hands the
// raster road and the ink measure below reads, so the two cannot part. THE
// ARITHMETIC IS FIXED, in this order: the pen starts AT x, each glyph stands
// at the pen plus its x offset, then the pen takes its advance. Never
// reassociated and never a run placed at origin zero and translated after:
// the placement is fractional, and a glyph whose x differs in its last bit
// can land on a different 64th (text_raster's phase) and change its
// antialiased pixels.
static void place_glyphs(const ShapedRun& run, double x, double y,
                         std::vector<cairo_glyph_t>& placed_glyphs) {
    placed_glyphs.clear();
    placed_glyphs.reserve(run.glyphs.size());
    double pen_x = x;
    for (const ShapedGlyph& glyph : run.glyphs) {
        cairo_glyph_t placed;
        placed.index = glyph.glyph_index;
        placed.x     = pen_x + glyph.x_offset_px;
        // HarfBuzz y is up-positive, cairo's is down-positive.
        placed.y     = y - glyph.y_offset_px;
        placed_glyphs.push_back(placed);
        pen_x += glyph.x_advance_px;
    }
}

void show_shaped_run(cairo_t* cr, const ShapedRun& run, double x, double y) {
    if (run.glyphs.empty()) return;
    // THE PAINTER'S ONE REUSED PLACEMENT BUFFER (2026-10-13, a cost cut that
    // paints the same pixels): every paint refills it (place_glyphs) instead
    // of allocating a vector per run (a cue label and the ruler's major
    // label each place their ink). It keeps its capacity, so the steady
    // state allocates nothing. NOTHING ELSE TOUCHES
    // IT: the fill and the text_raster::show_glyphs that reads it are back
    // to back here, this function calls only the raster road between them
    // and is never re-entered from inside itself. GUI THREAD ONLY, the
    // declaration's contract (the raster road it feeds holds unlocked
    // statics, text_raster.h); the buffer's thread_local storage costs
    // nothing on the one thread that paints.
    //
    // THE GLYPHS GO DOWN THROUGH THE RASTER ROAD (architect 2026-11-15, the
    // no-grid arc; text_raster.h's head holds the road and why it is not
    // cairo_show_glyphs): each at its exact place, to a 64th of a px on
    // both axes, in the context's current source under its clip; the
    // context's state and path untouched.
    thread_local std::vector<cairo_glyph_t> placed_glyphs;
    place_glyphs(run, x, y, placed_glyphs);
    text_raster::show_glyphs(cr, gui_outline_scaled_font(run.font),
                             placed_glyphs.data(),
                             static_cast<int>(placed_glyphs.size()));
}

RunPrefix fitting_prefix(const ShapedRun& run, double max_px) {
    // The walk (the declaration): a prefix ends where the next glyph opens
    // a new cluster, or at the run's end; the last that fits is the answer.
    RunPrefix best;
    double advance = 0.0;
    const std::size_t n = run.glyphs.size();
    for (std::size_t i = 0; i < n; ++i) {
        advance += run.glyphs[i].x_advance_px;
        const bool cluster_ends =
            i + 1 == n || run.glyphs[i + 1].cluster != run.glyphs[i].cluster;
        if (!cluster_ends) continue;
        if (advance > max_px) break;
        best = RunPrefix{i + 1, advance};
    }
    return best;
}

void show_shaped_run_prefix(cairo_t* cr, const ShapedRun& run,
                            std::size_t glyphs, double x, double y) {
    if (run.glyphs.empty() || glyphs == 0) return;
    // show_shaped_run's buffer and arithmetic, its first `glyphs` placed
    // glyphs handed down.
    thread_local std::vector<cairo_glyph_t> placed_glyphs;
    place_glyphs(run, x, y, placed_glyphs);
    const std::size_t count = std::min(glyphs, placed_glyphs.size());
    text_raster::show_glyphs(cr, gui_outline_scaled_font(run.font),
                             placed_glyphs.data(), static_cast<int>(count));
}

} // namespace text_shape
