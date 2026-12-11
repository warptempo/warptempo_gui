#include "gl_canvas.h"

#include "canvas_sink.h"   // GuiCanvasDrawList, GuiCanvasPrimitive
#include "render.h"        // kWaveformGrowMaxQuarters, the grow's lattice (the plate's asserts)
#include "stretch_mapping.h" // the stretch pass's shader and uniforms (HWUI's mapping)

#include <GLES3/gl3.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

// THE GL CANVAS'S OWNER (the class's head, gl_canvas.h): the programs, the
// textures and the frame's GL calls, in their own object the platform's
// present drives (the GL canvas's identity proof:
// docs/engineering/gpu_canvas_2026_10.md §5). The plate's bounds texture is
// re-sent only when its key moved (upload_list), pixel-neutral by its key.
// THE WAVEFORM'S ANTIALIASING
// (architect 2026-10-30): the plate's
// fragment rasterizes the bars' tips at exact coverage — the bars stretched
// at their pitch from a fourth, float instance attribute (architect
// 2026-11-14), and in the fade band before a level switch the
// finer level's row drawn too, from a fifth, and the two pictures mixed by
// that fourth attribute's weight (the two-picture blend, architect
// 2026-11-15) — and blends
// source-over (kListFragmentShader's head; the rule at
// render_waveform_columns' head, render.h), and THE TINT (architect
// 2026-11-12, the sweep highlight), the canvas's second blend, a rect
// blended source-over toward its word under the same blend function — A
// RECT WITH REAL EDGES (architect 2026-11-14), each pixel's alpha
// scaled by the exact area of it the rect covers, the canvas's lines at
// their exact places its records at 100 percent.

namespace {

// A SETUP FAILURE IS FATAL (the host's rule, GuiGlCanvasHost): the platform
// writes the line and never returns; the abort behind it states as much to
// the compiler.
[[noreturn]] void canvas_fatal(const GuiGlCanvasHost& host,
                               const char* message) {
    host.fatal(message);
    std::abort();
}

// ONE TRIANGLE OVER THE WHOLE VIEWPORT, its corners from gl_VertexID alone
// ((-1,-1), (3,-1), (-1,3)), so no vertex buffer and no attribute exists:
// the default vertex array draws it.
constexpr const char* kCanvasVertexShader =
    "#version 300 es\n"
    "void main() {\n"
    "    vec2 p = vec2(float((gl_VertexID & 1) << 2) - 1.0,\n"
    "                  float((gl_VertexID & 2) << 1) - 1.0);\n"
    "    gl_Position = vec4(p, 0.0, 1.0);\n"
    "}\n";

// THE TEXEL IS PLACED, NEVER FILTERED: texelFetch at the fragment's own
// integer pixel, the row flipped (cairo's row 0 is the top, GL's window row 0
// the bottom; u_height is the texture's height), and the cairo bytes B,G,R,A
// — uploaded as GL_RGBA, so the texel reads (B,G,R,A) — swizzled to R,G,B
// with alpha written 1 — the channel swap, in the shader. The sampler is highp so the fetched value carries the 8-bit
// UNORM texel exactly, and k/255 written to an RGBA8 framebuffer converts
// back to k.
// AN ALPHA-0 TEXEL IS DISCARDED (2026-10-13, the canvas sink's transparency
// invariant, canvas_sink.h): the backbuffer's canvas paint area is cleared
// to 0 (no CPU pass writes inside it), so the canvas the list drew under it
// shows there — on a list's frame the triangle is not drawn there at all, the
// scissor keeping it outside the clip (draw_texture). Every other texel is
// placed as above, its alpha written 1 — the texture's draw is unblended
// (present_frame's THE TEXTURE'S DRAW).
constexpr const char* kCanvasFragmentShader =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "uniform highp sampler2D u_tex;\n"
    "uniform int u_height;\n"
    "out vec4 o_color;\n"
    "void main() {\n"
    "    ivec2 p = ivec2(int(gl_FragCoord.x), u_height - 1 - int(gl_FragCoord.y));\n"
    "    vec4 t = texelFetch(u_tex, p, 0);\n"
    "    if (t.a == 0.0) discard;\n"
    "    o_color = vec4(t.bgr, 1.0);\n"
    "}\n";

// THE CANVAS LIST'S PROGRAM (2026-10-13; the records at GuiCanvasPrimitive,
// canvas_sink.h; the draw at present_frame). ONE INSTANCE A RECORD, in list
// order, one instanced draw of a four-vertex strip: the instance's rect, in
// surface px with row 0 the top, is the quad (its corners from gl_VertexID),
// and the fragment shader takes the record's integer rule at the fragment's own
// pixel — the column int(gl_FragCoord.x), the row H − 1 − int(gl_FragCoord.y)
// (u_height the surface's height, H) — every comparison in highp int, and a
// record marked under the trim's scrim then mixes its output toward the
// scrim's color (THE SCRIM, at the literal's end: the scrim is a switch of
// the first pass, no record of its own; architect 2026-12-03). A pixel
// outside the instance's rect is discarded (the quad's float edges never
// decide coverage); a RECT (kind 0) writes its word; THE TINT (kind 2,
// architect 2026-11-12, the sweep highlight; its real edges architect
// 2026-11-14, the canvas's lines at their exact places) writes its
// word premultiplied by its alpha a with alpha a, (word · a, a), so the
// blend glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA) lays G · (1 − a) +
// word · a on the pixel beneath, G — whatever the earlier records drew
// there, the plate's ink included — rounded once to a byte, the
// canvas's second blend and byte space like the first (the framebuffer is
// plain RGBA, never sRGB). THE TINT'S ALPHA IS ITS PERCENT TIMES THE
// PIXEL'S EXACT COVERAGE: the record's rect is the cells its real rect
// touches and the fourth instance attribute's floats are that real rect's
// edges e = {x0, y0, x1, y1} in device px from the rect's corner
// (GuiCanvasSink::blended_rect, canvas_sink.cpp), and at the pixel (px,
// py), every operation one highp float operation in this order,
//     lx = float(px − rect.x), ly = float(py − rect.y)          (exact)
//     cx = clamp(min(lx + 1, e.z) − max(lx, e.x), 0, 1)
//     cy = clamp(min(ly + 1, e.w) − max(ly, e.y), 0, 1)
//     a  = (float(word2) / 100) · (cx · cy)
// — cx and cy the lengths of the pixel's column and row inside the edges,
// their product the area. WHOLE EDGES GIVE cx = cy = 1 EXACTLY on every
// pixel of the rect, so a tint on whole cells is word2 / 100 itself on
// every one of them, and at 100 percent the word lands as an opaque rect's
// does (src · 1 + dst · 0); THE PLATE (kind 1) is
// THE WAVEFORM'S ANTIALIASING (architect 2026-10-30;
// the rule at render_waveform_columns' head, render.h; the grow
// 2026-10-31, render.h's THE GROW, the 4x grid at render.h's kWaveformSubcells; THE BARS ANCHORED TO THE AUDIO AND
// DRAWN STRETCHED at their pitch, architect 2026-11-14, render.h's THE
// PLATE'S BARS; THE FADE BAND'S TWO PICTURES MIXED, architect 2026-11-15,
// the blend arm below), an
// INTEGER ALGORITHM over the bounds texture
// (an isampler2D over GL_RG16I: row `period` holds, per BAR of the
// record's row, its two QUARTER-ROW tips {top, bot}; the texel layout's one
// statement is upload_list's) at the plate's row y (the pixel's row less
// `origin`), in SUBROWS (quarter rows, kWaveformSubcells per row) and
// SCREEN SUBCOLUMNS (four per device px, the pixel's own 4 x 4 subcells its
// coverage; only a bar's place among them is float), THE GROW A CONSTANT OF
// THE SOURCE — GROW, the grow drawn (render.h's THE GROW: the program's
// constant at density 2.0, drawn following the display's density) in
// quarters of a device px, one subcell each, 0 .. 8
// (kWaveformGrowMaxQuarters; the seat is render.h's
// waveform_grow_quarters, the list carries it as
// GuiCanvasDrawList::plate_grow):
//   * THE SPECIALIZATION RULE (2026-10-31): the grow is baked into
//     the shader's text as `#define GROW <r>` (list_fragment_source: the
//     literal's one substitution point) and THE PROGRAM IS REBUILT WHEN THE
//     GROW DRAWN CHANGES — ensure_programs builds it at the construction
//     grow (kWaveformGrowQuartersAtDesignDensity, four quarters),
//     present_frame compares the list's plate_grow with the grow the
//     standing program was compiled for and rebuilds before the draw
//     (build_list_program), tens of ms, no frame-to-frame cost: the grow
//     drawn is seated once per process, so the rebuild happens ONLY at a
//     launch whose GROW DRAWN differs from the construction grow (not every
//     density other than 2.0: at 1.75 the tie draws four quarters, and
//     nothing is rebuilt), once, AT THE FIRST DRAW OF A LIST HOLDING ANY
//     RECORD, not the first plate's: the sink stamps the grow on every list,
//     plate or none (GuiCanvasSink's constructor), the ground is the list's
//     first record (render_canvas, build_canvas_list's no-plate arm too) and
//     upload_list counts it in list_records_ even where it folds it into the
//     clear, so at such a launch the rebuild comes at its first frame, the
//     open's held frame with no audio (main.cpp's startup load; the blank
//     page itself where no project opens), before any plate. WHY: every
//     loop bound below is then a constant expression (GROW, 4,
//     NO = 4 + 2 · GROW, NU, NF), every disc condition a
//     comparison of constants and every array index a loop variable, so
//     after unrolling no array is indexed by a runtime value and the masks
//     are registers. A BAR IS A SCALAR FOR THE SAME REASON (architect
//     2026-11-14): which bar a subcolumn reads is a runtime value —
//     it follows the draw transform — so a bar is an ivec2 fetched at a
//     runtime TEXTURE coordinate into a scalar, never an element of a local
//     array. The same algorithm with the grow as a uniform (runtime bounds,
//     a while that walked g(j), a continue guard over arrays of wide words)
//     spills the masks to scratch memory: measured ~300 ms of GPU time a
//     plate frame on the tablet (2026-10-31, on the 8x grid; the grid's own
//     measurements at kWaveformSubcells, render.h).
//   * THE WINDOW is ONE WORD of 32 bits, a uint: bit b the subrow 4y −
//     PIX0 + b, the pixel's own subrows 4y .. 4y + 3 bits 14 .. 17 (PIX0 =
//     14). Every mask is honest where every bit it was computed from is:
//     the base masks on all 32 bits (range_bits clips a run to the word),
//     the dilated ones (grown by up to GROW) on bits GROW .. 31 − GROW — at
//     the grow's top, 8, bits 8 .. 23, which hold the pixel's four with
//     six to spare. THE WINDOW HOLDS THE GROW'S 2 PX ALONE (nothing erodes:
//     the plate draws no outline, so no read reaches past the grow; 4 + 2 ·
//     8 = 20 <= 32, one word at every grow drawn; the static_asserts
//     after the source). The shifts are by one (grow1), every grow a count
//     of them. The argument reads nothing of where a base came from: a base
//     is a union of runs range_bits clipped to the word, whichever bars and
//     weights gave the runs.
//   * THE BARS AND A SUBCOLUMN'S BRACKETS (architect 2026-11-14;
//     render.h's THE PLATE'S BARS owns the geometry): the record's rect is
//     the band's DEVICE-PX rect and its row holds BARS — the first n =
//     v_bars.z texels, bar j's centre X_j = x0 + j · p device px from the
//     rect's left edge (THE DRAW TRANSFORM: x0 = v_bars.x, the first bar's
//     centre, and p = v_bars.y, the pitch, the fourth instance attribute's
//     floats). THE ROW'S WEIGHT is that attribute's fourth float, v_bars.w
//     (architect 2026-11-14; render.h's THE FADE BAND), AND IT PICKS
//     THE ARM. Exactly 1 is A UNIFORM ROW, drawn by THE UNIFORM ARM: this
//     paragraph and every one below through THE COST are that arm's, each
//     claim said of a uniform row, WHOSE BARS STAND A PX OR MORE APART
//     (architect 2026-11-14): the switch width is a fixed 2 px, so a
//     rung's own pitch p is 1 or more — up to 2, and past it under the
//     ladder's floor (render.h's waveform_bar_frames) — no MAIN row, the row
//     this arm draws, is under a px, and the arm's bounds are proved for p >=
//     1 alone (the static_assert after the source). Under 1 the plate stands in
//     the fade band and THE BLEND ARM draws it (its paragraph after THE
//     COST), its FINE row, under a px down to 1/2, by rung_px.
//     THE PICTURE IS MADE IN SCREEN SUBCOLUMNS: s = 4i +
//     m of the pixel i = px − rect.x (m = 0 .. 3; a neighbor's s is
//     negative or past the rect at the plate's sides), its centre xs = (s +
//     0.5) / 4 px. ITS PLACE AMONG THE BARS is u = (xs − x0) / p,
//     EVALUATED IN HIGHP FLOAT AS ((float(s) + 0.5) * 0.25 − x0) / p —
//     the centre's product exact, then ONE subtraction and ONE divide by
//     the row's pitch, each rounded once (bar_u, the one expression every
//     site calls; architect 2026-11-15: the per-pixel divide,
//     "I agree to both your points there"; the two terms are never scaled
//     apart and u is never stepped by addition) — with j0 = floor(u) and
//     f = u − j0 in [0, 1] (that subtraction is exact but where −1 < u <
//     0, left of the first bar's centre, where it is rounded once and a u a
//     hair under zero gives 1): THE BRACKETS are bars j0 and j0 + 1, the two whose
//     centres stand either side of the subcolumn's. A
//     BAR EXISTS iff 0 <= j < n; bar_at answers the zero pair for a bar
//     outside the row — an existing bar always has bot > top (the never-fade
//     floor), so zero is "absent" by the test bot > top — and clamps its
//     coordinate, so no
//     texel outside [0, n) is ever fetched (the row's allocation is a
//     capacity, upload_list). Left of bar 0 nothing exists; past the song's
//     end the bars exist and are silent (the producer's floor bars), and the
//     row ends at the last bar the transform can ask at any grow.
//     NO SITE NEEDS ANOTHER'S u TO THE ULP, AND THE ROW'S TWO ENDS NEED NO
//     GUARD BAR — ONE PROPERTY: the base below is continuous across a bar's
//     centre. As f reaches 0 or 1 the contour is that bar's own tips and its
//     core covers, whichever of the two brackets it is called, so a u that
//     floors one bar off (a float rounding at a whole u) names the same
//     base. At the row's first or last bar the bracket it then asks beyond
//     the row is absent, and against an absent farther bracket the nearer
//     bar stands flat — the same tips. Between sites (the support's bars,
//     the pixel's own subcolumns, the walk) a floor that differed would
//     cost only a certificate: a lower bracket outside {jF, jF + 1}
//     certifies nothing, and the walk's pair, seeded at jA, serves such a
//     subcolumn through its right bar (f at 1, the left's weight nothing)
//     and rolls onto the true brackets at its next step.
//   * THE BASE of a subcolumn (base_bits; a and b its
//     brackets j0 and j0 + 1, T and B a bar's top and bottom tips): THE
//     CONTOUR UNION THE CORES.
//     THE CONTOUR joins the two bars' centres. THE NEARER bracket is a where
//     f < 0.5, else b (a tie, f == 0.5, is b's). The nearer absent: no
//     contour. The nearer existing and the farther absent: the nearer's own
//     subrows [T, B − 1], flat. Both existing: the top Tc = (1 − f) · T_a +
//     f · T_b, the bottom Bc likewise, and subrow k is in it iff Tc <= k +
//     0.5 <= Bc. f IS QUANTIZED ONCE, fq = floor(f · 256 + 0.5) in [0, 256],
//     and everything vertical is integer: t256 = (256 − fq) · T_a + fq ·
//     T_b, b256 likewise, k in the contour iff t256 <= 256k + 128 <= b256,
//     i.e. (t256 + 127) / 256 <= k <= (b256 − 128) / 256 — both operands
//     non-negative (T >= 0, B >= 1 for an existing bar), so / is floor. The
//     flat case is the same sums over the nearer bar twice, 256 T and 256 B:
//     T <= k <= B − 1. THE CONTOUR OF TWO EXISTING BARS IS NEVER EMPTY AND
//     LIES BETWEEN THEM (the fast paths' two facts): t256 and b256 are
//     convex sums, so its first subrow is at least min(T_a, T_b) and at most
//     max(T_a, T_b), its last at least min(B_a, B_b) − 1 and at most
//     max(B_a, B_b) − 1; and b256 − t256 >= 256 (each bar has B − T >= 1)
//     leaves a subrow between them.
//     THE CORE is a bar's own full-height line, ONE DEVICE PX wide and
//     centred on the bar's centre (architect 2026-11-14): a bracket
//     that exists covers the subcolumn iff −0.5 <= xs − X_j < 0.5,
//     half-open — a iff f · p < 0.5, b iff (1 − f) · p <= 0.5, on the
//     unquantized f, in float — and a covering bar gives its own subrows
//     [T, B − 1]. BOTH brackets' cores join where both cover — a gap under
//     a px, which a uniform row never has and the fade band's fine row does
//     (rung_px, the blend arm) — and at any pitch over 1/2 px no third bar's
//     core reaches a subcolumn. So a lone spike stands
//     flat-topped at its own height under its core at every pitch and
//     offset: the contour, which is sampled at the subcolumns' centres and
//     never at the bar's, cannot shave it.
//     AT p = 1 ON A WHOLE OFFSET (x0 ≡ 1/2 mod 1, a landing on a whole
//     level: every bar exactly on a pixel) THE BASES ARE ONE BAR A PIXEL'S,
//     BIT FOR BIT — the own bar whole in its pixel's four subcolumns and the
//     contour to the nearer neighbor in eighths, own : neighbor 5:3, 7:1,
//     7:1, 5:3, subrow k in it iff (t8 + 3) / 8 <= k <= (b8 − 4) / 8, the
//     one-bar-a-pixel silhouette, so a landing keeps that picture's
//     bytes. xs − x0 is then a multiple of 1/8, exact in float, THE PITCH
//     IS EXACTLY 1 and the divide returns its operand, so u is that
//     difference itself:
//     f = 5/8, 7/8, 1/8, 3/8 for m = 0 .. 3 and fq = 160, 224, 32, 96. The
//     nearer bracket is the pixel's own bar (b for m = 0, 1; a for m = 2,
//     3), and its core alone covers ((1 − f) · p = 3/8, 1/8 <= 1/2 and f · p
//     = 1/8, 3/8 < 1/2, the farther's product 5/8 or 7/8). With t8 the
//     eighths' sum, t256 = 32 · t8: (32 t8 + 127) / 256 and (t8 + 3) / 8 =
//     (32 t8 + 96) / 256 step at the same t8 (32 t8 mod 256 is a multiple of
//     32, and none lies in 129 .. 159), and (32 b8 − 128) / 256 is (b8 − 4)
//     / 8 outright; an absent neighbor is the own bar flat in both rules,
//     an absent own bar nothing in both.
//     The bases live in ONE ARRAY SIZED TO THE REACH, `bases`, over 4i −
//     GROW .. 4i + 3 + GROW (NO = 4 + 2 · GROW words, subcolumn 4i − GROW +
//     t at index t); every word is written before the dilation, and a
//     dilation's reads stay inside.
//   * THE DILATION (the disc of radius GROW subcells, dilate):
//     at a subcolumn, the union over dx in [−GROW, GROW] of the base at s +
//     dx grown vertically by g(|dx|) = floor(sqrt(GROW² − dx²)) rows (the
//     disc's column at dx; g nonincreasing in |dx|, g(0) = GROW, g(GROW) = 0
//     for GROW >= 1). TAKEN AS A HORNER SCHEME, exact and O(GROW) shifts:
//     with H_j the union of the two bases at s − j and s + j, the expansion
//     is ∪_j grow_{g(j)}(H_j), since grow_a ∘ grow_b = grow_{a+b} for the
//     vertical interval and grow distributes over ∪, and the scheme joins
//     each H_j once and grows the accumulator once per row: INDEXED BY THE
//     LEVEL v from GROW down to 0, at each level the H_j with g(j) = v
//     (v² + j² <= GROW² < (v + 1)² + j², both constants once unrolled) join,
//     then the accumulator grows by one for v > 0 — H_j is joined after
//     GROW − g(j) grows and grown g(j) times after, the j-walk's own order
//     (A_j = grow_{g(j−1) − g(j)}(A_{j−1}) ∪ H_j) with its g(j) never
//     computed. At GROW 2 the scheme is grow2(c) | grow1(l1 |
//     r1) | l2 | r2. Each bar's dilation is
//     taken at the pixel's four subcolumns alone and folded into the count
//     at once, never kept.
//   * THE COVERAGE per pixel, in sixteenths (pop16 over the four
//     subcolumns' pixel nibbles packed into one 16-bit word — bitCount is
//     GLSL ES 3.10's, not 3.00's): count = |grown bars ∩ pixel|, cov =
//     count / 16.
//   * THE COMPOSITE, THE INK AT ITS COVERAGE, source-over in byte space:
//     the fragment writes the PREMULTIPLIED source ink · cov with alpha cov,
//     and the blend glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA)
//     (present_frame) lays it on the pixel beneath, G: G · (1 − cov) + ink ·
//     cov, rounded once to a byte. Where a bar covers whole (cov = 1) the
//     factor is exactly 1 and the ink's word lands exactly; where nothing
//     covers (count = 0) the fragment discards and the plate stays
//     transparent there. ONE FAMILY OF BARS AND ONE INK: this program draws
//     a plate WITH NO INNER BAR — the dark picture, and the magnification's
//     spring at a share of 0 or under (render.h's mix_magnified_rows) — and
//     no other; a plate with an inner, Magnify lit and the spring over 0, is
//     the core program's (THE TWO PROGRAMS, kListCoreFragmentShader's head,
//     below; render.h's THE VISUAL MAGNIFICATION owns the picture). The
//     ink is the plate's full ink, no dim and no shade (architect
//     2026-12-02, of a dim by the leveler's gain, "It just doesn't really
//     work").
//   * THE EXACT FAST PATHS (2026-10-31: smooth coarse zoom and pan
//     outranks everything but the picture's bytes, which these paths leave untouched — each is a SUFFICIENT
//     certificate, a provable subset of the rule above, every pixel's word
//     the rule's byte for byte at every grow, pitch and offset; the
//     certificates architect 2026-11-14: a bar stands in a
//     pixel's subcolumns only where its core or the contour puts it, so
//     neither lemma leans on "the own bar").
//     THE SUPPORT'S BARS: the dilation at the pixel's four subcolumns reads
//     the bases of 4i − GROW .. 4i + 3 + GROW, NO of them, and each base
//     its two brackets, so every bar the pixel's word depends on lies in jA
//     .. jB — jA the first subcolumn's j0, jB the last's j0 + 1 (u grows
//     with s: bar_u's subtraction and its divide by a positive pitch each
//     keep the order). THEY ARE AT MOST NU = (NO − 1) / 4 + 3
//     (architect 2026-11-14): the support's centres span (NO − 1) /
//     4 px, so at a px or more a bar the last u exceeds the first by (NO −
//     1) / (4p) <= (NO − 1) / 4, the floors of two numbers d apart differ
//     by at most floor(d) + 1, so with both lower brackets and the last
//     one's upper bracket the support's bars are at most floor((NO − 1) /
//     4) + 3; NO − 1 = 3 + 2 · GROW is odd, so (NO − 1) / 4 is a quarter or
//     three quarters off a whole number — a quarter bar of slack, far past
//     any float's rounding of the subtraction and the divide. ONE
//     BRANCH-FREE LOOP FETCHES THEM, bar min(jA + d, jB) for d < NU, into
//     scalars — a repeat of jB changes no hull — and keeps the three from
//     jF, the pixel's first subcolumn's j0, for the hold lemma (own0 ..
//     own2; one the loop does not reach stays the zero texel, absent), and
//     its first two, jA and jA + 1 (NU >= 3 at every grow), for the road's
//     walk.
//     THE REACH LEMMA: every base lies within the hull of its two brackets
//     (THE BASE: the contour between them, a core within its own bar), a
//     dilation grows it by at most GROW subrows and the window only ever
//     drops bits, so where the pixel's subrows lie more than GROW subrows
//     outside the hull of the existing bars of jA .. jB (reach false; the
//     hull empty, so reach false, where none exists) no dilated bit is at
//     the pixel, so count = 0.
//     THE HOLD LEMMA: a bar HOLDS the pixel where it exists and its subrows
//     grown by GROW contain the pixel's four, T − GROW <= 4y and 4y + 3 <=
//     B − 1 + GROW (holds). One of the pixel's own subcolumns is CERTAINLY
//     FULL — its four pixel bits set after the dilation, whose dx = 0
//     column stands g(0) = GROW rows over the subcolumn's own base — where
//     (i) both its brackets hold: the contour is a non-empty run from at
//     most max(T) to at least min(B) − 1 (THE BASE's two facts), so its
//     grow contains the pixel's four; or (ii) a bracket that holds is the
//     nearer with the farther absent: the contour is that bar, flat; or
//     (iii) a bracket that holds covers the subcolumn with its core: the
//     base contains the bar (sub_full). THE PIXEL IS FULL where all four of
//     its subcolumns are. Their brackets are among the three
//     bars from jF: the four subcolumns span 3/4 px, 3 / (4p) <= 3/4 of a
//     bar, so j0 steps once at most, a quarter bar clear of any rounding
//     (the certificates still refuse a lower bracket outside {jF, jF + 1}:
//     it certifies nothing and takes the road). At p = 1 on a whole
//     offset the own bar's core covers all four subcolumns and its neighbor
//     is each one's other bracket, so the sub_full checks certify the pixel
//     exactly where the own bar holds it; beyond the own bar's vertical
//     reach, neighboring contours or their dilated bases can still fill a
//     pixel, and the certificates leave that pixel to the road. In the
//     arm's order:
//     (a) DISCARD where the bars do not reach: count = 0.
//     (b) THE OPAQUE INTERSECTION (architect 2026-11-14), BY THE
//     OWN BARS ALONE, before any own subcolumn is placed: where all three
//     bars from jF hold the pixel, the ink's word. Every own subcolumn's two
//     brackets are among those three bars, so where all three hold, both
//     brackets of each subcolumn hold and the pixel is full by (i) — the
//     word is (c)'s. A slot the support's loop did not write is the zero
//     texel, absent: it fails the test, never passes it. The interior of a
//     solid passage ends here; a pixel it does not catch goes on to (c).
//     (c) THE FULL PIXEL, the ink opaque: all four own subcolumns full (the
//     certificates, past the discard alone — a bar that holds the pixel is
//     in the hull, so a pixel the bars do not reach is never full), cov = 1
//     with no base or dilation computed. (A pixel the rule fills another
//     way — a steep contour between two bars that do not both hold it, a
//     neighbor subcolumn's disc — takes the road to the same word: the
//     certificates are sufficient, not complete.)
//     (d) THE ROAD past them: the bases, the dilation, the count and the
//     composite. The word written opaque by (b) and (c) is the composite's
//     own result at cov = 1 (x · 1.0 = x in IEEE). The road is the code past
//     the certificates' returns, no constant of the source: the
//     specialization rule holds inside it.
//   THE COST, a fragment of a uniform row, by where it ends (architect
//   2026-11-14; a place is one bar_u, its one divide,
//   2026-11-15): AT THE DISCARD OR THE OPAQUE
//   INTERSECTION, the support's bars — NU fetches in the one branch-free
//   loop, the hull, the three own bars and the walk's two seeds out of it —
//   and 3 places (jA, jB and jF); AT AN OPAQUE WORD BY THE CERTIFICATES, the
//   four own subcolumns' places beside, 7 in all, and the gated sub_fulls;
//   ON THE ROAD, past the fast paths, the walk's NO places beside the 7, in
//   ONE WALK OF THE SUPPORT'S NO SUBCOLUMNS, its brackets A ROLLING PAIR of
//   scalars — between
//   two subcolumns u moves 1 / (4p) <= 1/4 of a bar, so j0 keeps or steps
//   by one, and on a step the right bar becomes the left and one bar is
//   fetched: THE PAIR STARTS FROM THE SUPPORT'S LOOP, its first two bars
//   kept in the pair's own scalars (jA and jA + 1, the first subcolumn's
//   brackets), so the walk fetches one bar a step and nothing else — NU
//   fetches a fragment, and on the road the steps of j0 across the support
//   more, floor((NO − 1) / (4p)) or one over it — then the dilation. No
//   erosion. At GROW 4 (NO 12): 3, 7 and
//   19 places, NU 5.
//   Whether a plate frame holds the beat — the device's refreshes of the
//   working panel, three (the safe beat), 33.3 ms on the 90 Hz panel (g_frame_beat,
//   platform_android.cpp, its measurements there) — on the tablet is measured there
//   (SurfaceFlinger's timestats), not argued here. The
//   window and the level-indexed dilation schemes are modeled bit for bit
//   in Python against the forward model
//   (the grow model's mask / morph / down at SS = 4) at every
//   grow 0 .. 8 (2026-10-31); the fast paths, each
//   a subset of the rule, change no result.
//   * THE BLEND ARM (architect 2026-11-15: THE TWO-PICTURE BLEND,
//     "Agree to all."; its band the whole doubling, render.h's THE FADE BAND
//     owning the band, the weight and the rows). A plate record of weight w <
//     1 carries TWO ROWS, each a rung's own uniform row as the producer gave
//     it: THE MAIN ROW, texture row v_param.y, its floats {x0_A, P, N, w}
//     in v_bars — rung B's, P in (1, 2) — and THE FINE ROW, texture row
//     v_param.w (the texture's next row, upload_list), its floats {x0_C,
//     p_C, n_C, 0} in v_fine, the fifth instance attribute — rung b = B /
//     2's own geometry, p_C = P / 2 in (1/2, 1), each float its own
//     double's rounding (x0_C never derived from x0_A in floats).
//     THE UNIFORM PICTURE OF A ROW AT ANY PITCH OVER 1/2 PX is rung_px: per
//     pixel a premultiplied color and alpha, vec4(0.0) where nothing covers
//     — THE UNIFORM ARM'S RULE AND TEXT above, statement for statement,
//     with these differences alone:
//       1. THE SUPPORT'S BOUND IS THE ROW'S OWN (architect 2026-12-09):
//          NU, the uniform arm's, for THE MAIN ROW, and NF = GROW + 4 (NO /
//          2 + 2) for THE FINE ROW — rung_px's main_row picks: the loop's
//          bound is NF, a constant, and the main row's scan stops at NU.
//          THE FINE ROW'S: the NO subcolumn centres span (NO − 1) / 4 px,
//          under (NO − 1) / 2 = GROW + 1.5 bars at p > 1/2, so the last
//          lower bracket is at most jA + GROW + 2 and jB at most jA + GROW +
//          3 — GROW + 4 bars, half a bar clear of any rounding (at GROW 4,
//          NF = 8). THE MAIN ROW STANDS A PX OR MORE A BAR ON EVERY ROAD:
//          it is a rung of waveform_bar_frames, whose switch width of 2 px
//          (kWaveformSwitchPx, the first static_assert after the source)
//          puts its pitch at 1 or more, and in the band over the fade's
//          start F >= 1 (kWaveformFadeHundredths, the second) — at rest the
//          plate's bar_pitch, b / q at b = waveform_bar_frames(q); under
//          THE MAP'S BLEND each piece's record carries its own rung's pitch
//          at the piece's own step q / r, b · r / q (render_blended_plate,
//          waveform_cache.cpp; GuiCanvasSink::plate), so a row a run of
//          pieces shares is read by each record at that record's own pitch,
//          and THE LEAST OF THEM, which such a row takes, is the CPU's band
//          rule alone (upload_list's THE ROW'S PITCH), no transform's —
//          each a px or more to its float's rounding. So NU's proof holds
//          of the main row word for word (jB − jA <= NU − 1, a quarter bar
//          clear of any rounding), its NU iterations visit every bar of jA
//          .. jB, and the NF − NU iterations the fine bound would add fetch
//          jB again: a repeat that changes no hull, no own slot and no seed
//          (each assignment the same on the same bar; the seeds d = 0 and 1,
//          NU >= 3) — the main row's picture is the NF scan's, byte for
//          byte, at every grow (at GROW 4, NU = 5 against NF = 8).
//       2. FOUR OWN BARS, own0 .. own3, bars jF .. jF + 3 where the support
//          holds them: the pixel's four subcolumns span 3 / (4p) < 1.5
//          bars, so a subcolumn's lower bracket is jF + e, e in {0, 1, 2};
//          another certifies nothing. THE MAIN ROW READS THREE: at p >= 1
//          they span 3 / (4p) <= 3/4 of a bar, so e and eL are 0 or 1 (THE
//          HOLD LEMMA's bound) and own3 is never read; it is written where
//          the NF scan writes it (jF + 3 inside jA .. jB, which the NU
//          iterations visit whole), one text for both rows.
//       3. THE OPAQUE INTERSECTION tests exactly the bars the own
//          subcolumns' brackets use: with eL = floor(bar_u(4i + 3)) − jF (0,
//          1 or 2; u grows with s), the bars jF .. jF + eL + 1 — own0 and
//          own1 always, own2 iff eL >= 1, own3 iff eL == 2 — all inside the
//          support (jF + eL + 1 <= jB), so each tested slot was written.
//          Exact as the uniform arm's is (both brackets of every own
//          subcolumn hold, so it is full by (i)); a slot not tested is not
//          required. At p >= 1, eL <= 1 and the test is the uniform arm's or
//          weaker — the same words either way, the certificates behind it
//          giving them.
//       4. THE WALK is the uniform arm's rolling pair unchanged: between two
//          subcolumns u moves 1 / (4p) < 1/2 bar, so the bracket keeps or
//          steps one bar, never two.
//       5. A discard returns vec4(0.0) and a word written and returned is
//          returned; `bases` stays the global, the two calls run one after
//          the other, and each writes every slot it reads.
//     THE RULE HOLDS AT EVERY PITCH OVER 1/2 PX: no bar's core reaches past
//     its neighbor's centre while p > 1/2, so no third core joins a
//     subcolumn's base (THE BASE's core paragraph), and the reach, hold and
//     base lemmas above are each a statement about one subcolumn and its two
//     brackets.
//     THE PIXEL, every operation a highp float's, in this form:
//       A = rung_px(the main row), C = rung_px(the fine row);
//       nothing where A.a == 0 and C.a == 0 (the discard: a picture that
//       covers the pixel has alpha over 0, the rule discarding at a zero
//       count); else o_color = A + (C − A) · w;
//     then the GL blend, source-over, as for a uniform row. THE FORM IS THE
//     RULE'S TEXT, not mix() and not (1 − w) · A + w · C: where A == C (the
//     solid interior, both the same opaque word) it is A exactly, and at w
//     == 0 it is A exactly. Premultiplied, so over the pixel beneath, G, the
//     result is (1 − w) · (A over G) + w · (C over G) — the mix of the two
//     finished pictures — rounded once to a byte. NO TIP IS MIXED AND NO BAR
//     IS MOVED: each rung's bars stand at their own centres with their own
//     tips, the finer level at its true heights under the coarser at 1 − w.
//     AT THE TWO ENDS OF THE BAND: toward its start w → 0 and the pixel is
//     A, the landing's own function of rung B's row at a pitch toward 1;
//     toward the switch w → 1 and it is C, the uniform picture of rung b at
//     a pitch toward 1 from below — and past the switch rung b is the main
//     rung, drawn by the uniform arm at a pitch from 1 above: THE SAME
//     FUNCTION OF THE SAME ROW, the pitch passing through 1, so the picture
//     is continuous in the zoom at both ends, no second pop.
//     THE COST: two uniform evaluations a fragment, each its row's support
//     fetched first, before any return — picture A's NU fetches, the
//     uniform arm's, picture C's NF (5 and 8 at GROW 4: 13 a fragment,
//     the empty and the solid alike; item 1) — then on an edge pixel each
//     picture's walk and dilation; the solid interior and the empty rows
//     end at the fast paths in both pictures. With the fade's
//     start at 1 device px (kWaveformFadeHundredths, render.h) the blend arm
//     draws every zoom between two whole levels, the uniform arm the
//     landings alone. Whether the band's frames hold the beat
//     (g_frame_beat, platform_android.cpp) on the tablet is measured
//     there, by timestats' post2acquire (docs/engineering/android_notes.md
//     §18: under his pen on 2026-12-02, at the 22.2 ms beat of two
//     refreshes, the lamp dark — the one family of bars this program draws —
//     15.2 and 14.4 ms a frame mean, 98.8 % and more of frames on their
//     stamp, both pictures then scanning NF).
//   * WHAT IS PROMISED (architect 2026-11-15: the per-pixel divide with
//     the blend's shader work, "I agree to both your points there").
//     NOTHING OF THE TRUTH IS SPENT IN THIS SHADER: every
//     subcolumn is placed by the quotient, one divide by its row's pitch,
//     and every decision after it (a floor, the nearer, a core, a quantum
//     step) is the rule's own. A WHOLE LEVEL AT A WHOLE OFFSET — p = 1 on a
//     whole offset: a whole level whose viewport rests at lattice origin 0
//     (render.h's DETERMINISM HAS ONE SEAT) — IS THE ONE-BAR-A-PIXEL
//     PICTURE BYTE FOR BYTE, the whole plate: the pitch is exactly 1 and
//     every u is the difference itself (THE BASE's landing paragraph).
//     EVERYWHERE THE PICTURE IS THIS ARITHMETIC AS WRITTEN, a function of
//     the viewport alone — no time, no state, the same bytes for the same
//     viewport. What a driver's compiler makes of a divide is the driver's:
//     ES 3.00 has no `precise`, and a divide taken as a reciprocal and a
//     multiply may move a decision that sits on its boundary, a quarter px
//     of one edge. THE FAST PATHS AND THE BOUNDS SPEND NOTHING: each gives
//     the full rule's bytes — every support subcolumn's base, the dilation,
//     the count — at every pixel, ties, row ends and absent bars included.
//     EACH PLACE IS TAKEN WHERE IT IS NEEDED: the staged reuse of the
//     support's brackets — each subcolumn located once, six held at
//     constant indices and finished only where its f is wanted — measured
//     SLOWER on the tablet's compiler (the lit fade pan 10.2 ms against
//     9.3 ms a frame, post-to-acquire, 2026-11-14), so each bracket is
//     located where it is needed.
// A word is cairo's 0xAARRGGBB with A = 255, written as (R, G, B, 1) at
// k / 255 per channel for every record but the plate's fringe and the tint,
// which the RGBA8 framebuffer stores as k — the texture triangle's own
// channel order. Primitives write in instance order (GL's primitive order
// within a draw), so a later record overwrites an earlier one, or blends
// over it (the plate's fringe, the tint), the paint order; under the blend
// a word written at alpha 1 lands exactly (src · 1 + dst · 0).
constexpr const char* kListVertexShader =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "layout(location = 0) in ivec4 a_rect;\n"
    "layout(location = 1) in ivec4 a_param;\n"
    "layout(location = 2) in uvec2 a_words;\n"
    "layout(location = 3) in vec4 a_bars;\n"
    "layout(location = 4) in vec4 a_fine;\n"
    "uniform vec2 u_size;\n"
    "flat out ivec4 v_rect;\n"
    "flat out ivec4 v_param;\n"
    "flat out uvec2 v_words;\n"
    "flat out vec4 v_bars;\n"
    "flat out vec4 v_fine;\n"
    "flat out int v_scrim;\n"
    "void main() {\n"
    "    int x = a_rect.x + (((gl_VertexID & 1) != 0) ? a_rect.z : 0);\n"
    "    int y = a_rect.y + (((gl_VertexID & 2) != 0) ? a_rect.w : 0);\n"
    "    gl_Position = vec4(float(x) / u_size.x * 2.0 - 1.0,\n"
    "                       1.0 - float(y) / u_size.y * 2.0, 0.0, 1.0);\n"
    "    v_rect  = a_rect;\n"
    // THE KIND AND THE SCRIM'S FLAG (CanvasInstance's param[0]): the kind in
    // the low byte, the record's `under_scrim` the bit above it, split here
    // once a vertex so the fragment's kind tests read the kind as they always
    // did and the scrim's switch reads one flat flag (kListFragmentShader's
    // THE SCRIM).
    "    v_param = ivec4(a_param.x & 255, a_param.y, a_param.z, a_param.w);\n"
    "    v_scrim = (a_param.x >> 8) & 1;\n"
    "    v_words = a_words;\n"
    "    v_bars  = a_bars;\n"
    "    v_fine  = a_fine;\n"
    "}\n";

constexpr const char* kListFragmentShader =
    "#version 300 es\n"
    // THE ONE SUBSTITUTION POINT (list_fragment_source): the grow's digits
    // land here, so GROW is a preprocessor constant of the whole source.
    "#define GROW @GROW@\n"
    // THE UNROLL HINT: where the driver knows GL_EXT_control_flow_attributes
    // (the macro is predefined iff it does) every loop below carries
    // [[unroll]]; elsewhere UNROLL is empty and the text is plain ES 3.00.
    // The loops' bounds are constants either way (the specialization rule).
    "#ifdef GL_EXT_control_flow_attributes\n"
    "#extension GL_EXT_control_flow_attributes : enable\n"
    "#define UNROLL [[unroll]]\n"
    "#else\n"
    "#define UNROLL\n"
    "#endif\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "uniform highp isampler2D u_columns;\n"
    "uniform int u_height;\n"
    "flat in ivec4 v_rect;\n"
    "flat in ivec4 v_param;\n"
    "flat in uvec2 v_words;\n"
    "flat in vec4 v_bars;\n"
    "flat in vec4 v_fine;\n"
    "out vec4 o_color;\n"
    "vec3 word_rgb(uint w) {\n"
    "    return vec3(float((w >> 16u) & 255u), float((w >> 8u) & 255u),\n"
    "                float(w & 255u)) / 255.0;\n"
    "}\n"
    // THE WINDOW'S WORD (the head's plate paragraph): one uint of 32 bits,
    // bit b the subrow k0 + b, the pixel's four subrows bits PIX0 .. PIX0 +
    // 3. range_bits is the run [lo, hi] clipped to [0, 31] (the full word by
    // a right shift of the all-ones, never a shift by 32); pix4 the pixel's
    // nibble.
    "const int PIX0 = 14;\n"
    "uint range_bits(int lo, int hi) {\n"
    "    int a = max(lo, 0);\n"
    "    int b = min(hi, 31);\n"
    "    if (b < a) return 0u;\n"
    "    return (0xFFFFFFFFu >> (31 - (b - a))) << a;\n"
    "}\n"
    "uint pix4(uint m) { return (m >> PIX0) & 15u; }\n"
    "uint grow1(uint m) { return m | (m << 1) | (m >> 1); }\n"
    // A SUBCOLUMN'S PLACE AMONG THE BARS (the head's bars paragraph): u for
    // the screen subcolumn s of the rect, x0 the row's first bar's centre and
    // p its pitch — the one expression every site of the uniform rule
    // evaluates, the uniform arm's and rung_px's. THE ARITHMETIC IS THE
    // PICTURE'S (architect 2026-11-15: the per-pixel divide, "I agree to
    // both your points there"): the centre's product exact, then
    // ONE subtraction and ONE divide, each rounded once — never the two terms
    // scaled apart, never a u stepped by addition; on a whole level p is
    // exactly 1 and u is the difference.
    "float bar_u(int s, float x0, float p) {\n"
    "    return ((float(s) + 0.5) * 0.25 - x0) / p;\n"
    "}\n"
    // BAR j OF THE RECORD'S ROW, its tips {top, bot} — the texel's two
    // components (GL_RG16I; the fetch's blue and alpha, 0 and 1, unread) —
    // and the zero pair where it does not exist (absent by the test bot >
    // top); the coordinate is clamped, so no texel outside [0, n) is fetched.
    "ivec2 bar_at(int j, int n, int row) {\n"
    "    ivec2 c = texelFetch(u_columns, ivec2(clamp(j, 0, n - 1), row), 0).xy;\n"
    "    return (j >= 0 && j < n) ? c : ivec2(0);\n"
    "}\n"
    // THE BASE of one subcolumn (the head's base paragraph):
    // a and b the brackets' {top, bottom} tips, fq f's quantum in 256ths,
    // near_a whether a is the nearer, core_a / core_b whether each bracket's
    // one-px core covers the subcolumn.
    "uint base_bits(ivec2 a, ivec2 b, int fq, bool near_a, bool core_a,\n"
    "               bool core_b, int k0) {\n"
    "    bool ea = a.y > a.x;\n"
    "    bool eb = b.y > b.x;\n"
    "    uint m = 0u;\n"
    "    if (near_a ? ea : eb) {\n"
    // Both brackets existing, the contour between them; the farther absent,
    // the nearer bar flat (the same sums over the nearer twice: 256 T, 256 B).
    "        ivec2 nr = near_a ? a : b;\n"
    "        ivec2 ca = (ea && eb) ? a : nr;\n"
    "        ivec2 cb = (ea && eb) ? b : nr;\n"
    "        int t256 = (256 - fq) * ca.x + fq * cb.x;\n"
    "        int b256 = (256 - fq) * ca.y + fq * cb.y;\n"
    "        m = range_bits((t256 + 127) / 256 - k0, (b256 - 128) / 256 - k0);\n"
    "    }\n"
    "    if (core_a && ea) m |= range_bits(a.x - k0, a.y - 1 - k0);\n"
    "    if (core_b && eb) m |= range_bits(b.x - k0, b.y - 1 - k0);\n"
    "    return m;\n"
    "}\n"
    // THE HOLD LEMMA's two predicates (the head's fast paths): a bar holds
    // the pixel where it exists and its subrows grown by GROW contain the
    // pixel's four (ylo .. ylo + 3); a subcolumn is certainly full where
    // both its brackets hold, or one that holds is the flat contour's bar or
    // covers it with its core.
    "bool holds(ivec2 c, int ylo) {\n"
    "    return c.y > c.x && c.x - GROW <= ylo && ylo + 3 <= c.y - 1 + GROW;\n"
    "}\n"
    "bool sub_full(ivec2 a, ivec2 b, bool near_a, bool core_a, bool core_b,\n"
    "              int ylo) {\n"
    "    bool ha = holds(a, ylo);\n"
    "    bool hb = holds(b, ylo);\n"
    "    return (ha && hb) ||\n"
    "           (ha && (core_a || (near_a && !(b.y > b.x)))) ||\n"
    "           (hb && (core_b || (!near_a && !(a.y > a.x))));\n"
    "}\n"
    // THE MASK ARRAY, SIZED TO THE REACH (the head's specialization rule):
    // the bases over the subcolumns 4i − GROW .. 4i + 3 + GROW (index t the
    // subcolumn 4i − GROW + t). A global, so the disc routine reads it in
    // place (GLSL passes an array by value); every index a loop variable of
    // a constant-bounded loop, so the unrolled accesses are constant and the
    // array is registers.
    "const int NO = 4 + 2 * GROW;\n"
    // THE UNIFORM ARM'S SUPPORT AT MOST (architect 2026-11-14): a
    // uniform row's bars stand A PX OR MORE apart — the switch width is a
    // fixed 2 px, so a rung's own pitch is 1 or more (render.h's
    // waveform_bar_frames; the static_assert after the source) — so the NO
    // subcolumns' centres, (NO − 1) / 4 px end to end, span at most (NO −
    // 1) / 4 bars: the first and the last lower bracket's indices differ by
    // at most floor((NO − 1) / 4) + 1, so with both of them and the last
    // one's upper bracket the support's bars are at most floor((NO − 1) /
    // 4) + 3, NU. NO − 1 = 3 + 2 · GROW
    // is odd, so that span is a quarter bar or more short of another bar,
    // far past any float's rounding. NU >= 3 at every grow. THE BLEND ARM'S
    // MAIN ROW TAKES IT TOO (architect 2026-12-09; the head's blend arm,
    // item 1): a rung's own row, a px or more a bar on every road.
    "const int NU = (NO - 1) / 4 + 3;\n"
    // THE FINE ROW'S SUPPORT AT MOST (the head's blend arm, item 1;
    // architect 2026-11-15): its bars stand OVER 1/2 PX apart — the fade
    // band's fine row is the finer rung at half a main pitch over the fade's
    // start (the static_asserts after the source) — so the NO subcolumns'
    // centres, (NO − 1) / 4 px end to end, span under (NO − 1) / 2 = GROW +
    // 1.5 bars: the last lower bracket is at most jA + GROW + 2 and its
    // upper bracket jA + GROW + 3, so the support's bars are at most GROW +
    // 4 = NO / 2 + 2, NF — half a bar clear of any float's rounding.
    "const int NF = NO / 2 + 2;\n"
    "uint bases[NO];\n"
    // THE DISC DILATION of radius GROW (the Horner scheme of the head,
    // indexed by the grow level): v walks the level down from GROW to 0; at
    // each level the pairs s ± j whose disc column stands exactly v rows
    // tall (v² + j² <= GROW² < (v + 1)² + j², i.e. g(j) = v) join the
    // accumulator, which then grows by one row per level above 0. Every
    // condition compares constants once the loops unroll.
    "uint dilate(int s) {\n"
    "    uint acc = bases[s];\n"
    "    UNROLL for (int v = GROW; v >= 0; --v) {\n"
    "        UNROLL for (int j = 1; j <= GROW; ++j) {\n"
    "            if (j * j + v * v <= GROW * GROW &&\n"
    "                j * j + (v + 1) * (v + 1) > GROW * GROW)\n"
    "                acc |= bases[s - j] | bases[s + j];\n"
    "        }\n"
    "        if (v > 0) acc = grow1(acc);\n"
    "    }\n"
    "    return acc;\n"
    "}\n"
    "int pop16(uint v) {\n"
    "    v = v - ((v >> 1) & 0x5555u);\n"
    "    v = (v & 0x3333u) + ((v >> 2) & 0x3333u);\n"
    "    v = (v + (v >> 4)) & 0x0F0Fu;\n"
    "    return int((v + (v >> 8)) & 0x1Fu);\n"
    "}\n"
    // THE UNIFORM RULE AT ANY PITCH OVER 1/2 PX (the head's blend arm;
    // architect 2026-11-15): the premultiplied pixel of one row's
    // uniform picture — row the row's texture row, n its bar count, x0 and
    // p its transform, i and y the pixel in the rect and the plate, main_row
    // whether the row is the blend arm's main row — and vec4(0.0) where
    // nothing covers. THE UNIFORM ARM'S TEXT STATEMENT FOR STATEMENT, with
    // these differences alone: the support's bound the row's own, NU for
    // the main row and NF for the fine; FOUR OWN BARS, own0 .. own3, a
    // subcolumn's lower bracket jF + e with e in {0, 1, 2}; THE OPAQUE
    // INTERSECTION over exactly the bars the own subcolumns' brackets use,
    // jF .. jF + eL + 1 (eL the last own subcolumn's e); a discard returns
    // vec4(0.0) and a word written and returned is returned. The walk is
    // the uniform arm's: between two subcolumns u moves 1 / (4p) < 1/2 bar,
    // so the bracket keeps or steps one bar. `bases` stays the global; each
    // call writes every slot it reads.
    "vec4 rung_px(int row, int n, float x0, float p, int i, int y,\n"
    "             bool main_row) {\n"
    "    int k0 = 4 * y - PIX0;\n"
    "    int ylo = 4 * y;\n"
    "    int yhi = ylo + 3;\n"
    // THE SUPPORT'S BARS: jA .. jB bracket the subcolumns 4i − GROW .. 4i +
    // 3 + GROW, at most NU bars in the main row and NF in the fine, and jF
    // is the pixel's first subcolumn's lower bracket; the four from jF kept
    // for the pixel's own subcolumns, the first two, jA and jA + 1, the
    // walk's seeds (NU >= 3). THE LOOP'S BOUND IS NF, A CONSTANT, AND THE
    // MAIN ROW'S SCAN STOPS AT NU (architect 2026-12-09; the head's blend
    // arm, item 1: the iterations it skips would fetch jB again).
    "    int s0 = 4 * i - GROW;\n"
    "    int jA = int(floor(bar_u(s0, x0, p)));\n"
    "    int jB = int(floor(bar_u(s0 + NO - 1, x0, p))) + 1;\n"
    "    int jF = int(floor(bar_u(4 * i, x0, p)));\n"
    "    ivec2 own0 = ivec2(0);\n"
    "    ivec2 own1 = ivec2(0);\n"
    "    ivec2 own2 = ivec2(0);\n"
    "    ivec2 own3 = ivec2(0);\n"
    "    ivec2 bl = ivec2(0);\n"
    "    ivec2 br = ivec2(0);\n"
    "    int tmin = 1 << 20;\n"
    "    int bmax = -(1 << 20);\n"
    "    UNROLL for (int d = 0; d < NF; ++d) {\n"
    "        if (main_row && d >= NU) break;\n"
    "        int j = min(jA + d, jB);\n"
    "        ivec2 c = bar_at(j, n, row);\n"
    "        if (c.y > c.x) {\n"
    "            tmin = min(tmin, c.x);\n"
    "            bmax = max(bmax, c.y);\n"
    "        }\n"
    "        if (j == jF) own0 = c;\n"
    "        if (j == jF + 1) own1 = c;\n"
    "        if (j == jF + 2) own2 = c;\n"
    "        if (j == jF + 3) own3 = c;\n"
    "        if (d == 0) bl = c;\n"
    "        if (d == 1) br = c;\n"
    "    }\n"
    "    bool reach = yhi >= tmin - GROW && ylo <= bmax - 1 + GROW;\n"
    "    if (!reach) return vec4(0.0);\n"
    // THE OPAQUE INTERSECTION over the bars jF .. jF + eL + 1, eL the last
    // own subcolumn's e (0, 1 or 2), by `holds`; the proof is the head's
    // (the arm's order, (b), and the blend arm's item 3).
    "    int eL = int(floor(bar_u(4 * i + 3, x0, p))) - jF;\n"
    "    if (holds(own0, ylo) && holds(own1, ylo) &&\n"
    "        (eL < 1 || holds(own2, ylo)) && (eL < 2 || holds(own3, ylo))) {\n"
    "        return vec4(word_rgb(v_words.x), 1.0);\n"
    "    }\n"
    // The pixel's own four subcolumns, past the discard: e the subcolumn's
    // lower bracket from jF, 0 .. 2 (the four span 3 / (4p) < 1.5 bars) —
    // another certifies nothing.
    "    bool full = true;\n"
    "    UNROLL for (int m = 0; m < 4; ++m) {\n"
    "        float u = bar_u(4 * i + m, x0, p);\n"
    "        float fl = floor(u);\n"
    "        float f = u - fl;\n"
    "        int e = int(fl) - jF;\n"
    "        ivec2 a = (e == 0) ? own0 : ((e == 1) ? own1 : own2);\n"
    "        ivec2 b = (e == 0) ? own1 : ((e == 1) ? own2 : own3);\n"
    "        bool ok = e >= 0 && e <= 2;\n"
    "        bool near_a = f < 0.5;\n"
    "        bool core_a = f * p < 0.5;\n"
    "        bool core_b = (1.0 - f) * p <= 0.5;\n"
    "        if (full)\n"
    "            full = ok && sub_full(a, b, near_a, core_a, core_b, ylo);\n"
    "    }\n"
    "    if (full) return vec4(word_rgb(v_words.x), 1.0);\n"
    // THE BASES, THE ONE WALK, the uniform arm's rolling pair.
    "    int jl = jA;\n"
    "    UNROLL for (int t = 0; t < NO; ++t) {\n"
    "        float u = bar_u(s0 + t, x0, p);\n"
    "        float fl = floor(u);\n"
    "        int j0 = int(fl);\n"
    "        if (j0 != jl) {\n"
    "            bl = br;\n"
    "            br = bar_at(j0 + 1, n, row);\n"
    "            jl = j0;\n"
    "        }\n"
    "        float f = u - fl;\n"
    "        int fq = int(floor(f * 256.0 + 0.5));\n"
    "        bool near_a = f < 0.5;\n"
    "        bool core_a = f * p < 0.5;\n"
    "        bool core_b = (1.0 - f) * p <= 0.5;\n"
    "        bases[t] = base_bits(bl, br, fq, near_a, core_a, core_b, k0);\n"
    "    }\n"
    "    uint mask = 0u;\n"
    "    UNROLL for (int m = 0; m < 4; ++m)\n"
    "        mask |= pix4(dilate(m + GROW)) << (4 * m);\n"
    "    int count = pop16(mask);\n"
    "    if (count == 0) return vec4(0.0);\n"
    "    float cov = float(count) / 16.0;\n"
    "    return vec4(word_rgb(v_words.x) * cov, cov);\n"
    "}\n"
    "void draw_record() {\n"
    "    int px = int(gl_FragCoord.x);\n"
    "    int py = u_height - 1 - int(gl_FragCoord.y);\n"
    "    if (px < v_rect.x || px >= v_rect.x + v_rect.z ||\n"
    "        py < v_rect.y || py >= v_rect.y + v_rect.w) discard;\n"
    "    int kind = v_param.x;\n"
    // THE BLEND ARM (the head's blend arm paragraph; architect 2026-11-15):
    // a plate of weight under 1, the fade band's — A the uniform
    // picture of the main row, C that of the fine row (texture row
    // v_param.w, transform and count v_fine), each by rung_px, A's support
    // NU bars and C's NF (the head's blend arm, item 1), and the pixel A +
    // (C − A) · w in that form; nothing where both are nothing. The uniform
    // arm below, taken at exactly 1, shares none of this text but the
    // functions.
    "    if (kind == 1 && v_bars.w != 1.0) {\n"
    "        int i = px - v_rect.x;\n"
    "        int y = py - v_param.z;\n"
    "        vec4 A = rung_px(v_param.y, int(v_bars.z), v_bars.x, v_bars.y, i, y,\n"
    "                         true);\n"
    "        vec4 C = rung_px(v_param.w, int(v_fine.z), v_fine.x, v_fine.y, i, y,\n"
    "                         false);\n"
    "        if (A.a == 0.0 && C.a == 0.0) discard;\n"
    "        o_color = A + (C - A) * v_bars.w;\n"
    "        return;\n"
    "    }\n"
    "    if (kind == 1) {\n"
    "        int n = int(v_bars.z);\n"
    "        int row = v_param.y;\n"
    "        int i = px - v_rect.x;\n"
    "        int y = py - v_param.z;\n"
    "        int k0 = 4 * y - PIX0;\n"
    "        int ylo = 4 * y;\n"
    "        int yhi = ylo + 3;\n"
    // THE SUPPORT'S BARS (the head's fast paths): jA .. jB bracket the
    // subcolumns 4i − GROW .. 4i + 3 + GROW, and jF is the pixel's first
    // subcolumn's lower bracket. One branch-free loop fetches them, each
    // into the hull, the three from jF kept for the pixel's own
    // subcolumns; a repeat of jB changes nothing.
    "        int s0 = 4 * i - GROW;\n"
    "        int jA = int(floor(bar_u(s0, v_bars.x, v_bars.y)));\n"
    "        int jB = int(floor(bar_u(s0 + NO - 1, v_bars.x, v_bars.y))) + 1;\n"
    "        int jF = int(floor(bar_u(4 * i, v_bars.x, v_bars.y)));\n"
    "        ivec2 own0 = ivec2(0);\n"
    "        ivec2 own1 = ivec2(0);\n"
    "        ivec2 own2 = ivec2(0);\n"
    // THE WALK'S SEEDS, bars jA and jA + 1: the loop's d = 0 and d = 1 fetch
    // exactly them — jB >= jA + 1 always (the last subcolumn's u is at
    // least the first's, so its j0 + 1 is at least jA + 1), so the clamp
    // leaves both, and NU >= 3 at every grow, so both are written.
    "        ivec2 bl = ivec2(0);\n"
    "        ivec2 br = ivec2(0);\n"
    "        int tmin = 1 << 20;\n"
    "        int bmax = -(1 << 20);\n"
    "        UNROLL for (int d = 0; d < NU; ++d) {\n"
    "            int j = min(jA + d, jB);\n"
    "            ivec2 c = bar_at(j, n, row);\n"
    "            if (c.y > c.x) {\n"
    "                tmin = min(tmin, c.x);\n"
    "                bmax = max(bmax, c.y);\n"
    "            }\n"
    "            if (j == jF) own0 = c;\n"
    "            if (j == jF + 1) own1 = c;\n"
    "            if (j == jF + 2) own2 = c;\n"
    "            if (d == 0) bl = c;\n"
    "            if (d == 1) br = c;\n"
    "        }\n"
    "        bool reach = yhi >= tmin - GROW && ylo <= bmax - 1 + GROW;\n"
    // The fast paths in the head's order: (a) the discard; (b) the opaque
    // intersection, by the own bars alone; then (c) the full pixel by the own
    // subcolumns, the ink opaque.
    "        if (!reach) discard;\n"
    // THE OPAQUE INTERSECTION (architect 2026-11-14), by `holds`, over the
    // three bars from jF, before any own subcolumn is placed; the proof is
    // the head's (the arm's order, (b)).
    "        if (holds(own0, ylo) && holds(own1, ylo) && holds(own2, ylo)) {\n"
    "            o_color = vec4(word_rgb(v_words.x), 1.0);\n"
    "            return;\n"
    "        }\n"
    // (c) The pixel's own four subcolumns: full where each is (sub_full); e
    // the subcolumn's lower bracket from jF, 0 or 1 at a px or more a bar —
    // another certifies nothing and takes the road. They run past the
    // discard alone (a bar that holds the pixel is in the hull, so a pixel
    // the bars do not reach is never full).
    "        bool full = true;\n"
    "        UNROLL for (int m = 0; m < 4; ++m) {\n"
    "            float u = bar_u(4 * i + m, v_bars.x, v_bars.y);\n"
    "            float fl = floor(u);\n"
    "            float f = u - fl;\n"
    "            int e = int(fl) - jF;\n"
    "            ivec2 a = (e == 0) ? own0 : own1;\n"
    "            ivec2 b = (e == 0) ? own1 : own2;\n"
    "            bool ok = e == 0 || e == 1;\n"
    "            bool near_a = f < 0.5;\n"
    "            bool core_a = f * v_bars.y < 0.5;\n"
    "            bool core_b = (1.0 - f) * v_bars.y <= 0.5;\n"
    "            if (full)\n"
    "                full = ok && sub_full(a, b, near_a, core_a, core_b, ylo);\n"
    "        }\n"
    "        if (full) {\n"
    "            o_color = vec4(word_rgb(v_words.x), 1.0);\n"
    "            return;\n"
    "        }\n"
    // (d) THE ROAD past them: THE BASES over 4i − GROW .. 4i + 3 + GROW in
    // ONE WALK (the head's cost paragraph): the brackets a rolling pair of
    // scalars, bl and br — seeded with bars jA and jA + 1 out of the
    // support's loop above, no fetch of their own; jl the left's index, on a
    // step the right becomes the left and one bar is fetched — each
    // subcolumn's base written at its constant index.
    "        int jl = jA;\n"
    "        UNROLL for (int t = 0; t < NO; ++t) {\n"
    "            float u = bar_u(s0 + t, v_bars.x, v_bars.y);\n"
    "            float fl = floor(u);\n"
    "            int j0 = int(fl);\n"
    "            if (j0 != jl) {\n"
    "                bl = br;\n"
    "                br = bar_at(j0 + 1, n, row);\n"
    "                jl = j0;\n"
    "            }\n"
    "            float f = u - fl;\n"
    "            int fq = int(floor(f * 256.0 + 0.5));\n"
    "            bool near_a = f < 0.5;\n"
    "            bool core_a = f * v_bars.y < 0.5;\n"
    "            bool core_b = (1.0 - f) * v_bars.y <= 0.5;\n"
    "            bases[t] = base_bits(bl, br, fq, near_a, core_a, core_b, k0);\n"
    "        }\n"
    // The dilation at the pixel's four subcolumns (the bases' index m +
    // GROW) folded at once into the count word (four pixel nibbles).
    "        uint mask = 0u;\n"
    "        UNROLL for (int m = 0; m < 4; ++m)\n"
    "            mask |= pix4(dilate(m + GROW)) << (4 * m);\n"
    "        int count = pop16(mask);\n"
    "        if (count == 0) discard;\n"
    // THE COMPOSITE (the head's): the ink at the pixel's coverage,
    // premultiplied, its alpha that coverage.
    "        float cov = float(count) / 16.0;\n"
    "        o_color = vec4(word_rgb(v_words.x) * cov, cov);\n"
    "        return;\n"
    "    }\n"
    // THE TINT (the head's tint paragraph): the word at the whole-percent
    // alpha times the pixel's exact coverage by the record's real edges
    // (v_bars, from the rect's corner), premultiplied, for the blend to lay
    // over what lies beneath. Each statement is one operation of the head's
    // list, in its order.
    "    if (kind == 2) {\n"
    "        float lx = float(px - v_rect.x);\n"
    "        float ly = float(py - v_rect.y);\n"
    "        float cx = clamp(min(lx + 1.0, v_bars.z) - max(lx, v_bars.x),\n"
    "                         0.0, 1.0);\n"
    "        float cy = clamp(min(ly + 1.0, v_bars.w) - max(ly, v_bars.y),\n"
    "                         0.0, 1.0);\n"
    "        float a = (float(v_words.y) / 100.0) * (cx * cy);\n"
    "        o_color = vec4(word_rgb(v_words.x) * a, a);\n"
    "        return;\n"
    "    }\n"
    "    o_color = vec4(word_rgb(v_words.x), 1.0);\n"
    "}\n"
    // THE SCRIM (architect 2026-12-03, of the trim's scrim drawn as a second
    // quad shaded again and blended over the first pass: "then we have a
    // problem that it should have been built like that from the start";
    // canvas_sink.h's THE SCRIM, paint_trim_scrim): THE SCRIM IS A SWITCH IN
    // THE FIRST PASS. draw_record, above, is the record's whole rule as it
    // stands with no scrim, writing o_color or discarding; then A RECORD
    // MARKED `under_scrim` (v_scrim, the instance's flag bit, kListVertexShader)
    // MIXES ITS OWN OUTPUT TOWARD THE SCRIM'S COLOR, s, by k = the strength
    // times the pixel's share outside the trim between the song's walls:
    //     x = floor(gl_FragCoord.x), the pixel's column (px), and x + 1
    //     c = clamp(min(x + 1, lo) − max(x, wall_lo), 0, 1)
    //       + clamp(min(x + 1, wall_hi) − max(x, hi), 0, 1)
    //     rgb ← mix(rgb, s · a, strength · c), a the output's alpha, kept
    // — c the length of the pixel's column [x, x + 1) inside the spans
    // [wall_lo, lo) and [hi, wall_hi) (u_scrim_places, surface px; the two
    // disjoint and ordered, paint_trim_scrim, so c is in [0, 1]), the
    // strength u_scrim.a = percent / 100 and s = u_scrim.rgb, the word's
    // channels over 255, both the CPU's (present_frame). THE MARKED RECORDS
    // ARE THE AUDIO'S, THE GROUND'S IS NOT (architect 2026-12-04: the scrim
    // over the bars alone, the ground kept; GuiCanvasSink::scrim marks from
    // the first record after the ground). THE PROOF THAT THIS IS THE SCRIM
    // LAID OVER THE AUDIO ALONE, THE GROUND BENEATH IT UNDIMMED, to a
    // rounding: every record's output is a premultiplied (rgb, a) — a
    // plate's ink at its coverage, the fade band's two-picture mix and the
    // lit wave's composite of its two tones (each a premultiplied color of
    // its alpha), a tint's (word · a, a) — laid by the blend as rgb +
    // (1 − a) · dst, and a mix toward s · a is the record's unpremultiplied color C mixed toward s
    // and premultiplied again, a · mix(C, s, k) = mix(a · C, a · s, k). The
    // ground's record, unmarked and opaque on every pixel of the list's
    // clip (render_canvas: the area itself), writes the ground G itself;
    // each marked record then lays a · mix(C, s, k) + (1 − a) · dst, so
    // after them the pixel is G weighted by the share every record let
    // through, the product of their (1 − a), and each record's own color
    // mixed toward s by k, weighted as source-over weights it: AT A BAR'S
    // EDGE, the plate's antialiased pixel of coverage a over the ground,
    //     a · mix(ink, s, k) + (1 − a) · G,
    // the undimmed ground under the dimmed bar by the bar's own coverage —
    // the lit wave likewise, the composite of its ink and its core mixed
    // toward s as one color, so both tones are dimmed alike; THE BAND over a
    // bar and its ground, b its alpha and H its tone,
    //     b · mix(H, s, k) + (1 − b) · (a · mix(ink, s, k) + (1 − a) · G),
    // the band and the bar each dimmed and the ground beneath them not. AT
    // THE TRIM'S EDGE k is the strength times the pixel's share outside the
    // trim, c, so a column the edge crosses is dimmed by its coverage's
    // share. The fringe, the fade band's blend, the lit wave's composite
    // and the band's alpha take it with no arm of their own; a discarded
    // fragment writes nothing and leaves the pixel beneath as it stands, the
    // ground's where no bar covers — silence outside the trim is the
    // ground, undimmed. THE ROUNDING: each marked record's output is rounded
    // once to the byte with the scrim in it, as the blend rounds any
    // record's; the ground's bytes are its word exactly. The records after
    // the scrim's place — the hover line, the playhead's line, the scanner,
    // the zoom anchor's stem and the sweep highlight — are unmarked and keep
    // their own tone. Where c is 0 — inside the trim, past the walls — the
    // mix is its first operand exactly (x · (1 − 0) + y · 0 = x), so those
    // pixels are the unscrimmed record's bytes, and a frame with no scrim
    // marks no record at all (canvas_sink.h's THE SCRIM).
    // THE COST, a fragment: an UNMARKED record's, the one branch on the flat
    // flag; a MARKED record's, beside its own rule, the coverage's two
    // clamped overlaps (a floor, an add, two mins, two maxes, two
    // subtractions, two clamps and an add) and the mix (a multiply for k,
    // three for s · a, three mixes), no texture fetch; no pixel is shaded
    // twice for the scrim. THE TEXT FROM `uniform vec4 u_scrim_places` TO THE
    // LITERAL'S END IS kListCoreFragmentShader's TOO, character for
    // character (the static_assert after the sources): the switch is written
    // once in rule and checked identical in both programs.
    "uniform vec4 u_scrim_places;\n"
    "uniform vec4 u_scrim;\n"
    "flat in int v_scrim;\n"
    "void main() {\n"
    "    draw_record();\n"
    "    if (v_scrim != 0) {\n"
    "        float x = floor(gl_FragCoord.x);\n"
    "        float x1 = x + 1.0;\n"
    "        float c = clamp(min(x1, u_scrim_places.y) - max(x, u_scrim_places.x),\n"
    "                        0.0, 1.0) +\n"
    "                  clamp(min(x1, u_scrim_places.w) - max(x, u_scrim_places.z),\n"
    "                        0.0, 1.0);\n"
    "        o_color.rgb = mix(o_color.rgb, u_scrim.rgb * o_color.a, u_scrim.a * c);\n"
    "    }\n"
    "}\n";

// THE CORE PROGRAM (architect 2026-12-07: "we draw only one wave, and where
// the inner core would overlap with the outer, we switch the color";
// render.h's THE VISUAL MAGNIFICATION and THE CORE own the picture): THE LIST
// PROGRAM ON THE OUTER'S TIPS, WITH THE TONE'S SWITCH, drawing a whole
// frame's list where the plate carries an inner bar — Magnify lit at rest
// and every frame of the magnification's spring at a share over 0
// (GuiCanvasDrawList::plate_core) — and nothing else; THE DARK PICTURE NEVER
// RUNS IT. THE TWO PROGRAMS (2026-12-03): kListFragmentShader, above, keeps
// the one pair of tips and the one ink, and a frame whose plate has no inner
// is drawn by it alone, on its bounds texture's GL_RG16I layout; this
// program is that shader's rule, taken on the outer's tips, WITH THE CORE'S
// BAND FOR THE TONE, on the GL_RGBA16I layout (upload_list's one statement
// of both), so nothing of the band's arithmetic is in the dark picture's
// program. Inside this literal "the head" is the list program's head above,
// every paragraph of which holds here of the outer's tips, the texel's first
// two words; THE DIFFERENCES, the band's alone, are these:
//   * A BAR is an ivec4 fetched at a runtime texture coordinate, the four
//     quarter-row tips {top, bot, i_top, i_bot}: the outer bar's and the
//     inner's, the inner absent where i_bot <= i_top. THE INNER WORDS THIS
//     PROGRAM READS ARE THE BAND'S TIPS GROWN SIDEWAYS ON THE CPU by the
//     grow (upload_list's THE CORE'S BAND GROWN SIDEWAYS, the rule's home;
//     architect 2026-12-07), read here as any tips are, so every lemma
//     below holds of them as written. bar_at answers the
//     zero texel outside the row — absent in each pair's own test.
//   * THE SHAPE IS THE OUTER'S ALONE (architect 2026-12-07): the coverage
//     word wo — the pixel's sixteen subcells the grown outer covers — is the
//     head's rule on the outer's tips, statement for statement: the
//     support's bars, the reach and the hold lemmas, the base, the one
//     array, the disc and the count, n_o = pop16(wo) the pixel's alpha in
//     sixteenths. THE INNER NEVER ADDS COVERAGE: an inner that stands
//     outside the grown outer (a bar wholly on one side of the channel's
//     zero, render.h's THE ALIGNMENT) draws nothing, the exception he
//     accepted ("Yes, I accept slight inaccuracy on certain material.").
//   * THE CORE'S BAND, the subcells that wear the core's tone (architect
//     2026-12-07: "all I need is an approximation of the inner core just to
//     know how loud or quiet a given section is. Nothing more than that is
//     needed. Certainly no precision is needed."): AT EACH OF THE PIXEL'S
//     OWN FOUR SUBCOLUMNS, THE INNER'S BASE THERE — THE BASE's rule on the
//     inner's tips of the subcolumn's two brackets: the contour between
//     them, the nearer flat where the farther is absent, each covering
//     bracket's own one-px line — GROWN VERTICALLY BY GROW SUBROWS, AND
//     NOTHING ELSE (band_bits: each run of that base GROW subrows longer at
//     both ends — the vertical grow exactly, since every run of a base is
//     non-empty, THE BASE's facts, and the grow of a union of runs is the
//     union of the grown runs — lengthened before range_bits clips it, so
//     the word is honest on all 32 bits). NO HORIZONTAL DILATION IN THE
//     SHADER: the band reads no subcolumn but the pixel's own four, so the
//     inner has no base beyond them, no array, no disc and no walk of the
//     support. THE BAND IS GROWN VERTICALLY HERE AND SIDEWAYS ON THE CPU
//     (architect 2026-12-07): the inner tips it reads are already grown
//     sideways by the grow's disc at each bar's centre, each contribution
//     short of the disc's height by the GROW this vertical grow adds back
//     (upload_list's THE CORE'S BAND GROWN SIDEWAYS: ROUND TOPS, architect
//     2026-12-07), so the band follows the disc-grown inner — a spike's core
//     round as the wave's own grown spike is, THE DISC SAMPLED AT THE BARS'
//     CENTRES AND AT THE RIM, joined between centres as any tips are (the
//     contour between two brackets and each covering bracket's own one-px
//     line, THE BASE's rule): an approximation, its limits stated at the
//     rule's home (upload_list's WHAT IT IS AND IS NOT);
//     where the wave is solid the height is the reading (render.h's THE
//     CORE), and the place in time is read from the wave's own shape ("The
//     precision for timing and horizontal placement will come from ... the
//     magnified form itself"). wc is the band's word, the four own
//     subcolumns' pixel nibbles.
//   * THE COMPOSITE, ONE SHAPE IN TWO TONES (the tones architect
//     2026-11-04: the `waveform_core` tone, the record's word2, and the
//     `waveform_ink`, its word), source-over in byte space, AREA-CORRECT ON
//     THE SUBCELL GRID: n_c = pop16(wc & wo), the covered subcells that lie
//     in the band, and the fragment writes the PREMULTIPLIED source ink ·
//     (cov_o − cov_c) + core · cov_c with alpha cov_o (cov = n / 16: every
//     sixteenth and the difference of two exact in float), which the blend
//     lays on the pixel beneath, G: G · (1 − cov_o) + ink · (cov_o − cov_c)
//     + core · cov_c, rounded once to a byte — so the band's edge is
//     antialiased as every edge of the plate is. Where the band is empty
//     (n_c = 0) it is the list program's value, the ink at the outer's
//     coverage; where the band is full (n_c = n_o), the core at that
//     coverage; where nothing covers (n_o = 0) the fragment discards. A
//     word a fast path writes opaque is the composite's own result at n_o =
//     16 and n_c 0 or 16 (x − 0.0 = x, x · 1.0 = x, x · 0.0 = 0.0 and x +
//     0.0 = x in IEEE).
//   * THE TONE'S CERTIFICATES, BY THE OWN BARS ALONE — comparisons on the
//     texels the support's loop fetched, no fetch, no place and no base.
//     THE BAND'S BARS: wc reads the brackets of the pixel's own four
//     subcolumns and no other bar — bars jF .. jF + eL + 1, eL the last own
//     subcolumn's lower bracket less jF: in the uniform arm among the three
//     bars from jF (eL is 0 or 1: THE HOLD LEMMA's bound, j0 stepping once
//     at most, a quarter bar clear of any rounding), in rung_px among its
//     four (eL 0, 1 or 2: the blend arm's item 2).
//     THE BAND'S HOLD LEMMA, the band FULL: where the inner of every one of
//     those bars holds the pixel (`holds`, on the inner's tips), both
//     brackets of each own subcolumn hold, so its inner contour is a
//     non-empty run from at most max(T) to at least min(B) − 1 (THE BASE's
//     two facts) and its vertical grow by GROW contains the pixel's four
//     subrows: every nibble is full, wc = 0xFFFF and n_c = n_o. THE UNIFORM
//     ARM tests the three bars from jF; RUNG_PX exactly jF .. jF + eL + 1
//     (own0 and own1 always, own2 iff eL >= 1, own3 iff eL == 2, each
//     inside the support: the blend arm's item 3). A bar tested beyond the
//     brackets only asks more, and a slot the support's loop did not write
//     is the zero texel, absent: it fails the test, never passes it.
//     THE BAND'S REACH LEMMA, the band EMPTY: each own subcolumn's inner
//     base lies within the hull of its two brackets' inner bars (THE BASE:
//     the contour between them, a one-px line within its own bar) and the
//     vertical grow lengthens it by GROW subrows, so where the pixel's
//     subrows lie more than GROW subrows outside the hull of the existing
//     inner bars among those bars — the hull empty where none exists — no
//     bit of the band is at the pixel: wc = 0 and n_c = 0. The bars are the
//     hold's in each arm; a bar beyond the brackets only widens the hull.
//     EACH IS SUFFICIENT, NOT COMPLETE: a pixel neither settles — THE BAND
//     CROSSED, band_cross — takes wc by the rule, in the loop that places
//     the pixel's own four subcolumns: each subcolumn's brackets picked
//     among the own bars by its lower bracket, as the outer's certificate
//     picks them there (THE HOLD LEMMA's bound puts them among those bars;
//     the head's (b) leans on the same), its nibble full where sub_full
//     certifies it on the inner's tips — THE HOLD LEMMA's (i), (ii) and
//     (iii), whose dilation column is this vertical grow — and band_bits
//     elsewhere. A band the certificates leave crossed and the rule finds
//     full or empty gives the same word by the composite.
//   * THE FAST PATHS, the head's on the outer's tips, each ending in one of
//     the two tones where the band's certificates settle it: (a) DISCARD
//     where the outer's bars do not reach, n_o = 0; the inner is never
//     asked. Past it, the band's two certificates. (b) THE OPAQUE
//     INTERSECTION by the own bars' outers, the band settled: the core's
//     word where it is full, the ink's where it is empty. (c) THE FULL
//     PIXEL by the own subcolumns' certificates on the outer's tips, the
//     band settled: the same two words. (d) THE FULL PIXEL, THE BAND
//     CROSSED: wo = 0xFFFF with no base of the outer and no dilation
//     computed, wc out of (c)'s loop, and the composite. (e) THE ROAD, the
//     head's (d): the outer's bases in the one walk, the dilation and the
//     count give wo; n_c is n_o where the band is full, else pop16(wc & wo)
//     — wc zero where the band is empty — and the composite.
//   * THE COST, a fragment of a uniform row, by where it ends (at GROW 4:
//     NO 12, NU 5): THE HEAD'S FOR THE SHAPE, fetch for fetch and place for
//     place — at the discard and at (b), NU fetches and 3 places; at (c), 7
//     places; on the road, the walk's NO places and its fetches beside, the
//     NO bases and the dilation — AND FOR THE TONE, on every pixel past the
//     discard, the two certificates' comparisons; where the band is
//     crossed, the four own subcolumns' sub_fulls on the inner's tips and a
//     band_bits for each one they do not certify (with the four own places
//     where the pixel would have ended at (b)), no fetch. rung_px's is the
//     head's blend arm's likewise (NU fetches for the main row and NF for
//     the fine, one place more for eL), the tone's the same (the main row's
//     eL 0 or 1, so its own3 never read: the blend arm's item 2); THE
//     BAND'S SIDEWAYS GROW IS NONE OF IT, the pack's
//     on the CPU (upload_list's THE CORE'S BAND GROWN SIDEWAYS, its cost
//     there). Whether its frames hold the beat is measured on the
//     tablet (g_frame_beat, platform_android.cpp; render.h's WHY THE CORE
//     IS A SWITCH OF COLOR owns the reason and the measurements behind it);
//     a lit frame of this program's text is measured there (2026-12-07,
//     injected swipes, the GPU's ms a frame), not yet under his pen.
constexpr const char* kListCoreFragmentShader =
    "#version 300 es\n"
    // THE ONE SUBSTITUTION POINT (list_fragment_source), the list
    // program's: the grow's digits land here.
    "#define GROW @GROW@\n"
    // THE UNROLL HINT: where the driver knows GL_EXT_control_flow_attributes
    // (the macro is predefined iff it does) every loop below carries
    // [[unroll]]; elsewhere UNROLL is empty and the text is plain ES 3.00.
    // The loops' bounds are constants either way (the specialization rule).
    "#ifdef GL_EXT_control_flow_attributes\n"
    "#extension GL_EXT_control_flow_attributes : enable\n"
    "#define UNROLL [[unroll]]\n"
    "#else\n"
    "#define UNROLL\n"
    "#endif\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "uniform highp isampler2D u_columns;\n"
    "uniform int u_height;\n"
    "flat in ivec4 v_rect;\n"
    "flat in ivec4 v_param;\n"
    "flat in uvec2 v_words;\n"
    "flat in vec4 v_bars;\n"
    "flat in vec4 v_fine;\n"
    "out vec4 o_color;\n"
    "vec3 word_rgb(uint w) {\n"
    "    return vec3(float((w >> 16u) & 255u), float((w >> 8u) & 255u),\n"
    "                float(w & 255u)) / 255.0;\n"
    "}\n"
    // THE WINDOW'S WORD (the head's plate paragraph): one uint of 32 bits,
    // bit b the subrow k0 + b, the pixel's four subrows bits PIX0 .. PIX0 +
    // 3. range_bits is the run [lo, hi] clipped to [0, 31] (the full word by
    // a right shift of the all-ones, never a shift by 32); pix4 the pixel's
    // nibble.
    "const int PIX0 = 14;\n"
    "uint range_bits(int lo, int hi) {\n"
    "    int a = max(lo, 0);\n"
    "    int b = min(hi, 31);\n"
    "    if (b < a) return 0u;\n"
    "    return (0xFFFFFFFFu >> (31 - (b - a))) << a;\n"
    "}\n"
    "uint pix4(uint m) { return (m >> PIX0) & 15u; }\n"
    "uint grow1(uint m) { return m | (m << 1) | (m >> 1); }\n"
    // A SUBCOLUMN'S PLACE AMONG THE BARS (the head's bars paragraph): u for
    // the screen subcolumn s of the rect, x0 the row's first bar's centre and
    // p its pitch — the one expression every site of the uniform rule
    // evaluates, the uniform arm's and rung_px's. THE ARITHMETIC IS THE
    // PICTURE'S (architect 2026-11-15: the per-pixel divide, "I agree to
    // both your points there"): the centre's product exact, then
    // ONE subtraction and ONE divide, each rounded once — never the two terms
    // scaled apart, never a u stepped by addition; on a whole level p is
    // exactly 1 and u is the difference.
    "float bar_u(int s, float x0, float p) {\n"
    "    return ((float(s) + 0.5) * 0.25 - x0) / p;\n"
    "}\n"
    // BAR j OF THE RECORD'S ROW, its four tips, the zero texel where it does
    // not exist (absent in each pair's own test, bot > top); the coordinate
    // is clamped, so no texel outside [0, n) is fetched.
    "ivec4 bar_at(int j, int n, int row) {\n"
    "    ivec4 c = texelFetch(u_columns, ivec2(clamp(j, 0, n - 1), row), 0);\n"
    "    return (j >= 0 && j < n) ? c : ivec4(0);\n"
    "}\n"
    // THE BASE of one subcolumn (the head's base paragraph), here the
    // outer's: a and b the brackets' {top, bottom} tips, fq f's quantum in
    // 256ths, near_a whether a is the nearer, core_a / core_b whether each
    // bracket's one-px core covers the subcolumn.
    "uint base_bits(ivec2 a, ivec2 b, int fq, bool near_a, bool core_a,\n"
    "               bool core_b, int k0) {\n"
    "    bool ea = a.y > a.x;\n"
    "    bool eb = b.y > b.x;\n"
    "    uint m = 0u;\n"
    "    if (near_a ? ea : eb) {\n"
    // Both brackets existing, the contour between them; the farther absent,
    // the nearer bar flat (the same sums over the nearer twice: 256 T, 256 B).
    "        ivec2 nr = near_a ? a : b;\n"
    "        ivec2 ca = (ea && eb) ? a : nr;\n"
    "        ivec2 cb = (ea && eb) ? b : nr;\n"
    "        int t256 = (256 - fq) * ca.x + fq * cb.x;\n"
    "        int b256 = (256 - fq) * ca.y + fq * cb.y;\n"
    "        m = range_bits((t256 + 127) / 256 - k0, (b256 - 128) / 256 - k0);\n"
    "    }\n"
    "    if (core_a && ea) m |= range_bits(a.x - k0, a.y - 1 - k0);\n"
    "    if (core_b && eb) m |= range_bits(b.x - k0, b.y - 1 - k0);\n"
    "    return m;\n"
    "}\n"
    // THE CORE'S BAND at one of the pixel's own subcolumns (the head's THE
    // CORE'S BAND): base_bits' text on the inner's tips, a and b the
    // brackets' {i_top, i_bot}, WITH EACH RUN GROW SUBROWS LONGER AT BOTH
    // ENDS — the base grown vertically by GROW (every run non-empty, the
    // grow of a union the union of the grown runs), each run lengthened
    // before range_bits clips it to the window. The two quotients are
    // base_bits' own, their operands non-negative; GROW leaves and joins
    // them after the divide.
    "uint band_bits(ivec2 a, ivec2 b, int fq, bool near_a, bool core_a,\n"
    "               bool core_b, int k0) {\n"
    "    bool ea = a.y > a.x;\n"
    "    bool eb = b.y > b.x;\n"
    "    uint m = 0u;\n"
    "    if (near_a ? ea : eb) {\n"
    "        ivec2 nr = near_a ? a : b;\n"
    "        ivec2 ca = (ea && eb) ? a : nr;\n"
    "        ivec2 cb = (ea && eb) ? b : nr;\n"
    "        int t256 = (256 - fq) * ca.x + fq * cb.x;\n"
    "        int b256 = (256 - fq) * ca.y + fq * cb.y;\n"
    "        m = range_bits((t256 + 127) / 256 - GROW - k0,\n"
    "                       (b256 - 128) / 256 + GROW - k0);\n"
    "    }\n"
    "    if (core_a && ea) m |= range_bits(a.x - GROW - k0, a.y - 1 + GROW - k0);\n"
    "    if (core_b && eb) m |= range_bits(b.x - GROW - k0, b.y - 1 + GROW - k0);\n"
    "    return m;\n"
    "}\n"
    // THE HOLD LEMMA's two predicates (the head's fast paths), taken on the
    // outer's tips for the shape and on the inner's for the band: a bar
    // holds the pixel where it exists and its subrows grown by GROW contain
    // the pixel's four (ylo .. ylo + 3); a subcolumn is certainly full where
    // both its brackets hold, or one that holds is the flat contour's bar or
    // covers it with its core.
    "bool holds(ivec2 c, int ylo) {\n"
    "    return c.y > c.x && c.x - GROW <= ylo && ylo + 3 <= c.y - 1 + GROW;\n"
    "}\n"
    "bool sub_full(ivec2 a, ivec2 b, bool near_a, bool core_a, bool core_b,\n"
    "              int ylo) {\n"
    "    bool ha = holds(a, ylo);\n"
    "    bool hb = holds(b, ylo);\n"
    "    return (ha && hb) ||\n"
    "           (ha && (core_a || (near_a && !(b.y > b.x)))) ||\n"
    "           (hb && (core_b || (!near_a && !(a.y > a.x))));\n"
    "}\n"
    // THE BAND'S REACH LEMMA's hull (the head's THE TONE'S CERTIFICATES): h
    // the hull so far, {least top, greatest bottom}, widened by the bar c
    // where it exists.
    "ivec2 hull_with(ivec2 h, ivec2 c) {\n"
    "    return (c.y > c.x) ? ivec2(min(h.x, c.x), max(h.y, c.y)) : h;\n"
    "}\n"
    // THE MASK ARRAY, SIZED TO THE REACH (the head's specialization rule):
    // the outer's bases over the subcolumns 4i − GROW .. 4i + 3 + GROW
    // (index t the subcolumn 4i − GROW + t) — the one array, the band keeps
    // none. A global, so the disc routine reads it in place (GLSL passes an
    // array by value); every index a loop variable of a constant-bounded
    // loop, so the unrolled accesses are constant and the array is
    // registers.
    "const int NO = 4 + 2 * GROW;\n"
    // THE UNIFORM ARM'S SUPPORT AT MOST (architect 2026-11-14): a
    // uniform row's bars stand A PX OR MORE apart — the switch width is a
    // fixed 2 px, so a rung's own pitch is 1 or more (render.h's
    // waveform_bar_frames; the static_assert after the source) — so the NO
    // subcolumns' centres, (NO − 1) / 4 px end to end, span at most (NO −
    // 1) / 4 bars: the first and the last lower bracket's indices differ by
    // at most floor((NO − 1) / 4) + 1, so with both of them and the last
    // one's upper bracket the support's bars are at most floor((NO − 1) /
    // 4) + 3, NU. NO − 1 = 3 + 2 · GROW
    // is odd, so that span is a quarter bar or more short of another bar,
    // far past any float's rounding. NU >= 3 at every grow. THE BLEND ARM'S
    // MAIN ROW TAKES IT TOO (architect 2026-12-09; the head's blend arm,
    // item 1): a rung's own row, a px or more a bar on every road.
    "const int NU = (NO - 1) / 4 + 3;\n"
    // THE FINE ROW'S SUPPORT AT MOST (the head's blend arm, item 1;
    // architect 2026-11-15): its bars stand OVER 1/2 PX apart — the fade
    // band's fine row is the finer rung at half a main pitch over the fade's
    // start (the static_asserts after the source) — so the NO subcolumns'
    // centres, (NO − 1) / 4 px end to end, span under (NO − 1) / 2 = GROW +
    // 1.5 bars: the last lower bracket is at most jA + GROW + 2 and its
    // upper bracket jA + GROW + 3, so the support's bars are at most GROW +
    // 4 = NO / 2 + 2, NF — half a bar clear of any float's rounding.
    "const int NF = NO / 2 + 2;\n"
    "uint bases[NO];\n"
    // THE DISC DILATION of radius GROW (the Horner scheme of the head,
    // indexed by the grow level), the outer's: v walks the level down from
    // GROW to 0; at each level the pairs s ± j whose disc column stands
    // exactly v rows tall (v² + j² <= GROW² < (v + 1)² + j², i.e. g(j) = v)
    // join the accumulator, which then grows by one row per level above 0.
    // Every condition compares constants once the loops unroll.
    "uint dilate(int s) {\n"
    "    uint acc = bases[s];\n"
    "    UNROLL for (int v = GROW; v >= 0; --v) {\n"
    "        UNROLL for (int j = 1; j <= GROW; ++j) {\n"
    "            if (j * j + v * v <= GROW * GROW &&\n"
    "                j * j + (v + 1) * (v + 1) > GROW * GROW)\n"
    "                acc |= bases[s - j] | bases[s + j];\n"
    "        }\n"
    "        if (v > 0) acc = grow1(acc);\n"
    "    }\n"
    "    return acc;\n"
    "}\n"
    "int pop16(uint v) {\n"
    "    v = v - ((v >> 1) & 0x5555u);\n"
    "    v = (v & 0x3333u) + ((v >> 2) & 0x3333u);\n"
    "    v = (v + (v >> 4)) & 0x0F0Fu;\n"
    "    return int((v + (v >> 8)) & 0x1Fu);\n"
    "}\n"
    // THE UNIFORM RULE AT ANY PITCH OVER 1/2 PX (the head's blend arm;
    // architect 2026-11-15): the premultiplied pixel of one row's
    // uniform picture — row the row's texture row, n its bar count, x0 and
    // p its transform, i and y the pixel in the rect and the plate, main_row
    // whether the row is the blend arm's main row — and vec4(0.0) where
    // nothing covers. THE UNIFORM ARM'S TEXT STATEMENT FOR STATEMENT, with
    // these differences alone: the support's bound the row's own, NU for
    // the main row and NF for the fine; FOUR OWN BARS, own0 .. own3, a
    // subcolumn's lower bracket jF + e with e in {0, 1, 2}; THE OPAQUE
    // INTERSECTION and THE BAND'S TWO CERTIFICATES over exactly the bars
    // the own subcolumns' brackets use, jF .. jF + eL + 1 (eL the last own
    // subcolumn's e); a discard returns vec4(0.0) and a word written and
    // returned is returned. The walk is the uniform arm's: between two
    // subcolumns u moves 1 / (4p) < 1/2 bar, so the bracket keeps or steps
    // one bar. `bases` stays the global; each call writes every slot it
    // reads.
    "vec4 rung_px(int row, int n, float x0, float p, int i, int y,\n"
    "             bool main_row) {\n"
    "    int k0 = 4 * y - PIX0;\n"
    "    int ylo = 4 * y;\n"
    "    int yhi = ylo + 3;\n"
    // THE SUPPORT'S BARS: jA .. jB bracket the subcolumns 4i − GROW .. 4i +
    // 3 + GROW, at most NU bars in the main row and NF in the fine, and jF
    // is the pixel's first subcolumn's lower bracket; the four from jF kept
    // for the pixel's own subcolumns, the first two, jA and jA + 1, the
    // walk's seeds (NU >= 3). THE LOOP'S BOUND IS NF, A CONSTANT, AND THE
    // MAIN ROW'S SCAN STOPS AT NU (architect 2026-12-09; the head's blend
    // arm, item 1: the iterations it skips would fetch jB again). The hull
    // is the outer's: the shape asks nothing of the inner.
    "    int s0 = 4 * i - GROW;\n"
    "    int jA = int(floor(bar_u(s0, x0, p)));\n"
    "    int jB = int(floor(bar_u(s0 + NO - 1, x0, p))) + 1;\n"
    "    int jF = int(floor(bar_u(4 * i, x0, p)));\n"
    "    ivec4 own0 = ivec4(0);\n"
    "    ivec4 own1 = ivec4(0);\n"
    "    ivec4 own2 = ivec4(0);\n"
    "    ivec4 own3 = ivec4(0);\n"
    "    ivec4 bl = ivec4(0);\n"
    "    ivec4 br = ivec4(0);\n"
    "    int tmin = 1 << 20;\n"
    "    int bmax = -(1 << 20);\n"
    "    UNROLL for (int d = 0; d < NF; ++d) {\n"
    "        if (main_row && d >= NU) break;\n"
    "        int j = min(jA + d, jB);\n"
    "        ivec4 c = bar_at(j, n, row);\n"
    "        if (c.y > c.x) {\n"
    "            tmin = min(tmin, c.x);\n"
    "            bmax = max(bmax, c.y);\n"
    "        }\n"
    "        if (j == jF) own0 = c;\n"
    "        if (j == jF + 1) own1 = c;\n"
    "        if (j == jF + 2) own2 = c;\n"
    "        if (j == jF + 3) own3 = c;\n"
    "        if (d == 0) bl = c;\n"
    "        if (d == 1) br = c;\n"
    "    }\n"
    "    bool reach = yhi >= tmin - GROW && ylo <= bmax - 1 + GROW;\n"
    "    if (!reach) return vec4(0.0);\n"
    // THE BAND'S TWO CERTIFICATES (the head's THE TONE'S CERTIFICATES) over
    // the bars jF .. jF + eL + 1, eL the last own subcolumn's e (0, 1 or
    // 2): own0 and own1 always, own2 iff eL >= 1, own3 iff eL == 2 —
    // exactly the bars the own subcolumns' brackets use, all inside the
    // support (jF + eL + 1 <= jB), so each tested slot was written. FULL
    // where the inner of each holds the pixel; EMPTY where the pixel's rows
    // lie more than GROW subrows outside their existing inners' hull;
    // CROSSED, neither.
    "    int eL = int(floor(bar_u(4 * i + 3, x0, p))) - jF;\n"
    "    bool band_full = holds(own0.zw, ylo) && holds(own1.zw, ylo) &&\n"
    "                     (eL < 1 || holds(own2.zw, ylo)) &&\n"
    "                     (eL < 2 || holds(own3.zw, ylo));\n"
    "    ivec2 hc = hull_with(hull_with(ivec2(1 << 20, -(1 << 20)), own0.zw),\n"
    "                         own1.zw);\n"
    "    if (eL >= 1) hc = hull_with(hc, own2.zw);\n"
    "    if (eL >= 2) hc = hull_with(hc, own3.zw);\n"
    "    bool band_cross = !band_full && yhi >= hc.x - GROW &&\n"
    "                      ylo <= hc.y - 1 + GROW;\n"
    // THE OPAQUE INTERSECTION over the same bars' outers, by `holds`, the
    // band settled: the core's word where it is full, the ink's where it is
    // empty; the proof is the head's (the arm's order, (b), and the blend
    // arm's item 3).
    "    if (!band_cross && holds(own0.xy, ylo) && holds(own1.xy, ylo) &&\n"
    "        (eL < 1 || holds(own2.xy, ylo)) &&\n"
    "        (eL < 2 || holds(own3.xy, ylo))) {\n"
    "        return vec4(word_rgb(band_full ? v_words.y : v_words.x), 1.0);\n"
    "    }\n"
    // The pixel's own four subcolumns, past the discard: e the subcolumn's
    // lower bracket from jF, 0 .. 2 (the four span 3 / (4p) < 1.5 bars) —
    // another certifies nothing. THE BAND'S WORD, where the band is crossed,
    // is taken here, at the same brackets: the subcolumn's nibble full
    // where sub_full certifies it on the inner's tips, band_bits elsewhere.
    "    bool full = true;\n"
    "    uint wc = 0u;\n"
    "    UNROLL for (int m = 0; m < 4; ++m) {\n"
    "        float u = bar_u(4 * i + m, x0, p);\n"
    "        float fl = floor(u);\n"
    "        float f = u - fl;\n"
    "        int e = int(fl) - jF;\n"
    "        ivec4 a = (e == 0) ? own0 : ((e == 1) ? own1 : own2);\n"
    "        ivec4 b = (e == 0) ? own1 : ((e == 1) ? own2 : own3);\n"
    "        bool ok = e >= 0 && e <= 2;\n"
    "        bool near_a = f < 0.5;\n"
    "        bool core_a = f * p < 0.5;\n"
    "        bool core_b = (1.0 - f) * p <= 0.5;\n"
    "        if (full)\n"
    "            full = ok && sub_full(a.xy, b.xy, near_a, core_a, core_b, ylo);\n"
    "        if (band_cross) {\n"
    "            if (sub_full(a.zw, b.zw, near_a, core_a, core_b, ylo)) {\n"
    "                wc |= 15u << (4 * m);\n"
    "            } else {\n"
    "                int fq = int(floor(f * 256.0 + 0.5));\n"
    "                wc |= pix4(band_bits(a.zw, b.zw, fq, near_a, core_a,\n"
    "                                     core_b, k0)) << (4 * m);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "    if (full && !band_cross)\n"
    "        return vec4(word_rgb(band_full ? v_words.y : v_words.x), 1.0);\n"
    // THE OUTER'S WORD: the full pixel's, or THE ROAD's — the bases in the
    // one walk, the uniform arm's rolling pair, and the dilation.
    "    uint wo = 0xFFFFu;\n"
    "    if (!full) {\n"
    "        int jl = jA;\n"
    "        UNROLL for (int t = 0; t < NO; ++t) {\n"
    "            float u = bar_u(s0 + t, x0, p);\n"
    "            float fl = floor(u);\n"
    "            int j0 = int(fl);\n"
    "            if (j0 != jl) {\n"
    "                bl = br;\n"
    "                br = bar_at(j0 + 1, n, row);\n"
    "                jl = j0;\n"
    "            }\n"
    "            float f = u - fl;\n"
    "            int fq = int(floor(f * 256.0 + 0.5));\n"
    "            bool near_a = f < 0.5;\n"
    "            bool core_a = f * p < 0.5;\n"
    "            bool core_b = (1.0 - f) * p <= 0.5;\n"
    "            bases[t] = base_bits(bl.xy, br.xy, fq, near_a, core_a, core_b, k0);\n"
    "        }\n"
    "        wo = 0u;\n"
    "        UNROLL for (int m = 0; m < 4; ++m)\n"
    "            wo |= pix4(dilate(m + GROW)) << (4 * m);\n"
    "    }\n"
    "    int n_o = pop16(wo);\n"
    "    if (n_o == 0) return vec4(0.0);\n"
    "    int n_c = band_full ? n_o : pop16(wc & wo);\n"
    "    float cov_o = float(n_o) / 16.0;\n"
    "    float cov_c = float(n_c) / 16.0;\n"
    "    return vec4(word_rgb(v_words.x) * (cov_o - cov_c) +\n"
    "                word_rgb(v_words.y) * cov_c,\n"
    "                cov_o);\n"
    "}\n"
    "void draw_record() {\n"
    "    int px = int(gl_FragCoord.x);\n"
    "    int py = u_height - 1 - int(gl_FragCoord.y);\n"
    "    if (px < v_rect.x || px >= v_rect.x + v_rect.z ||\n"
    "        py < v_rect.y || py >= v_rect.y + v_rect.w) discard;\n"
    "    int kind = v_param.x;\n"
    // THE BLEND ARM (the head's blend arm paragraph; architect 2026-11-15):
    // a plate of weight under 1, the fade band's — A the uniform
    // picture of the main row, C that of the fine row (texture row
    // v_param.w, transform and count v_fine), each by rung_px — each the one
    // wave in its two tones, A's support NU bars and C's NF (the head's
    // blend arm, item 1) — and the pixel A + (C − A) · w in that form;
    // nothing where both are nothing. The uniform arm below, taken at
    // exactly 1, shares none of this text but the functions.
    "    if (kind == 1 && v_bars.w != 1.0) {\n"
    "        int i = px - v_rect.x;\n"
    "        int y = py - v_param.z;\n"
    "        vec4 A = rung_px(v_param.y, int(v_bars.z), v_bars.x, v_bars.y, i, y,\n"
    "                         true);\n"
    "        vec4 C = rung_px(v_param.w, int(v_fine.z), v_fine.x, v_fine.y, i, y,\n"
    "                         false);\n"
    "        if (A.a == 0.0 && C.a == 0.0) discard;\n"
    "        o_color = A + (C - A) * v_bars.w;\n"
    "        return;\n"
    "    }\n"
    "    if (kind == 1) {\n"
    "        int n = int(v_bars.z);\n"
    "        int row = v_param.y;\n"
    "        int i = px - v_rect.x;\n"
    "        int y = py - v_param.z;\n"
    "        int k0 = 4 * y - PIX0;\n"
    "        int ylo = 4 * y;\n"
    "        int yhi = ylo + 3;\n"
    // THE SUPPORT'S BARS (the head's fast paths): jA .. jB bracket the
    // subcolumns 4i − GROW .. 4i + 3 + GROW, and jF is the pixel's first
    // subcolumn's lower bracket. One branch-free loop fetches them, each
    // into the outer's hull — the shape asks nothing of the inner — the
    // three from jF kept for the pixel's own subcolumns; a repeat of jB
    // changes nothing.
    "        int s0 = 4 * i - GROW;\n"
    "        int jA = int(floor(bar_u(s0, v_bars.x, v_bars.y)));\n"
    "        int jB = int(floor(bar_u(s0 + NO - 1, v_bars.x, v_bars.y))) + 1;\n"
    "        int jF = int(floor(bar_u(4 * i, v_bars.x, v_bars.y)));\n"
    "        ivec4 own0 = ivec4(0);\n"
    "        ivec4 own1 = ivec4(0);\n"
    "        ivec4 own2 = ivec4(0);\n"
    // THE WALK'S SEEDS, bars jA and jA + 1: the loop's d = 0 and d = 1 fetch
    // exactly them — jB >= jA + 1 always (the last subcolumn's u is at
    // least the first's, so its j0 + 1 is at least jA + 1), so the clamp
    // leaves both, and NU >= 3 at every grow, so both are written.
    "        ivec4 bl = ivec4(0);\n"
    "        ivec4 br = ivec4(0);\n"
    "        int tmin = 1 << 20;\n"
    "        int bmax = -(1 << 20);\n"
    "        UNROLL for (int d = 0; d < NU; ++d) {\n"
    "            int j = min(jA + d, jB);\n"
    "            ivec4 c = bar_at(j, n, row);\n"
    "            if (c.y > c.x) {\n"
    "                tmin = min(tmin, c.x);\n"
    "                bmax = max(bmax, c.y);\n"
    "            }\n"
    "            if (j == jF) own0 = c;\n"
    "            if (j == jF + 1) own1 = c;\n"
    "            if (j == jF + 2) own2 = c;\n"
    "            if (d == 0) bl = c;\n"
    "            if (d == 1) br = c;\n"
    "        }\n"
    "        bool reach = yhi >= tmin - GROW && ylo <= bmax - 1 + GROW;\n"
    // The fast paths in the head's order: (a) the discard, by the outer's
    // reach alone; then the band's two certificates; (b) the opaque
    // intersection, by the own bars' outers, and (c) the full pixel by the
    // own subcolumns, each in the tone the band's certificates settle.
    "        if (!reach) discard;\n"
    // THE BAND'S TWO CERTIFICATES (the head's THE TONE'S CERTIFICATES), by
    // the three bars from jF, comparisons alone: FULL where the inner of
    // each holds the pixel — the own subcolumns' brackets are among them,
    // and a slot the loop above did not write is the zero texel, absent,
    // failing the test; EMPTY where the pixel's rows lie more than GROW
    // subrows outside their existing inners' hull; CROSSED, neither.
    "        bool band_full = holds(own0.zw, ylo) && holds(own1.zw, ylo) &&\n"
    "                         holds(own2.zw, ylo);\n"
    "        ivec2 hc = hull_with(hull_with(hull_with(\n"
    "            ivec2(1 << 20, -(1 << 20)), own0.zw), own1.zw), own2.zw);\n"
    "        bool band_cross = !band_full && yhi >= hc.x - GROW &&\n"
    "                          ylo <= hc.y - 1 + GROW;\n"
    // THE OPAQUE INTERSECTION (architect 2026-11-14), by `holds`, over the
    // three bars' outers from jF, before any own subcolumn is placed, the
    // band settled: the core's word where it is full, the ink's where it is
    // empty; the proof is the head's (the arm's order, (b)).
    "        if (!band_cross && holds(own0.xy, ylo) && holds(own1.xy, ylo) &&\n"
    "            holds(own2.xy, ylo)) {\n"
    "            o_color = vec4(word_rgb(band_full ? v_words.y : v_words.x), 1.0);\n"
    "            return;\n"
    "        }\n"
    // (c) The pixel's own four subcolumns: full where each is (sub_full, on
    // the outer's tips); e the subcolumn's lower bracket from jF, 0 or 1 at
    // a px or more a bar — another certifies nothing and takes the road.
    // They run past the discard alone (a bar that holds the pixel is in the
    // hull, so a pixel the bars do not reach is never full). THE BAND'S
    // WORD, where the band is crossed, is taken here, at the same brackets
    // (the head's THE TONE'S CERTIFICATES): the subcolumn's nibble full
    // where sub_full certifies it on the inner's tips, band_bits elsewhere.
    "        bool full = true;\n"
    "        uint wc = 0u;\n"
    "        UNROLL for (int m = 0; m < 4; ++m) {\n"
    "            float u = bar_u(4 * i + m, v_bars.x, v_bars.y);\n"
    "            float fl = floor(u);\n"
    "            float f = u - fl;\n"
    "            int e = int(fl) - jF;\n"
    "            ivec4 a = (e == 0) ? own0 : own1;\n"
    "            ivec4 b = (e == 0) ? own1 : own2;\n"
    "            bool ok = e == 0 || e == 1;\n"
    "            bool near_a = f < 0.5;\n"
    "            bool core_a = f * v_bars.y < 0.5;\n"
    "            bool core_b = (1.0 - f) * v_bars.y <= 0.5;\n"
    "            if (full)\n"
    "                full = ok && sub_full(a.xy, b.xy, near_a, core_a, core_b, ylo);\n"
    "            if (band_cross) {\n"
    "                if (sub_full(a.zw, b.zw, near_a, core_a, core_b, ylo)) {\n"
    "                    wc |= 15u << (4 * m);\n"
    "                } else {\n"
    "                    int fq = int(floor(f * 256.0 + 0.5));\n"
    "                    wc |= pix4(band_bits(a.zw, b.zw, fq, near_a, core_a,\n"
    "                                         core_b, k0)) << (4 * m);\n"
    "                }\n"
    "            }\n"
    "        }\n"
    "        if (full && !band_cross) {\n"
    "            o_color = vec4(word_rgb(band_full ? v_words.y : v_words.x), 1.0);\n"
    "            return;\n"
    "        }\n"
    // THE OUTER'S WORD: the full pixel's sixteen subcells with no base and
    // no dilation computed (the head's (d), the band crossed), or (e) THE
    // ROAD's: THE BASES over 4i − GROW .. 4i + 3 + GROW in ONE WALK (the
    // list program's cost paragraph) — the brackets a rolling pair of
    // texels, bl and br, seeded with bars jA and jA + 1 out of the
    // support's loop above, no fetch of their own; jl the left's index, on
    // a step the right becomes the left and one bar is fetched — each
    // subcolumn's base, the outer's, written at its constant index; then
    // the dilation at the pixel's four subcolumns (the bases' index m +
    // GROW) folded at once into the word (four pixel nibbles).
    "        uint wo = 0xFFFFu;\n"
    "        if (!full) {\n"
    "            int jl = jA;\n"
    "            UNROLL for (int t = 0; t < NO; ++t) {\n"
    "                float u = bar_u(s0 + t, v_bars.x, v_bars.y);\n"
    "                float fl = floor(u);\n"
    "                int j0 = int(fl);\n"
    "                if (j0 != jl) {\n"
    "                    bl = br;\n"
    "                    br = bar_at(j0 + 1, n, row);\n"
    "                    jl = j0;\n"
    "                }\n"
    "                float f = u - fl;\n"
    "                int fq = int(floor(f * 256.0 + 0.5));\n"
    "                bool near_a = f < 0.5;\n"
    "                bool core_a = f * v_bars.y < 0.5;\n"
    "                bool core_b = (1.0 - f) * v_bars.y <= 0.5;\n"
    "                bases[t] = base_bits(bl.xy, br.xy, fq, near_a, core_a, core_b, k0);\n"
    "            }\n"
    "            wo = 0u;\n"
    "            UNROLL for (int m = 0; m < 4; ++m)\n"
    "                wo |= pix4(dilate(m + GROW)) << (4 * m);\n"
    "        }\n"
    "        int n_o = pop16(wo);\n"
    "        if (n_o == 0) discard;\n"
    // THE COMPOSITE (the head's): the covered subcells in the band wear the
    // core, the rest the ink, premultiplied, the alpha the outer's
    // coverage; a band certified full needs no word of its own.
    "        int n_c = band_full ? n_o : pop16(wc & wo);\n"
    "        float cov_o = float(n_o) / 16.0;\n"
    "        float cov_c = float(n_c) / 16.0;\n"
    "        o_color = vec4(word_rgb(v_words.x) * (cov_o - cov_c) +\n"
    "                       word_rgb(v_words.y) * cov_c,\n"
    "                       cov_o);\n"
    "        return;\n"
    "    }\n"
    // THE TINT (the head's tint paragraph): the word at the whole-percent
    // alpha times the pixel's exact coverage by the record's real edges
    // (v_bars, from the rect's corner), premultiplied, for the blend to lay
    // over what lies beneath. Each statement is one operation of the head's
    // list, in its order.
    "    if (kind == 2) {\n"
    "        float lx = float(px - v_rect.x);\n"
    "        float ly = float(py - v_rect.y);\n"
    "        float cx = clamp(min(lx + 1.0, v_bars.z) - max(lx, v_bars.x),\n"
    "                         0.0, 1.0);\n"
    "        float cy = clamp(min(ly + 1.0, v_bars.w) - max(ly, v_bars.y),\n"
    "                         0.0, 1.0);\n"
    "        float a = (float(v_words.y) / 100.0) * (cx * cy);\n"
    "        o_color = vec4(word_rgb(v_words.x) * a, a);\n"
    "        return;\n"
    "    }\n"
    "    o_color = vec4(word_rgb(v_words.x), 1.0);\n"
    "}\n"
    // THE SCRIM (kListFragmentShader's THE SCRIM, the rule, the proof and the
    // cost): the same text, character for character (the static_assert after
    // the sources).
    "uniform vec4 u_scrim_places;\n"
    "uniform vec4 u_scrim;\n"
    "flat in int v_scrim;\n"
    "void main() {\n"
    "    draw_record();\n"
    "    if (v_scrim != 0) {\n"
    "        float x = floor(gl_FragCoord.x);\n"
    "        float x1 = x + 1.0;\n"
    "        float c = clamp(min(x1, u_scrim_places.y) - max(x, u_scrim_places.x),\n"
    "                        0.0, 1.0) +\n"
    "                  clamp(min(x1, u_scrim_places.w) - max(x, u_scrim_places.z),\n"
    "                        0.0, 1.0);\n"
    "        o_color.rgb = mix(o_color.rgb, u_scrim.rgb * o_color.a, u_scrim.a * c);\n"
    "    }\n"
    "}\n";


// THE SOURCE AT A GROW (the specialization rule, the head): a list
// literal — the list program's or the core program's — with the grow's
// digits at its one substitution point, GROW's definition.
constexpr std::string_view kGrowToken = "@GROW@";
constexpr bool has_one_substitution_point(std::string_view literal) {
    const std::size_t at = literal.find(kGrowToken);
    return at != std::string_view::npos &&
           literal.find(kGrowToken, at + kGrowToken.size()) ==
               std::string_view::npos;
}
static_assert(has_one_substitution_point(kListFragmentShader) &&
                  has_one_substitution_point(kListCoreFragmentShader),
              "each list fragment shader has exactly one substitution point");
// THE SCRIM'S SWITCH IS ONE TEXT (kListFragmentShader's THE SCRIM): each
// list literal ends with it, from its uniforms to the literal's end, and the
// two ends are the same characters.
constexpr std::string_view kScrimSwitchHead = "uniform vec4 u_scrim_places;";
constexpr std::string_view scrim_switch_text(std::string_view literal) {
    const std::size_t at = literal.find(kScrimSwitchHead);
    return at == std::string_view::npos ? std::string_view{}
                                        : literal.substr(at);
}
static_assert(!scrim_switch_text(kListFragmentShader).empty() &&
                  scrim_switch_text(kListFragmentShader) ==
                      scrim_switch_text(kListCoreFragmentShader),
              "the two list programs end with the same scrim switch");
std::string list_fragment_source(std::string_view literal, int grow) {
    assert(grow >= 0 && grow <= kWaveformGrowMaxQuarters);
    const std::size_t at = literal.find(kGrowToken);
    std::string source(literal.substr(0, at));
    source += std::to_string(grow);
    source += literal.substr(at + kGrowToken.size());
    return source;
}

// THE SHADER'S LITERALS ARE render.h's CONSTANTS: the shader is a string, so
// this is the binding. kWaveformSubcells is the 4 of `4 * y` and `4 * i`,
// the 0.25 and the 0.5 of a subcolumn's centre (bar_u), the pixel's nibble
// and the 16 of the coverage; EACH BOUND'S PITCH FLOOR IS ITS OWN (architect
// 2026-11-14). A RUNG'S OWN ROW'S, 1 px — half the switch width
// (kWaveformSwitchPx, render.h's waveform_bar_frames: a rung's own bars
// stand a px or more apart), the uniform row's and the fade band's main
// row's alike (architect 2026-12-09; kListFragmentShader's blend arm, item
// 1) — is what makes NU's (NO − 1) / 4 the support's span in bars (NO − 1
// quarter px at a px or more a bar) for both, keeps the pixel's own
// subcolumns' brackets within the three bars from jF, and lets the
// uniform arm's brackets roll one bar a step. THE FADE BAND'S FINE ROW'S,
// 1/2 px — half the fade's start (kWaveformFadeHundredths, render.h, one
// device px, the floor: the fine row is drawn at half the main rung's
// pitch, which is over the start there, render.h's waveform_fade_band;
// architect 2026-11-14) — is what
// makes rung_px's NF = GROW + 4 its support (the span under GROW + 1.5
// bars over 1/2 px a bar; architect 2026-11-15), keeps the pixel's
// own subcolumns' brackets within the four bars from jF, and lets its
// brackets roll one bar a step; the grow's disc is GROW's
// (disc_rows: the largest g with g² + dx² <= r², the level the Horner
// scheme selects), its top kWaveformGrowMaxQuarters = 8 what the one
// 32-bit window and the pixel's seat in it, PIX0 = 14, were sized for —
// THE WINDOW HOLDS THE GROW'S 2 PX ALONE (nothing erodes: the plate draws
// no outline): the dilated masks are honest on bits GROW
// .. 31 − GROW, which hold the pixel's bits 14 .. 17 at the top grow.
constexpr int disc_rows(int r, int dx) {
    int g = 0;
    while ((g + 1) * (g + 1) + dx * dx <= r * r) ++g;
    return g;
}
constexpr int kPlatePixelBit = 14;
static_assert(kWaveformSubcells == 4,
              "kListFragmentShader spells the 4x grid as literals");
static_assert(kWaveformGrowMaxQuarters <= kPlatePixelBit &&
                  kPlatePixelBit + kWaveformSubcells +
                          kWaveformGrowMaxQuarters <=
                      32,
              "kListFragmentShader's one-word window holds the pixel's "
              "subrows honestly at the grow's top");
static_assert(disc_rows(kWaveformGrowMaxQuarters, kWaveformGrowMaxQuarters) == 0,
              "the dilation's Horner scheme ends with no final grow: g(r) = 0");
static_assert(kWaveformSwitchPx == 2,
              "kListFragmentShader's NU (the uniform arm's support and "
              "rung_px's main row's), the uniform arm's three own bars "
              "and its rolling brackets spell a rung's own row's least "
              "pitch, half the plate's switch width, as 1 px");
static_assert(kWaveformFadeHundredths >= 100,
              "kListFragmentShader's NF, rung_px's four own bars and its "
              "rolling brackets spell the fine row's least pitch, half the "
              "fade's start at its floor, as 1/2 px");
// THE RECORDS' KINDS ARE THE SHADERS' LITERALS (GuiCanvasKind,
// canvas_sink.h): kListFragmentShader and kListCoreFragmentShader take
// their plate arms at `kind == 1`
// and the tint's at `kind == 2`, a rect's the fall-through — and the tint's
// four edges fill the float attribute the plate's main row rides
// (CanvasInstance below).
static_assert(static_cast<int>(GuiCanvasKind::Rect) == 0 &&
                  static_cast<int>(GuiCanvasKind::Plate) == 1 &&
                  static_cast<int>(GuiCanvasKind::Tint) == 2,
              "the list shaders spell the records' kinds as literals");
static_assert(sizeof(GuiCanvasPrimitive::edges) == 4 * sizeof(float),
              "a tint's edges are the four floats of the instance's bars "
              "attribute");
// THE SCRIM'S FLAG RIDES THE KIND'S INTEGER (CanvasInstance's param[0]):
// the bit kListVertexShader reads as `(a_param.x >> 8) & 1`, above the low
// byte it reads as the kind.
constexpr int kScrimFlagBit = 1 << 8;
static_assert(static_cast<int>(GuiCanvasKind::Tint) < 256,
              "the kinds fit the low byte the vertex shader keeps");

// THE SLIDE PASS'S PROGRAM (architect 2026-12-03; canvas_scroll.h's THE
// SLIDE; the pass at present_frame's THE SLIDE PASS): the texture triangle's
// vertex shader over the whole viewport. u_live is the live target (the
// frame as drawn this frame, on unit 3), u_still the still's (unit 4);
// u_rect the canvas column in GL window px (x, y of its lower left corner,
// width, height), u_axis 0 along x and 1 along y, u_offsets the still's and
// the live panel's offsets along the axis IN GL WINDOW PX (x the still's, y
// the live's: the list's surface offsets, negated along y, GL's rows running
// up). OUTSIDE THE RECT the live target's own texel is placed, never
// filtered, so every other row is the frame's bytes. INSIDE IT each pixel is
// ONE of three things by its place along the axis, measured from the rect's
// near edge at the pixel's center: THE LOWER PANEL'S TEXEL (the lesser GL
// offset's) where the place less its offset is 0 or more and the pixel
// stands before THE SEAM, THE UPPER PANEL'S where the place less its
// offset is under L and the pixel stands at the seam or past it, else THE
// GROUND'S TONE, written as the
// list's words are (k / 255 per channel, alpha 1): ALONG X, the tone of the
// pixel's row, the lane's word over the surface rows above u_lane_end and the
// waveform's ground's word from it down, the panels' own rows continued
// across the gap; ALONG Y, THE TONE OF THE PANEL EDGE THE GAP ADJOINS — the
// two panels stand edge to edge, one length apart, so a gap pixel lies
// either above both (GL's place at or past the lower panel's start, the
// lesser offset) and adjoins a panel's top edge, the lane, or below both and
// adjoins a panel's foot, the waveform: the lane's word above, the ground's
// below (architect 2026-12-03, Source above Target; the gap's rows lie past
// the panel's end, so its row says nothing of the picture it adjoins).
// THE SEAM (architect 2026-12-09): u_seam, the index along the axis, from
// the rect's near edge in GL, of the first pixel whose center stands at or
// past the place the panels meet — ceil(E − 1/2), E that place in GL's
// direction, taken in double on the CPU from the list's `seam` (the greater
// offset's double, before either offset was rounded: GuiCanvasDrawList::
// Slide; present_frame's THE SLIDE PASS turns it to GL's rows along y). THE
// TWO PANELS SHARE IT: a pixel before it is the lower panel's or nothing,
// one at it or past it the upper's or nothing, so a pixel center between
// the panels' two outer ends — the lower's start and the upper's end, each
// tested by its own panel's offset as before — is EXACTLY ONE PANEL'S. Two
// offsets rounded to float apart cannot leave the meeting pixel to neither
// panel (the ground showing through, a column or a row a frame) nor give
// it to both; each panel's own offset still places its texels (on_live,
// on_still), and a center a rounding past its panel's edge reads that
// edge's texel by the clamp. Which panel is the upper is the offsets' order,
// a length apart, which a float keeps.
// A PANEL IS SAMPLED AT ITS EXACT PLACE: in the pixel's
// own row (or column, along y), clamped into the panel's own texels and
// LINEAR between the two beside it, the stretch pass's sampling (its
// SkFilterMode::kLinear), so a whole offset reads each texel's bytes
// exactly and a real one mixes two. ONE FETCH A PIXEL, two taps where it
// samples between texels.
constexpr const char* kSlideFragmentShader =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "uniform highp sampler2D u_live;\n"
    "uniform highp sampler2D u_still;\n"
    "uniform vec4 u_rect;\n"
    "uniform int u_axis;\n"
    "uniform vec2 u_offsets;\n"
    "uniform int u_seam;\n"
    "uniform int u_height;\n"
    "uniform int u_lane_end;\n"
    "uniform uint u_lane;\n"
    "uniform uint u_ground;\n"
    "out vec4 o_color;\n"
    "vec3 word_rgb(uint w) {\n"
    "    return vec3(float((w >> 16u) & 255u), float((w >> 8u) & 255u),\n"
    "                float(w & 255u)) / 255.0;\n"
    "}\n"
    "vec3 panel(highp sampler2D s, ivec2 pixel, float u, float len, int first) {\n"
    "    float texel = clamp(u, 0.5, len - 0.5) - 0.5;\n"
    "    float lo = floor(texel);\n"
    "    int i0 = first + int(lo);\n"
    "    int i1 = min(i0 + 1, first + int(len) - 1);\n"
    "    ivec2 a = pixel;\n"
    "    ivec2 b = pixel;\n"
    "    if (u_axis == 0) {\n"
    "        a.x = i0;\n"
    "        b.x = i1;\n"
    "    } else {\n"
    "        a.y = i0;\n"
    "        b.y = i1;\n"
    "    }\n"
    "    return mix(texelFetch(s, a, 0).rgb, texelFetch(s, b, 0).rgb,\n"
    "               texel - lo);\n"
    "}\n"
    "void main() {\n"
    "    ivec2 pixel = ivec2(gl_FragCoord.xy);\n"
    "    vec2 local = gl_FragCoord.xy - u_rect.xy;\n"
    "    if (local.x < 0.0 || local.y < 0.0 ||\n"
    "        local.x >= u_rect.z || local.y >= u_rect.w) {\n"
    "        o_color = vec4(texelFetch(u_live, pixel, 0).rgb, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    float place = u_axis == 0 ? local.x : local.y;\n"
    "    float len   = u_axis == 0 ? u_rect.z : u_rect.w;\n"
    "    int   first = u_axis == 0 ? int(u_rect.x) : int(u_rect.y);\n"
    "    float on_live  = place - u_offsets.y;\n"
    "    float on_still = place - u_offsets.x;\n"
    "    bool  upper      = int(place) >= u_seam;\n"
    "    bool  live_upper = u_offsets.y > u_offsets.x;\n"
    "    if (upper == live_upper && (upper ? on_live < len : on_live >= 0.0)) {\n"
    "        o_color = vec4(panel(u_live, pixel, on_live, len, first), 1.0);\n"
    "        return;\n"
    "    }\n"
    "    if (upper != live_upper && (upper ? on_still < len : on_still >= 0.0)) {\n"
    "        o_color = vec4(panel(u_still, pixel, on_still, len, first), 1.0);\n"
    "        return;\n"
    "    }\n"
    "    bool lane = u_axis == 0\n"
    "        ? u_height - 1 - pixel.y < u_lane_end\n"
    "        : place >= min(u_offsets.x, u_offsets.y);\n"
    "    o_color = vec4(word_rgb(lane ? u_lane : u_ground), 1.0);\n"
    "}\n";

// THE FADE PASS'S PROGRAM (architect 2026-12-06; canvas_scroll.h's THE FADE;
// the pass at present_frame's THE FADE PASS): the texture triangle's vertex
// shader over the whole viewport. u_live is the live target (the frame as
// drawn this frame, on unit 3); u_rect the canvas column in GL window px (x,
// y of its lower left corner, width, height); u_alpha the incoming picture's
// alpha. OUTSIDE THE RECT the live target's own texel is placed, so every
// other row is the frame's bytes. INSIDE IT each pixel is THE PLAIN GROUND
// OF ITS ROW MIXED TOWARD THE LIVE TARGET'S TEXEL BY u_alpha, in the
// window's byte space as every blend of the canvas is (the stored values
// mixed as they stand, no conversion): the ground (`ground`: the lane's word
// over the surface rows above u_lane_end and the waveform's ground's from it
// down, the words the slide's gap shows along x and the empty page's own,
// written as the list's words are, k / 255 per channel); mix(g, x, 0) is g
// and mix(g, x, 1) is x exactly. ONE FETCH A PIXEL, never filtered: the
// picture stands still.
constexpr const char* kFadeFragmentShader =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "uniform highp sampler2D u_live;\n"
    "uniform vec4 u_rect;\n"
    "uniform float u_alpha;\n"
    "uniform int u_height;\n"
    "uniform int u_lane_end;\n"
    "uniform uint u_lane;\n"
    "uniform uint u_ground;\n"
    "out vec4 o_color;\n"
    "vec3 word_rgb(uint w) {\n"
    "    return vec3(float((w >> 16u) & 255u), float((w >> 8u) & 255u),\n"
    "                float(w & 255u)) / 255.0;\n"
    "}\n"
    "vec3 ground(ivec2 pixel) {\n"
    "    return word_rgb(u_height - 1 - pixel.y < u_lane_end ? u_lane\n"
    "                                                        : u_ground);\n"
    "}\n"
    "void main() {\n"
    "    ivec2 pixel = ivec2(gl_FragCoord.xy);\n"
    "    vec3 live = texelFetch(u_live, pixel, 0).rgb;\n"
    "    vec2 local = gl_FragCoord.xy - u_rect.xy;\n"
    "    if (local.x < 0.0 || local.y < 0.0 ||\n"
    "        local.x >= u_rect.z || local.y >= u_rect.w) {\n"
    "        o_color = vec4(live, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    o_color = vec4(mix(ground(pixel), live, u_alpha), 1.0);\n"
    "}\n";

// One list record as the instance attributes read it: the rect (location
// 0), {kind, period, origin, fine row} (location 1: the kind's integer
// carrying the record's `under_scrim` as kScrimFlagBit, `period` re-pointed
// at the plate's texture row, the fourth its fine row's in the fade band, 0
// elsewhere), {word, word2} (location 2), every coordinate in surface px
// (the GUI's own px: the app paints no window frame, so
// the two are one), THE PLATE'S BARS (location 3, floats; architect
// 2026-11-14): {x, pitch, bars, weight} — the main row's
// first bar's centre in device px from the rect's left edge, its bars'
// pitch in device px, its bar count and the plate's weight
// (GuiCanvasPrimitive's bars_x0, bars_pitch, bars and bars_weight) — on A
// TINT THE SAME FOUR FLOATS ARE ITS REAL EDGES {x0, y0, x1, y1} in device px
// from the rect's corner (architect 2026-11-14;
// GuiCanvasPrimitive's edges), and zero on a rect — and THE FINE ROW
// (location 4, floats; architect 2026-11-15, the two-picture
// blend): {x, pitch, bars, 0}, the fade band's fine row's own transform
// and count (GuiCanvasPrimitive's bars2_x0, bars2_pitch and bars2), zero on
// every other record. 72 bytes: rect at 0, param at 16, words at 32, bars
// at 40, fine at 56.
struct CanvasInstance {
    GLint   rect[4];
    GLint   param[4];
    GLuint  words[2];
    GLfloat bars[4];
    GLfloat fine[4];
};
static_assert(sizeof(CanvasInstance) == 72 &&
                  offsetof(CanvasInstance, bars) == 40 &&
                  offsetof(CanvasInstance, fine) == 56,
              "the instance layout the attribute pointers name");

GLuint compile_canvas_shader(const GuiGlCanvasHost& host, GLenum kind,
                             const char* source) {
    const GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &source, nullptr);
    glCompileShader(s);
    GLint ok = GL_FALSE;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char info[1024] = {};
        glGetShaderInfoLog(s, static_cast<GLsizei>(sizeof(info)), nullptr,
                           info);
        char line[1152];
        std::snprintf(line, sizeof(line),
                      "the GL canvas: the %s shader failed to compile: %s",
                      kind == GL_VERTEX_SHADER ? "vertex" : "fragment", info);
        canvas_fatal(host, line);
    }
    return s;
}

// Link a program from two shader sources; a failure is fatal, the canvas
// program's rule (every program, ensure_programs).
GLuint link_canvas_program(const GuiGlCanvasHost& host, const char* vs_source,
                           const char* fs_source) {
    const GLuint vs = compile_canvas_shader(host, GL_VERTEX_SHADER, vs_source);
    const GLuint fs =
        compile_canvas_shader(host, GL_FRAGMENT_SHADER, fs_source);
    const GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        char info[1024] = {};
        glGetProgramInfoLog(prog, static_cast<GLsizei>(sizeof(info)), nullptr,
                            info);
        char line[1152];
        std::snprintf(line, sizeof(line),
                      "the GL canvas: a program failed to link: %s", info);
        canvas_fatal(host, line);
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

} // namespace

// THE LIST PROGRAMS AT A GROW (the declaration's rule, gl_canvas.h): the
// list program and the core program (THE TWO PROGRAMS,
// kListCoreFragmentShader's head), each its specialized source linked, its
// sampler on unit 1 and its two uniforms; the grow kept beside them as the
// key present_frame compares.
void GuiGlCanvas::build_list_program(int grow) {
    const auto build = [&](const char* literal, unsigned int& program,
                           int& size_uniform, int& height_uniform,
                           int& scrim_places_uniform, int& scrim_uniform) {
        const std::string source = list_fragment_source(literal, grow);
        const GLuint prog =
            link_canvas_program(host_, kListVertexShader, source.c_str());
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "u_columns"), 1);
        size_uniform   = glGetUniformLocation(prog, "u_size");
        height_uniform = glGetUniformLocation(prog, "u_height");
        scrim_places_uniform = glGetUniformLocation(prog, "u_scrim_places");
        scrim_uniform  = glGetUniformLocation(prog, "u_scrim");
        program        = prog;
    };
    build(kListFragmentShader, list_program_, list_size_uniform_,
          list_height_uniform_, list_scrim_places_uniform_,
          list_scrim_uniform_);
    build(kListCoreFragmentShader, core_program_, core_size_uniform_,
          core_height_uniform_, core_scrim_places_uniform_,
          core_scrim_uniform_);
    list_program_grow_ = grow;
}

// THE CONTEXT'S FIXED STATE, set at each make current (the platform's
// surface road calls it right after its make current): nothing dithers or
// tests, and THE BLEND IS OFF AT REST — its function set once here, the
// premultiplied source-over the plate's fringe and the tint need
// (kListFragmentShader's composite and tint arm), and enabled for the canvas list's draw (present_frame,
// 2026-10-30) alone — so a texel and an opaque list word reach the
// framebuffer as written.
void GuiGlCanvas::bind_fixed_state() {
    glDisable(GL_DITHER);
    glDisable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquation(GL_FUNC_ADD);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
}

// THE SIX PROGRAMS, built at the first make current and kept with the
// context.
void GuiGlCanvas::ensure_programs() {
    // THE GPU'S TEXTURE LIMIT (architect 2026-12-11), asked once, here,
    // where the context's canvas state is first made, ahead of every
    // allocation (this function runs before the first ensure_texture), and
    // held with the context (forget clears it). ES 3.0 guarantees 2048
    // alone; the two textures whose size is decided here are checked
    // against it at their allocations (check_texture_size), and the
    // offscreen frames' targets, which follow the surface at the
    // backbuffer's already checked size, are covered by that check.
    if (max_texture_size_ <= 0) {
        GLint limit = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
        max_texture_size_ = limit;
    }
    if (!program_) {
        const GLuint prog =
            link_canvas_program(host_, kCanvasVertexShader,
                                kCanvasFragmentShader);
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "u_tex"), 0);
        height_uniform_ = glGetUniformLocation(prog, "u_height");
        program_ = prog;
    }
    // THE CANVAS LIST'S OBJECTS (2026-10-13; kListVertexShader's head): the
    // list program and the core program (THE TWO PROGRAMS,
    // kListCoreFragmentShader's head) — at the plate's construction grow
    // (kWaveformGrowQuartersAtDesignDensity, the grow drawn at density
    // 2.0, render.h's THE GROW); a list at another grow has them
    // rebuilt at its first draw (present_frame, build_list_program) — their
    // own vertex array — the instance attributes never touch
    // the default one the texture triangle draws from — over one instance
    // buffer (three integer attributes and two float ones — the plate's
    // bars or a tint's edges, and the fade band's fine row —
    // CanvasInstance), and the plate's bounds texture on
    // unit 1 (GL_RG16I or, under the core program, GL_RGBA16I: upload_list's
    // layouts, NEAREST: an integer texture with a filtering minifier is
    // incomplete), seeded 1 x 1 in the list program's layout so the sampler
    // is complete before the first plate, its capacity grown and its layout
    // set by the first pack (upload_list).
    if (!list_program_) {
        build_list_program(kWaveformGrowQuartersAtDesignDensity);
        glGenVertexArrays(1, &list_vao_);
        glGenBuffers(1, &list_vbo_);
        glBindVertexArray(list_vao_);
        glBindBuffer(GL_ARRAY_BUFFER, list_vbo_);
        const GLsizei stride = static_cast<GLsizei>(sizeof(CanvasInstance));
        glVertexAttribIPointer(0, 4, GL_INT, stride,
            reinterpret_cast<const void*>(offsetof(CanvasInstance, rect)));
        glVertexAttribIPointer(1, 4, GL_INT, stride,
            reinterpret_cast<const void*>(offsetof(CanvasInstance, param)));
        glVertexAttribIPointer(2, 2, GL_UNSIGNED_INT, stride,
            reinterpret_cast<const void*>(offsetof(CanvasInstance, words)));
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(CanvasInstance, bars)));
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void*>(offsetof(CanvasInstance, fine)));
        for (GLuint loc = 0; loc < 5; ++loc) {
            glEnableVertexAttribArray(loc);
            glVertexAttribDivisor(loc, 1);
        }
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glGenTextures(1, &columns_texture_);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, columns_texture_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        const GLshort seed[2] = {};
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16I, 1, 1, 0, GL_RG_INTEGER,
                     GL_SHORT, seed);
        columns_w_ = 1;
        columns_h_ = 1;
        columns_core_ = false;
        // The seed is no upload: the first plate packs whatever its key.
        columns_uploaded_ = false;
        glActiveTexture(GL_TEXTURE0);
    }
    // THE STRETCH PROGRAM (architect 2026-11-29; kStretchFragmentShader's
    // head, stretch_mapping.h): the texture triangle's vertex shader, its
    // sampler on unit 3, HWUI's interpolation strength set once (a constant
    // of the mapping), the rest of its uniforms each stretched frame's
    // (present_frame's THE STRETCH PASS). Built here with the others so
    // a shader this driver refuses stops the launch, never the first pull at
    // a wall; its target is the first stretched frame's (ensure_frame_target).
    if (!stretch_program_) {
        const GLuint prog = link_canvas_program(host_, kCanvasVertexShader,
                                                kStretchFragmentShader);
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "u_frame"), 3);
        glUniform1f(glGetUniformLocation(prog, "uInterpolationStrength"),
                    kStretchInterpolationStrength);
        stretch_rect_uniform_ = glGetUniformLocation(prog, "u_rect");
        stretch_overscroll_uniform_ =
            glGetUniformLocation(prog, "uOverscrollX");
        stretch_affected_uniform_ =
            glGetUniformLocation(prog, "uStretchAffectedDistX");
        stretch_distance_uniform_ =
            glGetUniformLocation(prog, "uDistanceStretchedX");
        stretch_inverse_uniform_ =
            glGetUniformLocation(prog, "uInverseDistanceStretchedX");
        stretch_diff_uniform_ = glGetUniformLocation(prog, "uDistDiffX");
        stretch_viewport_uniform_ =
            glGetUniformLocation(prog, "viewportWidth");
        stretch_give_uniform_     = glGetUniformLocation(prog, "u_give_inverse");
        stretch_pivot_uniform_    = glGetUniformLocation(prog, "u_pivot");
        stretch_height_uniform_   = glGetUniformLocation(prog, "u_height");
        stretch_lane_end_uniform_ = glGetUniformLocation(prog, "u_lane_end");
        stretch_lane_uniform_     = glGetUniformLocation(prog, "u_lane");
        stretch_ground_uniform_   = glGetUniformLocation(prog, "u_ground");
        stretch_program_ = prog;
    }
    // THE SLIDE PROGRAM (architect 2026-12-03; kSlideFragmentShader's head):
    // the texture triangle's vertex shader, its live sampler on unit 3 and
    // its still's on unit 4, the rest of its uniforms each sliding frame's
    // (present_frame's THE SLIDE PASS). Built here with the others, so a
    // shader this driver refuses stops the launch, never the first tab
    // switch.
    if (!slide_program_) {
        const GLuint prog = link_canvas_program(host_, kCanvasVertexShader,
                                                kSlideFragmentShader);
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "u_live"), 3);
        glUniform1i(glGetUniformLocation(prog, "u_still"), 4);
        slide_rect_uniform_     = glGetUniformLocation(prog, "u_rect");
        slide_axis_uniform_     = glGetUniformLocation(prog, "u_axis");
        slide_offsets_uniform_  = glGetUniformLocation(prog, "u_offsets");
        slide_seam_uniform_     = glGetUniformLocation(prog, "u_seam");
        slide_height_uniform_   = glGetUniformLocation(prog, "u_height");
        slide_lane_end_uniform_ = glGetUniformLocation(prog, "u_lane_end");
        slide_lane_uniform_     = glGetUniformLocation(prog, "u_lane");
        slide_ground_uniform_   = glGetUniformLocation(prog, "u_ground");
        slide_program_ = prog;
    }
    // THE FADE PROGRAM (architect 2026-12-06; kFadeFragmentShader's head):
    // the texture triangle's vertex shader, its live sampler on unit 3, the
    // rest of its uniforms each fading frame's
    // (present_frame's THE FADE
    // PASS). Built here with the others, so a shader this driver refuses
    // stops the launch, never the first fade.
    if (!fade_program_) {
        const GLuint prog = link_canvas_program(host_, kCanvasVertexShader,
                                                kFadeFragmentShader);
        glUseProgram(prog);
        glUniform1i(glGetUniformLocation(prog, "u_live"), 3);
        fade_rect_uniform_     = glGetUniformLocation(prog, "u_rect");
        fade_alpha_uniform_    = glGetUniformLocation(prog, "u_alpha");
        fade_height_uniform_   = glGetUniformLocation(prog, "u_height");
        fade_lane_end_uniform_ = glGetUniformLocation(prog, "u_lane_end");
        fade_lane_uniform_     = glGetUniformLocation(prog, "u_lane");
        fade_ground_uniform_   = glGetUniformLocation(prog, "u_ground");
        fade_program_ = prog;
    }
}

// THE OFFSCREEN FRAMES' TARGETS (architect 2026-11-29, the stretch;
// 2026-12-03, the slide; gl_canvas.h's THE OFFSCREEN FRAMES' TWO TARGETS):
// target `which`, one GL_RGBA8 texture of the backbuffer's size, immutable
// storage, one level, NEAREST both ways (the passes read it with texelFetch
// alone), under a framebuffer of its own — made at the first frame that
// needs it and remade when the size moves, kept otherwise; a remade target
// holds nothing, so what the slide held in it is forgotten. RGBA8 is
// color-renderable in GLES 3.0, so an incomplete framebuffer is a failure of
// the setup and fatal like every other (canvas_fatal).
void GuiGlCanvas::ensure_frame_target(int which) {
    FrameTarget& t = targets_[which];
    if (t.fbo && t.w == texture_w_ && t.h == texture_h_) return;
    if (t.texture) glDeleteTextures(1, &t.texture);
    if (!t.fbo) glGenFramebuffers(1, &t.fbo);
    glGenTextures(1, &t.texture);
    glActiveTexture(which == live_target_ ? GL_TEXTURE3 : GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, t.texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, texture_w_, texture_h_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, t.texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        canvas_fatal(host_, "the GL canvas: an offscreen frame's framebuffer "
                            "is incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    t.w = texture_w_;
    t.h = texture_h_;
    if (which == live_target_) live_target_id_ = 0;
    else                       still_id_ = 0;
}

// A TEXTURE PAST THE GPU'S LIMIT IS FATAL (architect 2026-12-11; the limit
// at ensure_programs): asked at the two allocations that grow with the
// surface — the backbuffer's texture (ensure_texture) and the plate's bounds
// texture, as wide as its widest row of bars (up to 2 x (W + 6), W the
// plate's width in device px) rounded up to its capacity step (upload_list;
// 5120 on this tablet) — before the allocation. The live and still frame
// targets (ensure_frame_target) follow the surface too, but at the
// backbuffer's texture's own size (texture_w_ x texture_h_), already checked
// here, so this check covers their extents. A texture over the limit would
// fail with a GL error nothing reads and leave the canvas empty, so a
// program that cannot draw refuses with its reason: one line naming the
// need and the limit, the init tripwires' class (no clamp, no fallback).
void GuiGlCanvas::check_texture_size(const char* what, int w, int h) const {
    if (w <= max_texture_size_ && h <= max_texture_size_) return;
    char line[256];
    std::snprintf(line, sizeof(line),
                  "the GL canvas: %s needs %d x %d texels, past the GPU's "
                  "limit of %d (GL_MAX_TEXTURE_SIZE)",
                  what, w, h, max_texture_size_);
    canvas_fatal(host_, line);
}

// THE CANVAS TEXTURE FOLLOWS THE BACKBUFFER: one GL_RGBA8 texture of its
// size, immutable storage, one level, NEAREST both ways (texelFetch reads no
// filter; the parameters keep the texture plainly complete), remade when the
// size moves. Its content is the backbuffer's as uploaded by damage rect
// (present_frame); a remade texture is filled by the full damage every
// adoption declares, the adoption being the one road a size moves by. Asked
// with the context current on a surface (the platform's backbuffer, after
// its surface is made: ensure_backbuffer, platform_android.cpp).
void GuiGlCanvas::ensure_texture(int w, int h) {
    if (texture_ && texture_w_ == w && texture_h_ == h)
        return;
    check_texture_size("the backbuffer's texture", w, h);
    if (texture_) glDeleteTextures(1, &texture_);
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    texture_w_ = w;
    texture_h_ = h;
    // A remade texture holds nothing: its first upload walk sends every
    // damage rect whole, the canvas's clip included (present_frame's upload
    // rule), and no frame drawn on it can be drawn again (THE SLIDE'S STILL).
    upload_seeded_ = false;
    last_draw_     = FrameDraw{};
}

// THE FRAME (2026-10-13; the design record is
// docs/engineering/gpu_canvas_2026_10.md), between the platform's surface
// check and its swap (GuiPlatform::present, platform_android.cpp). It reads
// THE PLATFORM'S DAMAGE LIST ITSELF, the rects its paint pass just painted,
// and is that list's one upload walk.
//
// THE UPLOAD: every rect of the damage, clamped to the backbuffer, goes into
// the texture at its own place, sourced in place from the cairo surface
// (GL_UNPACK_ROW_LENGTH = cairo's stride in pixels, the pointer at the
// rect's first word; GL_UNPACK_ALIGNMENT 4, cairo's stride being a
// multiple of 4) as GL_RGBA bytes — cairo's B,G,R,A, swizzled by the
// shader. The texture therefore holds the backbuffer whole: every pixel
// the backbuffer changes is in a painted rect, and a failed swap keeps the
// damage for the next frame (the platform's paint pass keeps it), so the
// rect goes up again.
// LESS THE CANVAS (2026-10-13, the canvas sink, canvas_sink.h): each
// damage rect goes up MINUS the frame's canvas clip (the list's clip,
// the GUI's waveform_area, the canvas paint area — the platform computes no
// GUI geometry), split into up to four rects, because the backbuffer holds
// nothing there but zeros the texture already holds (on_redraw's CLEAR: the
// area is cleared, or known clear). THE WHOLE RECT GOES UP when the clip
// differs from the last walk's (the surface's size moved, and texels it
// uploaded now lie inside the clip) and at the first walk on a remade
// texture (no texel is known yet). So every texel inside the clip is the
// backbuffer's: 0.
//
// THE DRAW: the canvas list first, then the texture over it. THE LIST
// (kListVertexShader's head; GuiCanvasPrimitive, canvas_sink.h): its
// records as instances in list order, one instanced draw, the scissor
// the canvas clip, UNDER THE BLEND (GL_BLEND enabled for this draw alone
// and disabled after, its function the fixed state's premultiplied
// source-over, bind_fixed_state): the plate's antialiased fringe blends
// with the ground drawn before it, a tint blends over what
// lies beneath by its percent and each pixel's coverage (a line at its
// exact place, the sweep highlight; architect 2026-11-14), and
// every pixel written at alpha 1 — an opaque rect's, a tint's at 100
// percent where it covers the pixel whole — lands exactly as it would
// unblended (2026-10-30) — its
// instances re-made only when the list's generation moved, and the plate's
// bounds texture, inside that, only when the plate's key moved
// (upload_list). THE TEXTURE: one full-surface
// triangle over the surface's own viewport, the fragment shader placing
// each texel at its pixel and DISCARDING an alpha-0 one, so the canvas
// shows wherever the backbuffer's interior is clear and every other
// pixel is the backbuffer's (kCanvasFragmentShader), unblended — on a
// list's frame drawn outside the clip alone, where every texel inside
// would discard (draw_texture, the proof there). The frame is
// cleared first, opaque — black, or the ground's word where the list's
// ground record goes into the clear (upload_list's THE GROUND IN THE
// CLEAR): with discards a pixel neither draw writes would otherwise hold
// a recycled buffer's bytes, though by the invariant none exists (the
// list's first record is the canvas's ground, over the whole clip, and
// every texel outside it is opaque).
// THE PICTURE IS THE BACKBUFFER'S BYTES EXACTLY outside the clip: an 8-bit
// UNORM texel
// fetched without a filter round-trips to the same 8-bit value in the
// RGBA8 framebuffer, dithering is off, the texture's draw is unblended, and
// the framebuffer is plain RGBA (the window surface's default colorspace
// encodes nothing — never an sRGB framebuffer, which is what makes the plate's blend the
// byte-space blend ruled); inside the clip it is the list's words, each a
// lane pixel's bytes for its color by the sink's construction, on the
// plate's fringe their coverage blend, and under a tint the blend toward
// its word (kListFragmentShader).
//
// THE WHOLE DRAW (architect 2026-11-16; the platform's half,
// the plain swap, at GuiPlatform::present): EVERY FRAME IS DRAWN WHOLE —
// the clear, the list under the clip's scissor, the texture
// over the rest of the surface (the whole of it on a frame with no list;
// draw_texture) — whatever its damage, so every presented frame
// is the whole picture of the frame's state and no pixel of the acquired
// buffer is an earlier frame's. THE DAMAGE NARROWS THE UPLOAD ALONE (the
// texture is persistent: a texel no damage named is already the
// backbuffer's). THE DAMAGE CONTRACT STILL BINDS (canvas_sink.h's head):
// damage is what invites a frame, so a GPU-visible change owes damage to
// be shown at all; an undeclared one shows with the next presented frame,
// whole.
// ON A FRAME WITH NO STRETCH, NO SLIDE AND NO FADE, DRAWN INTO THE WINDOW'S
// OWN BUFFER, NO OFFSCREEN FRAME (THE STRETCH PASS, THE SLIDE PASS and THE
// FADE PASS below the three exceptions; architect
// 2026-11-15: "my leaning is to make use of the additional headroom
// to go as truthful as we can"): a partly covered pixel's blend rounds as the
// window's RGBA_8888 buffer rounds it; a persistent offscreen target
// composed and copied out rounds one or two levels the other way on those
// pixels (measured on the tablet 2026-11-15, about 1.4 % of the canvas).
// Each frame is composed in the window buffer it presents, on the beat
// (g_frame_beat, platform_android.cpp).
//
// THE STRETCH PASS (architect 2026-11-29: the waveform stretches at the
// song's ends like a stock Android list, "I don't care that it's a
// distortion. I think that's the point of the stretch"; the list's
// GuiCanvasDrawList::stretch, canvas_sink.h). ON A FRAME WHOSE STRETCH VECTOR
// OR GIVE IS NOT EMPTY (gui_stretch_frame_empty, HWUI's own test on each) the whole draw
// above — the clear, the list, the texture — goes, unchanged,
// INTO THE LIVE TARGET (ensure_frame_target) instead of the window's
// buffer: that is the frame the app would have drawn at the wall, HWUI's
// layer. Then ONE MORE FULL-VIEWPORT TRIANGLE draws the window's buffer from
// it (kStretchFragmentShader, stretch_mapping.h): outside the stretch's rect
// each pixel is the target's own texel, placed, so a row that does not
// scroll with the song is the frame's bytes (the rect is the whole canvas
// column today, the lane's rows included: canvas_scroll_rect); inside it
// each pixel reads its own row at the place HWUI's mapping answers for it,
// linear between two texels. THE GIVE OF A ZOOM'S LIMIT IS THE SAME PASS
// (architect 2026-12-03: a zoom's limit gives about the stem, canvas_scroll.h's
// THE WALLS; the list's `give` and `pivot`): the place the mapping answers
// goes once more through the give's uniform scale about the pivot, and a
// place it puts outside the rect's row is the plain ground of the pixel's row
// (stretch_mapping.h's THE GIVE, kStretchFragmentShader); a frame where a
// pan's stretch and a zoom's give stand on the two edges takes both,
// composed, in the one pass. THE ONE DEPARTURE FROM THE NO-GRID RULE
// (render.h's `hull`: what is painted stands where its arithmetic puts it),
// ruled for the stretch's own frames alone, a give's among them: inside the
// rect a mark stands where the mapping puts it, up to about 3 percent of the
// rect's width from its place. AND AN OFFSCREEN FRAME, for those frames, against the
// paragraph above: a blended pixel of a stretched frame rounds as the target
// rounds it, inside the rect, where the mapping resamples it anyway; outside
// the rect every pixel is an opaque texel of the backbuffer, which a GL_RGBA8
// target holds exactly. WHAT STANDS IN THE BACKBUFFER OVER THE RECT'S ROWS
// STRETCHES WITH THEM: it is part of the frame, not of a layer above it. A
// FRAME WITH NO STRETCH AND NO GIVE TAKES NONE OF THIS: two float compares,
// then the draw above into the window's buffer. THE COST OF A STRETCHED FRAME
// (a give's alike) over an unstretched one: the target's bind and one
// full-viewport pass of two fetches a pixel in the rect (none in a shrunk
// give's margins) and one outside it; the target's 4 bytes a pixel of
// storage stand from the first stretched frame on.
//
// THE SLIDE PASS (architect 2026-12-03; canvas_scroll.h's THE SLIDE, the
// list's GuiCanvasDrawList::slide). ON A SLIDING FRAME the whole draw above
// goes, unchanged, INTO THE LIVE TARGET, as a stretched frame's does — the
// live panel, the entered tab's picture as this frame draws it — and ONE
// MORE FULL-VIEWPORT TRIANGLE draws the window's buffer (kSlideFragmentShader):
// outside the canvas column's rect each pixel is the live target's own
// texel; inside it each pixel is ONE of three things by its place along the
// axis, the live panel's texel, THE STILL'S — the last frame presented
// before the switch, which the still's target holds — or the ground's tone
// (along x its row's, along y the adjoining panel edge's: the shader's head),
// the panels sampled at their exact real places, linear
// between two texels (the no-grid rule's softness in motion, accepted:
// architect 2026-12-03; a whole offset reads every texel's bytes exactly).
// A STRETCHED FRAME AND A SLIDING FRAME ARE NEVER ONE FRAME: a stretch the
// list asks takes the frame, and the slide's step lands the slide on it.
// THE SLIDE'S STILL (the frame's head, before anything of this frame is
// uploaded): where the list names a still the still's target does not hold,
// it is the live target's own content where that is the still named (a
// turn: the two targets trade roles, nothing drawn), else THE LAST FRAME'S
// DRAW DRAWN AGAIN into the still's target — the window's buffer cannot be
// read back after a plain swap, and everything the last frame was drawn from
// still stands at this frame's head (redraw_last_frame, the proof at its
// head; the draw's parameters kept, FrameDraw). A still the canvas cannot hold (none drawn on this texture)
// leaves the frame plain, and the slide shows nothing until it rests. THE
// SECOND OFFSCREEN FRAME, against the paragraph above, for the
// sliding frames alone, and so is the still: a blended pixel of a sliding
// frame rounds as the target rounds it, one or two levels on the plate's
// fringe for the half second of a slide, the panel being in motion and
// resampled anyway; an opaque texel crosses exactly. A FRAME WITH NO SLIDE
// TAKES NONE OF THIS: one test, then the draw above (a frame with no slide
// asked drops the still it held). THE COST OF A SLIDING FRAME over a plain
// one: the live target's bind and one full-viewport pass of one fetch a
// pixel, two where a panel samples between texels — what a stretched frame
// costs; and THE FIRST FRAME OF A SLIDE (the frame whose step records the
// spring's time and moves nothing) ALSO DRAWS THE STILL: two draws of the
// list in one frame, once a slide (a turn trades and draws nothing). The
// still's target's 4 bytes a pixel stand from the first slide on.
//
// THE FADE PASS (architect 2026-12-06; canvas_scroll.h's THE FADE, the list's
// GuiCanvasDrawList::fade), THE SLIDE PASS'S SIBLING AND IN ITS SHAPE. ON A
// FADING FRAME the whole draw above goes, unchanged, INTO THE LIVE TARGET —
// the incoming picture, the frame as this frame draws it — and ONE MORE
// FULL-VIEWPORT TRIANGLE draws the window's buffer (kFadeFragmentShader):
// outside the canvas column's rect each pixel is the live target's own
// texel, placed; inside it each pixel is the plain ground of its row — the
// lane's word over the lane's rows, the waveform's ground's from the lane's
// end down, the empty page's own — mixed toward the live target's texel by
// the incoming alpha, in the window's byte space as every blend of the
// canvas is, so the column shows the one picture over the ground. A FADING
// FRAME IS NEVER A STRETCHED
// OR A SLIDING ONE: the stretch takes
// the frame and the fade's step lands the fade on it, and a slide's start
// lands the fade (the pass yields to either here as well). THE THIRD
// OFFSCREEN FRAME, against the no-offscreen paragraph above, for the fading
// frames alone: a blended pixel of a fading frame rounds as the target
// rounds it, one or two levels on the plate's fringe for the ten beats or
// so a fade runs (canvas_scroll.h's THE FADE, THE MOTION), under a mix that
// moves every pixel of the column anyway; an opaque texel crosses exactly; THE LANDED FRAME IS THE PLAIN
// FRAME, drawn into the window's own buffer. A FRAME WITH NO FADE TAKES NONE
// OF THIS: one test, then the draw above. THE COST OF A FADING FRAME over a
// plain one: the live target's bind and one full-viewport pass of one fetch
// a pixel; a fading frame takes 18 to 21 ms of GPU time with Magnify lit
// (measured on the tablet 2026-12-06). A fade uses the live target alone
// (unit 3), so a session whose only offscreen frames are fades holds that
// one target.
// THE FRAME'S CLEAR (present_frame and redraw_last_frame): the bound
// framebuffer cleared whole, the scissor off, to an opaque word's channels,
// each byte k as k / 255 (upload_list's THE GROUND IN THE CLEAR: the
// RGBA8 byte k again), alpha 1.
namespace {
void clear_to(uint32_t word) {
    glClearColor(static_cast<float>((word >> 16) & 0xFFu) / 255.0f,
                 static_cast<float>((word >> 8) & 0xFFu) / 255.0f,
                 static_cast<float>(word & 0xFFu) / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}
}  // namespace

// THE FRAME'S CANVAS in surface px (the SurfaceView's own, the canvas
// column): the clip is the canvas paint area (on_redraw's canvas block,
// paint_handler.cpp); an empty clip — no list yet, or a canvas with no
// room — leaves nothing out of any upload and draws no list.
// present_frame's and change_undescribed's one reading.
void GuiGlCanvas::frame_clip(const GuiCanvasDrawList* list, int clip[4]) {
    clip[0] = clip[1] = clip[2] = clip[3] = 0;
    if (list && list->clip.w > 0 && list->clip.h > 0) {
        clip[0] = list->clip.x;
        clip[1] = list->clip.y;
        clip[2] = list->clip.w;
        clip[3] = list->clip.h;
    }
}

bool GuiGlCanvas::ready(cairo_surface_t* back) const {
    return texture_ != 0 && back != nullptr &&
           cairo_image_surface_get_data(back) != nullptr;
}

// THE UNDESCRIBED CHANGE (2026-11-04; its reader GuiPlatform::present's
// NOTHING VISIBLE CHANGED rule, architect 2026-11-16): the frame changes
// pixels its damage does not name
// — the texture has had no walk since it was made (a remade texture, the
// first frame), the canvas clip differs from the last walk's (every pixel
// the clip gained or lost changes its pass), or the list's grow differs
// from the standing program's (the plate is recompiled, so every fringe
// moves) — so it must present even where all its damage lies off the
// surface.
bool GuiGlCanvas::change_undescribed(const GuiCanvasDrawList* list) const {
    if (!upload_seeded_) return true;
    int clip[4];
    frame_clip(list, clip);
    for (int i = 0; i < 4; ++i)
        if (clip[i] != upload_clip_[i]) return true;
    if (list && clip[2] > 0 && list->plate_grow != list_program_grow_)
        return true;
    return false;
}

bool GuiGlCanvas::present_frame(cairo_surface_t* back,
                                std::span<const GuiGlRect> damage,
                                GuiCanvasDrawList* list,
                                int surface_w, int surface_h) {
    if (!texture_) return false;
    const int stride_px = cairo_image_surface_get_stride(back) / 4;
    const auto* src = reinterpret_cast<const uint32_t*>(
        cairo_image_surface_get_data(back));
    if (!src) return false;

    // THE FRAME'S PASS, ONE CHOICE: the stretch's where its vector is not
    // empty, else the slide's where the list asks one, else the fade's where
    // the list asks one (a stretched frame, a sliding frame and a fading
    // frame are never one frame: the slide and the fade yield to the
    // stretch, canvas_scroll.h's THE SLIDE and THE FADE, and a slide's start
    // lands the fade).
    const bool stretched =
        list &&
        !gui_stretch_frame_empty(list->stretch.vector, list->stretch.give) &&
        list->stretch.rect.w > 0 && list->stretch.rect.h > 0;
    const bool slide_asked =
        !stretched && list && list->slide.active &&
        list->slide.rect.w > 0 && list->slide.rect.h > 0;
    // THE SLIDE'S STILL, FIRST, BEFORE ANYTHING OF THIS FRAME IS UPLOADED
    // (the rule at THE SLIDE PASS above): the still the list names, where the
    // still's target does not hold it already — the live target's own last
    // frame where that is it (a turn: the targets trade roles, nothing
    // drawn), else the last frame's draw drawn again into the still's target
    // (redraw_last_frame, whose proof is at its head).
    if (slide_asked && list->slide.still_id != still_id_) {
        if (live_target_id_ != 0 && live_target_id_ == list->slide.still_id) {
            live_target_     = 1 - live_target_;
            live_target_id_  = 0;
            still_ok_        = true;
        } else {
            ensure_frame_target(1 - live_target_);
            still_ok_ = redraw_last_frame(targets_[1 - live_target_].fbo);
        }
        still_id_ = list->slide.still_id;
    }
    const bool sliding = slide_asked && still_ok_;
    const bool fading =
        !stretched && !slide_asked && list && list->fade.active &&
        list->fade.rect.w > 0 && list->fade.rect.h > 0;

    int clip[4];
    frame_clip(list, clip);
    const bool clip_moved = !upload_seeded_ ||
                            clip[0] != upload_clip_[0] ||
                            clip[1] != upload_clip_[1] ||
                            clip[2] != upload_clip_[2] ||
                            clip[3] != upload_clip_[3];
    const bool whole = clip_moved || clip[2] <= 0;

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, stride_px);
    const auto upload = [&](int x0, int y0, int x1, int y1) {
        if (x1 <= x0 || y1 <= y0) return;
        glTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, x1 - x0, y1 - y0,
                        GL_RGBA, GL_UNSIGNED_BYTE,
                        src + static_cast<size_t>(y0) * stride_px + x0);
    };
    for (const GuiGlRect& d : damage) {
        const int x0 = std::max(d.x, 0);
        const int y0 = std::max(d.y, 0);
        const int x1 = std::min(d.x + d.w, texture_w_);
        const int y1 = std::min(d.y + d.h, texture_h_);
        if (x1 <= x0 || y1 <= y0) continue;
        const int ix0 = std::max(x0, clip[0]);
        const int iy0 = std::max(y0, clip[1]);
        const int ix1 = std::min(x1, clip[0] + clip[2]);
        const int iy1 = std::min(y1, clip[1] + clip[3]);
        if (whole || ix1 <= ix0 || iy1 <= iy0) {
            upload(x0, y0, x1, y1);
            continue;
        }
        upload(x0, y0, x1, iy0);     // the rows above the clip
        upload(x0, iy1, x1, y1);     // the rows below it
        upload(x0, iy0, ix0, iy1);   // beside it, left
        upload(ix1, iy0, x1, iy1);   // beside it, right
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    for (int i = 0; i < 4; ++i) upload_clip_[i] = clip[i];
    upload_seeded_ = true;

    // THE OFFSCREEN PASSES' FIRST HALF (the rules at THE STRETCH PASS, THE
    // SLIDE PASS and THE FADE PASS above): a stretched, a sliding or a fading
    // frame's whole draw goes into the live target.
    if (stretched || sliding || fading) {
        ensure_frame_target(live_target_);
        glBindFramebuffer(GL_FRAMEBUFFER, targets_[live_target_].fbo);
    }

    const bool list_draws  = list && clip[2] > 0;
    if (list_draws) {
        if (!list_uploaded_ || list->generation != list_generation_ ||
            !std::equal(clip, clip + 4, list_clip_))
            upload_list(*list, clip);
        // THE GROW RIDES THE LIST (GuiCanvasDrawList::plate_grow, the grow
        // drawn in subcells, render.h's THE GROW) AND IS A CONSTANT OF THE
        // PROGRAM (kListFragmentShader's specialization rule): a list at
        // a grow the standing program was not compiled for has the
        // program rebuilt here, once — the sink stamps the grow drawn on
        // every list and the grow drawn is seated once per process, so the
        // rebuild happens ONLY at a launch whose grow drawn differs from the
        // construction grow, at the first draw of a list holding any record
        // (the ground counts: the owner's rule), and the compare is false at
        // every other frame (the lit plate's bounds texture packed with the
        // grow drawn from its first pack, the grow in upload_list's key,
        // THE CORE'S BAND GROWN SIDEWAYS).
        if (list_records_ > 0 && list->plate_grow != list_program_grow_) {
            glDeleteProgram(list_program_);
            glDeleteProgram(core_program_);
            build_list_program(list->plate_grow);
        }
    }
    // THE FRAME'S DRAW, KEPT (FrameDraw, gl_canvas.h): this frame's every
    // parameter, read by the draw below and kept for a slide's still.
    FrameDraw d;
    d.surface_w = surface_w;
    d.surface_h = surface_h;
    for (int i = 0; i < 4; ++i) d.clip[i] = clip[i];
    if (list_draws && list_records_ > 0) {
        d.kind  = FrameDraw::Kind::List;
        d.core  = list->plate_core;
        d.clear = list_clear_;
        // THE FRAME'S SCRIM, ONCE A DRAW (GuiCanvasDrawList::scrim; the
        // switch's arithmetic at kListFragmentShader's THE SCRIM): its four
        // places, and its color's channels over 255 with its strength, the
        // percent over 100 — the very numbers the tint took (its word's
        // bytes over 255 and its percent over 100). A list with no scrim
        // marks no record, and hands a strength of 0 over empty spans.
        const GuiCanvasDrawList::Scrim& sc = list->scrim;
        for (int i = 0; i < 4; ++i) d.scrim_places[i] = sc.places[i];
        d.scrim[0] = static_cast<float>((sc.word >> 16) & 0xFFu) / 255.0f;
        d.scrim[1] = static_cast<float>((sc.word >> 8) & 0xFFu) / 255.0f;
        d.scrim[2] = static_cast<float>(sc.word & 0xFFu) / 255.0f;
        d.scrim[3] = sc.stands ? static_cast<float>(sc.percent) / 100.0f
                               : 0.0f;
    } else {
        d.kind = FrameDraw::Kind::Texture;
    }
    // THE WHOLE DRAW (the rule at THE WHOLE DRAW above): the clear, the
    // list under the clip's scissor, the texture over the rest of the
    // surface (over the whole of it on a frame with no list: draw_texture).
    glViewport(0, 0, surface_w, surface_h);
    // THE CLEAR IS OPAQUE: the ground's word where the list's ground went
    // into it, else black (upload_list's THE GROUND IN THE CLEAR).
    clear_to(d.clear);
    if (d.kind == FrameDraw::Kind::List) draw_list(d);
    draw_texture(d);
    last_draw_ = d;
    // THE STRETCH PASS'S SECOND HALF (the rule at THE STRETCH PASS above):
    // the window's buffer drawn from the target through the mapping, its
    // uniforms HWUI's for the rect's width and this frame's vector
    // (gui_stretch_uniforms), then the give's — the inverse of its factor
    // (gui_give_scale; exactly 1 with no give, which takes the shader's give
    // arm out), its pivot and the grounds of its margins; the rect handed in
    // GL's window px, its row 0 the bottom.
    if (stretched) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        const GuiCanvasDrawList::Stretch& st = list->stretch;
        const GuiRect& r = st.rect;
        const GuiStretchUniforms u = gui_stretch_uniforms(
            static_cast<float>(r.w),
            gui_stretch_vector_empty(st.vector) ? 0.0f : st.vector);
        const float give_inverse =
            gui_stretch_vector_empty(st.give)
                ? 1.0f
                : 1.0f / gui_give_scale(st.give);
        glUseProgram(stretch_program_);
        glUniform4f(stretch_rect_uniform_, static_cast<float>(r.x),
                    static_cast<float>(texture_h_ - (r.y + r.h)),
                    static_cast<float>(r.w), static_cast<float>(r.h));
        glUniform1f(stretch_overscroll_uniform_, u.overscroll);
        glUniform1f(stretch_affected_uniform_, u.stretch_affected_dist);
        glUniform1f(stretch_distance_uniform_, u.distance_stretched);
        glUniform1f(stretch_inverse_uniform_, u.inverse_distance_stretched);
        glUniform1f(stretch_diff_uniform_, u.dist_diff);
        glUniform1f(stretch_viewport_uniform_, u.viewport_width);
        glUniform1f(stretch_give_uniform_, give_inverse);
        glUniform1f(stretch_pivot_uniform_, st.pivot);
        glUniform1i(stretch_height_uniform_, texture_h_);
        glUniform1i(stretch_lane_end_uniform_, st.lane_end_row);
        glUniform1ui(stretch_lane_uniform_, st.lane_word);
        glUniform1ui(stretch_ground_uniform_, st.ground_word);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, targets_[live_target_].texture);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glActiveTexture(GL_TEXTURE0);
    }
    // THE SLIDE PASS'S SECOND HALF (the rule at THE SLIDE PASS above): the
    // window's buffer drawn from the live target and the still's, the rect
    // handed in GL's window px, its row 0 the bottom, and the offsets along
    // the axis in GL's own direction (a surface row down is a GL row less).
    // THE SEAM (kSlideFragmentShader's head), in double: the panels' meeting
    // place E in GL's direction — along x the list's `seam` itself; along y,
    // the rect's height less it, the panel offset O standing at −O in GL
    // from the rect's foot, so the GL-upper panel is the lesser O, whose
    // start −O is the height less the greater — and the first pixel
    // index whose center is at or past E, ceil(E − 1/2).
    if (sliding) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        const GuiCanvasDrawList::Slide& sl = list->slide;
        const GuiRect& r = sl.rect;
        const float sign = sl.axis == 0 ? 1.0f : -1.0f;
        const double seam_gl =
            sl.axis == 0 ? sl.seam : static_cast<double>(r.h) - sl.seam;
        glUseProgram(slide_program_);
        glUniform4f(slide_rect_uniform_, static_cast<float>(r.x),
                    static_cast<float>(texture_h_ - (r.y + r.h)),
                    static_cast<float>(r.w), static_cast<float>(r.h));
        glUniform1i(slide_axis_uniform_, sl.axis);
        glUniform2f(slide_offsets_uniform_, sign * sl.still_offset,
                    sign * sl.live_offset);
        glUniform1i(slide_seam_uniform_,
                    static_cast<int>(std::ceil(seam_gl - 0.5)));
        glUniform1i(slide_height_uniform_, texture_h_);
        glUniform1i(slide_lane_end_uniform_, sl.lane_end_row);
        glUniform1ui(slide_lane_uniform_, sl.lane_word);
        glUniform1ui(slide_ground_uniform_, sl.ground_word);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, targets_[live_target_].texture);
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, targets_[1 - live_target_].texture);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glActiveTexture(GL_TEXTURE0);
    }
    // THE FADE PASS'S SECOND HALF (the rule at THE FADE PASS above): the
    // window's buffer drawn from the live target, the rect handed in GL's
    // window px, its row 0 the bottom.
    if (fading) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        const GuiCanvasDrawList::Fade& fd = list->fade;
        const GuiRect& r = fd.rect;
        glUseProgram(fade_program_);
        glUniform4f(fade_rect_uniform_, static_cast<float>(r.x),
                    static_cast<float>(texture_h_ - (r.y + r.h)),
                    static_cast<float>(r.w), static_cast<float>(r.h));
        glUniform1f(fade_alpha_uniform_, fd.alpha);
        glUniform1i(fade_height_uniform_, texture_h_);
        glUniform1i(fade_lane_end_uniform_, fd.lane_end_row);
        glUniform1ui(fade_lane_uniform_, fd.lane_word);
        glUniform1ui(fade_ground_uniform_, fd.ground_word);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, targets_[live_target_].texture);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glActiveTexture(GL_TEXTURE0);
    }
    // WHAT THE TARGETS HOLD NOW (gl_canvas.h's THE OFFSCREEN FRAMES' TWO
    // TARGETS): the live target this frame's live panel where it slid, else
    // nothing of a slide; and a frame that asks no still drops the still.
    live_target_id_ = sliding ? list->slide.live_id : 0;
    if (!slide_asked) {
        still_id_ = 0;
        still_ok_ = false;
    }
    return true;
}

// THE LIST'S DRAW (present_frame's THE DRAW): the records as instances in
// list order, one instanced draw under the clip's scissor and the blend, by
// the frame's program (THE TWO PROGRAMS, kListCoreFragmentShader's head: the
// core program where the plate carries an inner bar, the list program
// everywhere else, the bounds texture packed in that program's layout,
// upload_list) with its size, its height and the frame's scrim (THE SCRIM,
// kListFragmentShader's), all of them `d`'s — this frame's, or the last
// frame's drawn again for a still (redraw_last_frame).
void GuiGlCanvas::draw_list(const FrameDraw& d) {
    glEnable(GL_SCISSOR_TEST);
    glScissor(d.clip[0], texture_h_ - (d.clip[1] + d.clip[3]), d.clip[2],
              d.clip[3]);
    glUseProgram(d.core ? core_program_ : list_program_);
    glUniform2f(d.core ? core_size_uniform_ : list_size_uniform_,
                static_cast<float>(d.surface_w),
                static_cast<float>(d.surface_h));
    glUniform1i(d.core ? core_height_uniform_ : list_height_uniform_,
                texture_h_);
    glUniform4f(d.core ? core_scrim_places_uniform_
                       : list_scrim_places_uniform_,
                d.scrim_places[0], d.scrim_places[1], d.scrim_places[2],
                d.scrim_places[3]);
    glUniform4f(d.core ? core_scrim_uniform_ : list_scrim_uniform_,
                d.scrim[0], d.scrim[1], d.scrim[2], d.scrim[3]);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, columns_texture_);
    glBindVertexArray(list_vao_);
    glEnable(GL_BLEND);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, list_instances_);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_SCISSOR_TEST);
}

// THE TEXTURE'S DRAW (kCanvasFragmentShader): one unblended full-surface
// triangle, every alpha-0 texel discarded so the canvas drawn under it
// shows (canvas_sink.h's THE TRANSPARENCY INVARIANT), every other texel
// written opaque — `d`'s, this frame's or the last frame's drawn again for
// a still (redraw_last_frame).
// ON A LIST'S FRAME, OUTSIDE THE CLIP ALONE (architect 2026-12-09): the
// triangle is drawn under the scissor of each rect of the viewport less
// the clip — the rows above it and below it, and beside it on its own rows
// left and right, an empty rect skipped (on the tablet's page the lane's
// rows alone: the clip runs the surface's width to its foot). THE PROOF
// THAT IT IS THE WHOLE TRIANGLE'S PICTURE: every texel inside the clip is
// alpha 0 — the backbuffer there is the CLEAR's and no CPU pass writes
// inside it (canvas_sink.h's THE TRANSPARENCY INVARIANT; on_redraw's
// CLEAR, paint_handler.cpp: the erase skips the area, the lane's passes
// keep to the lane's rows above it), and the texture there is the
// backbuffer's (present_frame's upload rule: the whole rect goes up where
// the clip moved or the texture is new) — so every fragment the whole
// triangle shaded inside the clip discarded, and the scissor drops only
// those; a fragment outside it is shaded as before, and the viewport and
// the GL window's rows are the whole draw's (the clip's rows flipped by
// the texture's height, as draw_list's scissor flips them). A TEXTURE
// FRAME (no list, or an empty one) DRAWS THE WHOLE TRIANGLE: its clip, if
// any, holds no list to show. The scissor test is off again after the
// draw, the state the clear, the stretch, the slide and the fade passes
// and the next frame's clear find (bind_fixed_state's; glClear obeys it).
// THE COST: on the tablet's page the lane's 96 rows of fragments where the
// surface's 1124 were shaded, the rest each a fetch and a discard.
void GuiGlCanvas::draw_texture(const FrameDraw& d) {
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glUseProgram(program_);
    glUniform1i(height_uniform_, texture_h_);
    if (d.kind != FrameDraw::Kind::List || d.clip[2] <= 0 || d.clip[3] <= 0) {
        glDrawArrays(GL_TRIANGLES, 0, 3);
        return;
    }
    // The viewport less the clip, in GL's window px (row 0 the bottom): the
    // clip's rows [y0, y1) and columns [x0, x1), each clamped to the
    // viewport, and the four rects around them.
    const int vw = d.surface_w;
    const int vh = d.surface_h;
    const auto clamp_to = [](int v, int hi) { return std::clamp(v, 0, hi); };
    const int x0 = clamp_to(d.clip[0], vw);
    const int x1 = clamp_to(d.clip[0] + d.clip[2], vw);
    const int y0 = clamp_to(texture_h_ - (d.clip[1] + d.clip[3]), vh);
    const int y1 = clamp_to(texture_h_ - d.clip[1], vh);
    const int rects[4][4] = {
        {0, 0, vw, y0},             // below the clip's rows
        {0, y1, vw, vh - y1},       // above them
        {0, y0, x0, y1 - y0},       // beside the clip, left
        {x1, y0, vw - x1, y1 - y0}, // beside it, right
    };
    glEnable(GL_SCISSOR_TEST);
    for (const auto& r : rects) {
        if (r[2] <= 0 || r[3] <= 0) continue;
        glScissor(r[0], r[1], r[2], r[3]);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glDisable(GL_SCISSOR_TEST);
}

// THE LAST FRAME DRAWN AGAIN, INTO `fbo` (present_frame's THE SLIDE'S STILL;
// the rule at THE SLIDE PASS above). THE PROOF THAT IT IS THAT FRAME'S OWN
// PICTURE: a frame's picture is a function of the GL state its draw read —
// the backbuffer's texture, the list's instances and its count, the plate's
// bounds texture, the program and its uniforms, the clip and the viewport —
// and nothing of that is replaced between one present_frame and the next:
// the backbuffer's texture takes its texels at the upload walk alone
// (glTexSubImage2D in present_frame) and is remade only by ensure_texture,
// which forgets the kept draw; the instances and the bounds texture are
// rewritten by upload_list alone (glBufferData, glTexImage2D,
// glTexSubImage2D), which only present_frame calls; the list programs are
// rebuilt on a grow's change there alone (build_list_program); the
// platform between two presents
// makes no call into this object but ensure_texture at an adoption of a new
// size. This is called at the head of present_frame, ahead of the upload
// walk, upload_list and the rebuild, so every one of those still holds what
// the last frame drew from, and the kept FrameDraw supplies the rest (its
// clip, its viewport, its clear's word, which the instances still standing
// were uploaded beside; the list's program and its scrim): the draw below
// is the last frame's draw, unblended-exact where it was. A STRETCHED LAST
// FRAME is drawn again UNSTRETCHED (its draw went into a target before its
// mapping), and a SLID OR FADED ONE as its live picture alone, unslid and
// unfaded (its draw went into the live target before its pass): the slide's
// step lands the slide on a stretched frame, so only a slide asked on the
// frame after one meets it, and a still asked on the frame after a slide or
// a fade lands is the picture that landing leaves. FALSE, nothing drawn,
// where no frame stands to draw again: none drawn on this texture.
bool GuiGlCanvas::redraw_last_frame(unsigned int fbo) {
    if (last_draw_.kind == FrameDraw::Kind::None) return false;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, last_draw_.surface_w, last_draw_.surface_h);
    clear_to(last_draw_.clear);
    if (last_draw_.kind == FrameDraw::Kind::List) draw_list(last_draw_);
    draw_texture(last_draw_);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

// THE CONTEXT'S END: the platform has destroyed the context, and every
// object made in it with it; the names are forgotten so a later context
// would build its own.
void GuiGlCanvas::forget() {
    max_texture_size_ = 0;
    program_   = 0;
    height_uniform_ = -1;
    texture_   = 0;
    texture_w_ = 0;
    texture_h_ = 0;
    list_program_        = 0;
    list_size_uniform_   = -1;
    list_height_uniform_ = -1;
    core_program_        = 0;
    core_size_uniform_   = -1;
    core_height_uniform_ = -1;
    list_scrim_places_uniform_ = -1;
    list_scrim_uniform_        = -1;
    core_scrim_places_uniform_ = -1;
    core_scrim_uniform_        = -1;
    list_program_grow_   = -1;
    list_vao_            = 0;
    list_vbo_            = 0;
    list_instances_      = 0;
    list_uploaded_       = false;
    columns_texture_     = 0;
    columns_w_           = 0;
    columns_h_           = 0;
    columns_uploaded_    = false;
    columns_core_        = false;
    columns_revision_    = 0;
    columns_spans_.clear();
    columns_grow_        = 0;
    upload_seeded_       = false;
    stretch_program_      = 0;
    stretch_rect_uniform_ = -1;
    stretch_overscroll_uniform_ = -1;
    stretch_affected_uniform_   = -1;
    stretch_distance_uniform_   = -1;
    stretch_inverse_uniform_    = -1;
    stretch_diff_uniform_       = -1;
    stretch_viewport_uniform_   = -1;
    slide_program_          = 0;
    slide_rect_uniform_     = -1;
    slide_axis_uniform_     = -1;
    slide_offsets_uniform_  = -1;
    slide_seam_uniform_     = -1;
    slide_height_uniform_   = -1;
    slide_lane_end_uniform_ = -1;
    slide_lane_uniform_     = -1;
    slide_ground_uniform_   = -1;
    fade_program_          = 0;
    fade_rect_uniform_     = -1;
    fade_alpha_uniform_    = -1;
    fade_height_uniform_   = -1;
    fade_lane_end_uniform_ = -1;
    fade_lane_uniform_     = -1;
    fade_ground_uniform_   = -1;
    targets_[0]     = FrameTarget{};
    targets_[1]     = FrameTarget{};
    live_target_    = 0;
    live_target_id_ = 0;
    still_id_       = 0;
    still_ok_       = false;
    last_draw_      = FrameDraw{};
}

// THE LIST'S UPLOAD (2026-10-13; present_frame's draw): every record one
// instance in list order, its coordinates the surface's px as the GUI wrote
// them (a rect, a plate's row 0 alike), a plate's draw transform beside them
// as floats ({x, pitch, bars, weight}, and in the fade band the fine row's
// {x, pitch, bars, 0} beside those), a tint's real edges in the first four
// (zero on a rect), the instance
// buffer rewritten whole — asked only when the list's generation moved, so
// at every rebuild of the records (the scanner's and the cursor's among
// them; the buffer is small).
// A plate record's `period` is re-pointed at its row of THE PLATE'S BOUNDS
// TEXTURE — ONE ROW PER STORED ROW (2026-10-30; a fade-band record's TWO
// ROWS, its main row then its fine row, the fine row's index in the
// instance's fourth integer, architect 2026-11-15), the rows the distinct
// spans in list order, so a row two records read is one row (the map's
// blend's run of pieces on a rung, architect 2026-12-07; at rest no two
// records share one, and a record's rows are consecutive), THE ROW'S
// BARS left to right from texel 0, `bars` of them (`bars2` the fine row's;
// architect 2026-11-14: the row is the band's stored bars, more or
// fewer than its rect's device columns),
// each texel the bar's quarter-row tips as render_waveform_columns gathered
// them — THE TEXEL LAYOUTS' ONE STATEMENT, ONE A PROGRAM (THE TWO PROGRAMS,
// kListCoreFragmentShader's head; the list's plate_core picks):
//   * THE LIST PROGRAM'S, a plate with no inner: GL_RG16I, the client data
//     GL_RG_INTEGER / GL_SHORT, two GLshorts a texel, red the top and green
//     the bottom. THE KHRONOS OpenGL ES 3.0 REFERENCE, read 2026-12-02:
//     glTexImage2D's table of sized internal formats pairs GL_RG16I with
//     format GL_RG_INTEGER and type GL_SHORT, and GL_RG_INTEGER's element is
//     "a red/green double" to which the GL attaches 0 for blue and 1 for
//     alpha (the shader's texelFetch reads .xy alone); a row of n texels is
//     4 · n bytes.
//   * THE CORE PROGRAM'S, a plate with an inner: GL_RGBA16I, the client data
//     GL_RGBA_INTEGER / GL_SHORT, four GLshorts a texel {top, bot, i_top,
//     i_bot}, the outer's two tips as gathered then the inner's GROWN
//     SIDEWAYS (THE CORE'S BAND GROWN SIDEWAYS, below: the only texel words
//     this pack does not copy) (the same table, read
//     2026-12-03, pairs GL_RGBA16I with GL_RGBA_INTEGER and GL_SHORT, each
//     element holding all four components); a row of n texels is 8 · n
//     bytes.
// A plate row times four of a canvas far under 8191 rows fits a short.
// glPixelStorei's GL_UNPACK_ALIGNMENT (4, as set at every upload) aligns
// each row's start in client memory, and either row is a multiple of 4
// bytes, so the rows lie packed end to end as this pack writes them. An
// integer format is not filterable: the sampler is NEAREST
// (ensure_programs). THE LAYOUT IS PART OF THE KEY (below) and a pack in
// the other layout respecifies the texture at its standing capacity (a
// glTexImage2D with no data, as a growth is), so a frame of the magnifying
// spring's first share over 0, and the first frame back at 0 or under,
// re-sends the texture in its program's layout.
// THE TEXTURE IS CAPACITY-SIZED AND ONLY GROWS: a row's bar count moves with
// the zoom on most gesture frames (the bars' pitch runs 1/2 .. 2 device px),
// so a texture sized to the count would be reallocated every frame. Its
// width is the widest row any pack has asked, rounded up to
// kColumnsCapacityStep texels, and its height the most rows any has (the
// tablet's plate, at most 2 · (2304 + 6) = 4620 bars in the fade band's
// fine row just past a landing and up to four rows, settles at 5120 x 4;
// architect 2026-11-15; under the map's blend a row a band for each run of
// pieces on a rung, more than four where there are more than two runs);
// a growth reallocates with no data (glTexImage2D, a handful of times in a
// context's life) inside the pack that asked it, and every pack then
// writes, by one glTexSubImage2D, its rows by its own widest row, zero past
// a shorter row's bars. A texel past a row's bar count — a zero, an earlier
// pack's bar, or never written since a growth — is never read: the shader
// fetches inside [0, bars) alone.
// THE BOUNDS TEXTURE HAS ITS OWN LIFETIME (2026-10-14): it is packed and sent
// only when its KEY moved — the list's plate revision and the plate records'
// spans in list order (each row's offset into the list's columns and its
// bar count, a fade-band record's two rows two spans, each distinct span
// once, so the rows' number
// too: a row's texture row is its span's place in the list) and the layout
// (the list's plate_core), and in the core program's layout THE GROW the
// texels were grown by (the list's plate_grow; the list program's texels
// read no grow, so the dark plate's key is as it stands without it) — or
// when the texture holds no upload yet (the
// seed of ensure_programs, a context remade after forget()). THE KEY IS
// COMPLETE: every texel a record reads is a function of the spans and the
// list's columns at those spans in the layout of the list's plate_core (one
// flag of the plate, so of its revision too, carried in the key all the
// same: it names the texture's format) and, in the core program's layout,
// of the grow and the rows' pitches (THE CORE'S BAND GROWN SIDEWAYS), the
// pitches the records' transforms, which the sink takes from the plate
// alone, so a function of the revision; and the list's columns are a
// function of the revision alone — the sink copies the live plate's stored bands into
// them once per revision, and the live plate's bounds change only at a
// publication, which takes a new revision (GuiPlateColumns::revision,
// render.h; GuiCanvasSink::plate). The grow drawn is seated once per
// process, before the first pack (render.h's THE GROW), so it never moves
// under a packed texture. THE CAPACITY IS NO PART OF THE KEY: it
// never shrinks, and it grows only inside a pack — a row wider than the
// capacity, or one row more, is a moved span — which rewrites every row, so
// an unmoved key always finds the texels its pack wrote. THE DRAW TRANSFORM
// IS NO PART OF IT EITHER: it rides the instances, rewritten whole at every
// generation. A list with no plate record leaves the texture and its key as
// they are: nothing samples it, and its texels still answer the key.
// THE CORE'S BAND GROWN SIDEWAYS, ON THE CPU — THE RULE'S ONE HOME (architect
// 2026-12-07, of the band grown vertically alone: "even though waveform grow
// is at 2, this looks like waveform grow 0.5 ... Is there any way to get to
// waveform grow 1?"; the grow made here, where a lit plate's rows become
// texels, so the GPU does no extra work and neither shader reads anything
// new; render.h's THE CORE and kListCoreFragmentShader's THE CORE'S BAND cite
// it). ROUND TOPS (architect 2026-12-07: "each neighbor's contribution
// shortened by the circle's profile for its distance, exact at each bar's
// centre, straight between bars, a little more arithmetic a bar than the
// flat tops"; the rule below is the planner's reading of it, 2026-12-08). In
// the core program's layout a texel's INNER WORDS are THE BAND'S TIPS GROWN
// SIDEWAYS BY THE DISC OF THE GROW, short of the vertical grow the shader
// adds after (band_bits: GROW subrows at both ends). With G the grow in
// subrows (the list's plate_grow; a subrow and a subcolumn are a quarter of
// a device px), g = G / 4 the grow in device px, X_j bar j's centre and the
// contour the one the core program draws between bars on the inner's tips
// (the head's THE BASE: between two existing brackets their linear
// interpolation; the nearer flat where the farther is absent; nothing where
// the nearer is absent, the tie f = 1/2 the farther bracket's), each
// CONTRIBUTOR k, x_k device px from X_j (|x_k| <= g) with the interval
// [top_k, bot_k], is PULLED BACK BY WHAT THE CIRCLE LACKS AT ITS DISTANCE,
// L(x) = G − sqrt(G² − (4x)²) subrows (0 at the centre, G at the rim), and
// bar j's stored interval is EACH END ITS OWN EXTREMUM:
//   i_top = min over k of (top_k + L(x_k)),
//   i_bot = max over k of (bot_k − L(x_k)).
// Once the shader adds G at both ends that is [min (top_k − h_k), max (bot_k
// + h_k)], h_k = G − L(x_k) the disc's height at x_k: THE HULL OF THE
// CONTRIBUTORS' DISC-GROWN INTERVALS OVER THE BAR'S CENTRE. A contribution
// pulled back past itself (top_k + L > bot_k − L, a thin inner far out) is
// taken all the same: its ends still bound its disc-grown interval, which is
// never empty (L <= G and top_k < bot_k), so the hull holds it exactly.
// THE CONTRIBUTORS, in bars, with p the row's pitch in device px, d = g / p,
// D = floor(d) and r = d − D:
//   * every EXISTING bar m whole bars from j, m <= D, at x = m · p (bar j's
//     own at m = 0, L = 0); and
//   * THE CONTOUR AT EXACTLY d BARS EACH SIDE, where r > 0, at the rim (x =
//     ±g, L = G): on the right between bars j + D and j + D + 1 at f = r —
//     both existing, their interpolation there; the farther alone existing,
//     its own tips where r >= 1/2 (the place on its flat side of the
//     midpoint), nothing where r < 1/2; the nearer alone existing, its own
//     tips, already standing nearer the centre with a lack no greater — and
//     on the left between bars j − D − 1 and j − D at f = 1 − r, the mirror:
//     both existing, their interpolation; the farther, j − D − 1, alone
//     existing, its own tips where r >= 1/2.
// WHAT IT IS AND IS NOT: at each bar's centre the stored interval is the
// disc's own height there over every contributor that is a bar's centre or
// the rim — THE DISC SAMPLED AT THE BARS' CENTRES AND THE RIM, a polygon on
// the disc's profile TO THE SUBROW AND NOT INSCRIBED IN IT: (i) a lack
// rounded down leaves a contributor's end up to under one subrow OUTSIDE the
// exact profile (G = 8 at p = 1 px: the next bar's exact height is sqrt(48),
// 6.93 subrows, and the stored lack of 1 gives it 7); (ii) between centres the
// shader joins as it does any tips, the contour straight between the two
// brackets AND each covering bracket's own one-px line with it (band_bits),
// which holds a tip flat for up to half a px each side of its centre. So a
// lone spike's core rounds as the wave's own grown spike does, where a box of
// the grow's width (each contributor unshortened) stood flat-topped the
// grow's width each side. (iii) NOT the exact disc dilation of the contour's
// straight pieces between bars: a sloped piece can reach up to G · (√2 − 1)
// subrows further than its two ends do. The core's reading of loud and quiet,
// carrying no timing (render.h's THE CORE, his words there). THE OUTER'S TIPS
// ARE NEVER TOUCHED: the wave's shape, its coverage and the dark picture's texels are
// the producer's, as gathered.
// AN ABSENT BAR (no inner: i_bot <= i_top, the zero texel past the row's
// ends) contributes nothing; an absent bar j takes its existing
// contributors' pulled-back ends — a neighbor's flat where the contour's own
// rule puts it within g of its centre (d of at least 1/2 for the next bar, a
// whole bar more for each bar further), pulled back by that neighbor's L —
// and THE STORED INTERVAL IS ABSENT ONLY WHERE THE RESULT IS EMPTY (i_bot <=
// i_top), which the shader reads as no inner: there it loses a sliver
// thinner than the shader's own grow could restore. Every bar of a lit row
// has its inner (GuiPlateColumns::core, render.h), so bar j's own always
// stands, the result is never empty, and absence meets this rule at the
// row's two ends alone, as contributors past them.
// THE ROUNDING, STATED ONCE: r is held in 65536ths ROUNDED UP, rq = ceil(r ·
// 65536) (a whole 65536 carried into D), and an interpolation is the integer
// sum of the two brackets' quarter-row tips weighted rq and 65536 − rq
// (64-bit), the top divided down and the bottom up, so for an interpolation
// toward the outside (the farther bracket's end beyond the nearer's) the
// contour's value is never taken inside the true one; for one toward the
// inside the rounded-up rq can take the value under gap / 65536 further in,
// and it takes nothing either way (the last sentence below). THE HULL IS
// OUTWARD of the exact hull of the same contributors. THE BOUND of the
// outside case, from the two roundings (the reach's up, the interval's out):
// rq overstates r by under 1/65536, so an interpolated top lies at or above
// the exact contour's value V by under (the brackets' gap) / 65536, and a
// bottom at or below it the same, a gap being under 65536 subrows (a tip is a clamp16 word, at
// most 32767); the integer division then rounds the interval out once more.
// The value taken for a top is therefore at most floor(V) and at least
// floor(V) − 1, for a bottom at least ceil(V) and at most ceil(V) + 1: never
// inside the exact endpoint rounded outward, and AT MOST ONE INTEGER SUBROW
// BEYOND it (under two subrows beyond V itself) — a top interpolating from
// 400 toward 100 at a fraction just under 1/3 takes 299 where the exact top
// is just above 300. An interpolation toward the inside takes nothing: the
// nearer bar, which exists there, stands already.
// The flat neighbor's test is rq >= 32768 ON BOTH SIDES — at the tie r = 1/2
// exactly the contour gives the place to the right-hand bar alone, and the
// left side's taking it too is the outward choice, symmetric; the rounded-up
// rq also admits the flat for an r within 1/65536 under 1/2, outward too.
// THE LACK is A ROW CONSTANT for each whole-bar distance m = 0 .. D
// (core_band_lack: D + 1 values from p and G, once a row), ROUNDED DOWN, L_m
// = floor(G − sqrt(G² − (4 m p)²)) — G itself where m · p is at or past g, a
// radicand of zero or less (a reach exactly whole, the reach's carry, or no
// grow at all, G = 0; there the square root is skipped) — and the rim's L is
// G, exact: a contribution is pulled back by no more than the circle lacks,
// so the stored interval is never inside the exact one and lies beyond it by
// under one subrow more than the contour's rounding above (the floor's under
// one, but for the double's last bit where the exact lack is a whole number);
// never smaller than a box's by more than L itself. After the row constants
// everything is integer; no sqrt a bar.
// THE ROW'S PITCH is its record's transform's p (bars_pitch, each row of a
// fade-band record its own: the fine row's bars2_pitch), the plate's own as
// it was built (GuiCanvasSink::plate takes it from the plate alone), so a
// plate drawn stretched keeps its grow, in bars, until the next plate. A ROW
// TWO RECORDS READ — the map's blend's run of pieces on one rung, whose
// slopes differ — takes THE LEAST of their pitches, the widest d and the
// smallest lacks, so no record's band is narrower than its own rule
// (outward; at rest no two records share a row). THE ROW'S TWO ENDS: a bar
// past the row is absent here as it is to the shader (bar_at's zero texel),
// and the stored range's halo is the shader's reach and not this rule's
// (render.h's THE PLATE'S BARS: kWaveformBarHaloSubcells), so where p + g
// passes 2 px a bar within g of the row's end takes no grow from the bars
// past it — the band short of its sideways reach within p + g device px of
// a stored row's end: at rest the plate's two side edges alone (the row's
// first centre lies at −15/8 px or left of it, so a bar short of its reach
// stands left of g − 15/8 px and serves subcolumns left of p + g); under THE
// MAP'S BLEND also an interior run's ends, a plate there drawn in pieces
// whose rung runs are clipped to the union of the ranges their pieces ask
// for (render_blended_plate, waveform_cache.cpp), so a run can end inside
// the plate and the core's tone can fall short beside such an end for the
// length of that motion; the wave and the dark picture as they are.
// Accepted, the interior ends for the reason the edges are: the band is the
// core's reading of loud and quiet and carries no timing (architect
// 2026-12-07).
// THE COST: a pass over every bar of every row a lit pack sends — a bar 2D +
// 1 existence tests for itself and its whole-bar neighbors and at most three
// more at each rim (the two brackets, then the flat's), two interpolations
// and, for each contribution but bar j's own, two adds beside the min and the
// max, D at most 4 (d at most 4: g at most 2 px, every row's p at least 1/2
// as its float holds it — the fade band's fine row is half a pitch that is
// over 1, and the float may round to 1/2 exactly; kCoreBandLackMax's room); a
// row its D + 1 lacks (a sqrt each but where the radicand is zero or less) —
// at rest at most 6 · (W + 6) bars a plate, 13 860 at the tablet's 2304 px,
// more under the map's blend by its runs; ONLY WHEN THE KEY MOVES, as every
// pack: each moving frame's new revision, never at rest (the grow drawn is
// seated once per process); A PAN THAT MOVES THE CAMERA PACKS EVERY FRAME, AS A ZOOM DOES
// (each such frame's synchronous rebuild is a new revision:
// Viewport::kick_waveform_sync, force_synchronous_waveform_rebuild); ONLY A
// PAN FRAME THAT MOVES NO CAMERA PACKS NOTHING (the applier's mid-gesture
// no-op, Viewport::apply_strip_drag_zoom, returns before the rebuild), as a
// pan held at the walls — the whole piece in view, the camera parked
// (resting_viewport_start's whole-song park, main.cpp) and the picture
// stretching. MEASURED on the tablet (2026-12-08, the whole piece's zoom,
// about 10 160 bars a pack): the lit pack's whole loop about 132 µs a pack,
// about 6 µs over the box's 126 (means over 200 packs each); no pack in about
// 8 000 frames panned with the whole piece in view (the camera parked, the
// walls stretching); on the lit whole-piece pan the late frames the box's
// within their noise (2, 5, 2 and 2 of about 982 frames at 45 a second, the
// box's 4, 5, 2 and 9), no frame composed on the GPU.
namespace {
struct CoreBandReach {
    int whole = 0;   // D, the whole bars of d
    int frac  = 0;   // rq, r in 65536ths rounded up, [0, 65536)
};
CoreBandReach core_band_reach(double pitch, int grow) {
    assert(pitch > 0.0 && grow >= 0);
    const double d     = (static_cast<double>(grow) * 0.25) / pitch;
    const double whole = std::floor(d);
    CoreBandReach r;
    r.whole = static_cast<int>(whole);
    r.frac  = static_cast<int>(std::ceil((d - whole) * 65536.0));
    if (r.frac >= 65536) {
        ++r.whole;
        r.frac = 0;
    }
    return r;
}
// THE LACK's row constants (above): L_m for m = 0 .. D, subrows, rounded
// down; the rim's L is the grow itself.
constexpr int kCoreBandLackMax = 8;  // D at most 4 (THE COST above), slack
struct CoreBandLack {
    int at[kCoreBandLackMax] = {};
    int rim                  = 0;
};
CoreBandLack core_band_lack(double pitch, int grow, CoreBandReach reach) {
    assert(pitch > 0.0 && grow >= 0);
    assert(reach.whole >= 0 && reach.whole < kCoreBandLackMax);
    CoreBandLack lack;
    lack.rim       = grow;
    const double g = static_cast<double>(grow);
    for (int m = 0; m <= reach.whole; ++m) {
        const double x4  = 4.0 * static_cast<double>(m) * pitch;
        const double arg = g * g - x4 * x4;
        lack.at[m] = arg <= 0.0
                         ? grow
                         : static_cast<int>(std::floor(g - std::sqrt(arg)));
    }
    return lack;
}
// Bar j's grown inner, {i_top, i_bot}, of the row's n bars, each contributor
// pulled back by its lack; {0, 0} where the result is empty. Every existing
// tip is non-negative (the plate's rows from 0), so an integer quotient's
// floor is its truncation.
void core_band_tips(const WaveformColumnRows* row, int n, int j,
                    CoreBandReach reach, const CoreBandLack& lack,
                    int& i_top, int& i_bot) {
    const auto exists = [&](int k) {
        return k >= 0 && k < n && row[k].i_bot > row[k].i_top;
    };
    long long top = std::numeric_limits<long long>::max();
    long long bot = std::numeric_limits<long long>::min();
    // A contribution pulled back by l, each end its own extremum.
    const auto take = [&](long long t, long long b, long long l) {
        top = std::min(top, t + l);
        bot = std::max(bot, b - l);
    };
    if (exists(j)) {
        top = row[j].i_top;
        bot = row[j].i_bot;
    }
    for (int m = 1; m <= reach.whole; ++m) {
        const long long l = lack.at[m];
        if (exists(j - m)) take(row[j - m].i_top, row[j - m].i_bot, l);
        if (exists(j + m)) take(row[j + m].i_top, row[j + m].i_bot, l);
    }
    if (reach.frac > 0) {
        const long long w_far  = reach.frac;
        const long long w_near = 65536 - reach.frac;
        const long long rim    = lack.rim;
        // The contour at f = w_b / 65536 between a and b, the top down and
        // the bottom up; or the flat bar `flat` where it alone exists and
        // the place is on its side of the midpoint; pulled back by the
        // whole grow.
        const auto place = [&](int a, int b, long long w_a, long long w_b,
                               int flat) {
            if (exists(a) && exists(b)) {
                const long long t = w_a * row[a].i_top + w_b * row[b].i_top;
                const long long u = w_a * row[a].i_bot + w_b * row[b].i_bot;
                take(t / 65536, (u + 65535) / 65536, rim);
            } else if (exists(flat) && w_far >= 32768) {
                take(row[flat].i_top, row[flat].i_bot, rim);
            }
        };
        const int right = j + reach.whole;
        const int left  = j - reach.whole;
        place(right, right + 1, w_near, w_far, right + 1);
        place(left - 1, left, w_far, w_near, left - 1);
    }
    if (bot > top) {
        i_top = static_cast<int>(top);
        i_bot = static_cast<int>(bot);
    } else {
        i_top = 0;
        i_bot = 0;
    }
}
}  // namespace
constexpr int kColumnsCapacityStep = 1024;
void GuiGlCanvas::upload_list(const GuiCanvasDrawList& list,
                              const int clip[4]) {
    static std::vector<CanvasInstance>      instances;
    static std::vector<GLshort>             texels;
    static std::vector<std::pair<int, int>> spans;
    static std::vector<float>               pitches;
    spans.clear();
    pitches.clear();
    int max_n = 1;
    // A SPAN'S TEXTURE ROW: its place among the distinct spans in list
    // order, a span two records read (the map's blend's run of pieces on
    // a rung, GuiCanvasSink::plate) sent once.
    const auto row_of = [&](int period, int bars) {
        const std::pair<int, int> span(period, bars);
        const auto it = std::find(spans.begin(), spans.end(), span);
        if (it != spans.end()) return static_cast<int>(it - spans.begin());
        spans.push_back(span);
        max_n = std::max(max_n, bars);
        return static_cast<int>(spans.size()) - 1;
    };
    // A ROW'S PITCH for the core's sideways grow (THE CORE'S BAND GROWN
    // SIDEWAYS, above): its records' least.
    const auto note_row = [&](int period, int bars, float pitch) {
        const std::size_t row = static_cast<std::size_t>(row_of(period, bars));
        if (row == pitches.size())
            pitches.push_back(pitch);
        else
            pitches[row] = std::min(pitches[row], pitch);
    };
    for (const GuiCanvasPrimitive& p : list.prims) {
        if (p.kind != GuiCanvasKind::Plate) continue;
        note_row(p.period, p.bars, p.bars_pitch);
        if (p.bars2 > 0) note_row(p.period2, p.bars2, p.bars2_pitch);
    }
    const int plate_rows = static_cast<int>(spans.size());
    const int rows       = std::max(1, plate_rows);
    const bool core      = list.plate_core;
    const int  per_texel = core ? 4 : 2;
    const bool pack =
        plate_rows > 0 &&
        !(columns_uploaded_ && list.plate_revision == columns_revision_ &&
          spans == columns_spans_ && core == columns_core_ &&
          (!core || list.plate_grow == columns_grow_));
    if (pack)
        texels.assign(static_cast<size_t>(max_n) * rows * per_texel, 0);
    const auto texel = [&](int row, int col) {
        return &texels[(static_cast<size_t>(row) * max_n + col) * per_texel];
    };
    const auto clamp16 = [](int v) {
        assert(v >= -32768 && v <= 32767);
        return static_cast<GLshort>(v);
    };
    const auto pack_row = [&](int to, int period, int bars) {
        const WaveformColumnRows* row =
            list.columns.data() + static_cast<size_t>(period);
        // The row's constants for the core's sideways grow (THE CORE'S BAND
        // GROWN SIDEWAYS, above): its reach and its lacks, from its pitch.
        const double pitch =
            core ? static_cast<double>(pitches[static_cast<size_t>(to)]) : 0.0;
        const CoreBandReach reach =
            core ? core_band_reach(pitch, list.plate_grow) : CoreBandReach{};
        const CoreBandLack lack =
            core ? core_band_lack(pitch, list.plate_grow, reach)
                 : CoreBandLack{};
        for (int j = 0; j < bars; ++j) {
            const WaveformColumnRows& c = row[j];
            GLshort* a = texel(to, j);
            a[0] = clamp16(c.top);
            a[1] = clamp16(c.bot);
            if (core) {
                // The inner's words grown sideways (THE CORE'S BAND GROWN
                // SIDEWAYS, above), read from the row as gathered.
                int i_top = 0;
                int i_bot = 0;
                core_band_tips(row, bars, j, reach, lack, i_top, i_bot);
                a[2] = clamp16(i_top);
                a[3] = clamp16(i_bot);
            }
        }
    };
    if (pack)
        for (std::size_t i = 0; i < spans.size(); ++i)
            pack_row(static_cast<int>(i), spans[i].first, spans[i].second);
    // THE GROUND IN THE CLEAR (architect 2026-12-09): where the list's first
    // record is an unmarked rect on exactly the frame's clip — the ground,
    // render_canvas's record over the waveform area, which on_redraw makes
    // the clip, and which the scrim never marks (GuiCanvasSink::scrim marks
    // from the record after it) — the record is not sent: the frame clears
    // to its word instead (list_clear_, the kept draw's `clear`), and the
    // instances are the records after it. Any other list sends every
    // record and the frame clears to opaque black. THE PROOF THAT THE
    // PICTURE IS THE SAME, BYTE FOR BYTE: inside the clip the record wrote
    // its word at alpha 1 on every pixel (the rect arm, any word: its
    // alpha written 1), which the blend lays as the word exactly over the
    // black, and the clear lays the same bytes — each channel k as k / 255
    // in float, converted to the RGBA8 byte k by the one rounding the
    // record's output took, with nothing dithering (bind_fixed_state) —
    // so the records after it blend over the same pixels. Outside the clip
    // the clear's black stood under the texture, whose every texel there is
    // OPAQUE and so drawn, never discarded (draw_texture draws it on the
    // whole of the viewport less the clip): the backbuffer there is painted
    // by every damage rect that meets it, an opaque fill first
    // (cairo_set_source_rgb: render_background's, or the lane's ground
    // where it overwrites the erase) and the lane's passes over it, none of
    // which clears or writes through it (on_redraw, paint_handler.cpp), a
    // new backbuffer is painted whole by its adoption's full damage
    // (GuiPlatform::adopt_window), and the texture is the backbuffer's
    // (present_frame's upload rule) — so the clear's word is covered there
    // whatever it is. The decision is the clip's: present_frame sends the
    // list again where the clip moved since this upload (list_clip_).
    const GuiCanvasPrimitive* const g =
        list.prims.empty() ? nullptr : &list.prims.front();
    const bool ground = g && clip[2] > 0 && clip[3] > 0 &&
                        g->kind == GuiCanvasKind::Rect && !g->under_scrim &&
                        g->r.x == clip[0] && g->r.y == clip[1] &&
                        g->r.w == clip[2] && g->r.h == clip[3];
    list_clear_ = ground ? g->word : 0xFF000000u;
    for (int i = 0; i < 4; ++i) list_clip_[i] = clip[i];
    instances.clear();
    for (const GuiCanvasPrimitive& p :
         std::span(list.prims).subspan(ground ? 1 : 0)) {
        CanvasInstance in{};
        in.rect[0]  = p.r.x;
        in.rect[1]  = p.r.y;
        in.rect[2]  = p.r.w;
        in.rect[3]  = p.r.h;
        in.param[0] = static_cast<GLint>(p.kind) |
                      (p.under_scrim ? kScrimFlagBit : 0);
        in.param[1] = p.period;
        in.param[2] = p.origin;
        in.param[3] = 0;
        in.words[0] = p.word;
        in.words[1] = p.word2;
        switch (p.kind) {
        case GuiCanvasKind::Rect:
            break;
        case GuiCanvasKind::Tint:
            // The tint's real edges, from the rect's corner (the head's
            // tint paragraph).
            in.bars[0] = p.edges[0];
            in.bars[1] = p.edges[1];
            in.bars[2] = p.edges[2];
            in.bars[3] = p.edges[3];
            break;
        case GuiCanvasKind::Plate:
            in.param[1] = row_of(p.period, p.bars);
            in.bars[0]  = p.bars_x0;
            in.bars[1]  = p.bars_pitch;
            in.bars[2]  = static_cast<GLfloat>(p.bars);
            in.bars[3]  = p.bars_weight;
            if (p.bars2 > 0) {
                // The fade band's fine row (the head's blend arm): its own
                // texture row, transform and count.
                in.param[3] = row_of(p.period2, p.bars2);
                in.fine[0]  = p.bars2_x0;
                in.fine[1]  = p.bars2_pitch;
                in.fine[2]  = static_cast<GLfloat>(p.bars2);
            }
            break;
        }
        instances.push_back(in);
    }
    if (!instances.empty()) {
        glBindBuffer(GL_ARRAY_BUFFER, list_vbo_);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(instances.size() *
                                             sizeof(CanvasInstance)),
                     instances.data(), GL_STREAM_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
    if (pack) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, columns_texture_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        if (max_n > columns_w_ || rows > columns_h_ ||
            core != columns_core_) {
            const int grown_w =
                (max_n + kColumnsCapacityStep - 1) / kColumnsCapacityStep *
                kColumnsCapacityStep;
            columns_w_ = std::max(columns_w_, grown_w);
            columns_h_ = std::max(columns_h_, rows);
            check_texture_size("the plate's bounds texture", columns_w_,
                               columns_h_);
            glTexImage2D(GL_TEXTURE_2D, 0, core ? GL_RGBA16I : GL_RG16I,
                         columns_w_, columns_h_, 0,
                         core ? GL_RGBA_INTEGER : GL_RG_INTEGER, GL_SHORT,
                         nullptr);
            columns_core_ = core;
        }
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, max_n, rows,
                        core ? GL_RGBA_INTEGER : GL_RG_INTEGER, GL_SHORT,
                        texels.data());
        glActiveTexture(GL_TEXTURE0);
        columns_uploaded_ = true;
        columns_revision_ = list.plate_revision;
        columns_spans_    = spans;
        columns_grow_     = list.plate_grow;
    }
    list_instances_  = static_cast<int>(instances.size());
    list_records_    = static_cast<int>(list.prims.size());
    list_generation_ = list.generation;
    list_uploaded_   = true;
}
