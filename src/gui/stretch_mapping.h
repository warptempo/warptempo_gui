#pragma once
// THE STRETCH'S PICTURE, HWUI'S MAPPING PORTED (architect 2026-11-29: the
// waveform stretches at the song's ends like a stock Android list). On
// Android 12 and later a list at its edge is drawn stretched by HWUI: the
// list's content is rendered into a layer as it would stand at the edge and
// the layer is drawn through a shader that samples it at a mapped
// coordinate. This file is that mapping, a port of the Android Open Source
// Project's libs/hwui/effects/StretchEffect.cpp (platform/frameworks/base at
// the tag android-15.0.0_r1; Apache-2.0, THIRD_PARTY.md): the shader's
// functions as written there (computeOverscroll and the two it calls, the
// names kept), the uniforms as StretchEffect::getShader computes them (less
// uScrollX, which it sets to 0, and uMaxStretchIntensity, which its shader
// declares and never reads), and
// the emptiness test of StretchEffect.h. ITS ONE READER IS THE GL CANVAS'S
// STRETCH PASS (GuiGlCanvas::present_frame, gl_canvas.cpp), which owns how
// the frame becomes the layer; what the stretch vector is each frame is
// scroll_physics.h's (the edge's distance through gui_stretch_vector, the
// two edges' vectors added with their signs as RenderNode.stretch merges
// them: positive stretches from the start edge, negative from the end).
//
// THE MAPPING, for an output place x in a row `width` px long and a stretch
// vector o: o > 0 pins the row's start (x = 0) and shows the layer's
// [0, width / (1 + o)] over the whole row; o < 0 pins its end and shows
// [width · |o| / (1 + |o|), width]; the stretch is not uniform, a place's
// share of it growing toward the pinned edge by INTERPOLATION_STRENGTH_VALUE
// (0.7 of it follows the place, 0.3 is constant). ONE AXIS: a horizontally
// scrolling list's vector has no vertical part, and the vertical half of
// HWUI's shader is then the identity, so it is not carried.
//
// AND THE GIVE OF A ZOOM'S LIMIT, OURS (architect 2026-12-03, on his glass of
// the barrel at the deepest zoom-in: "it shhould anchor on the zoom stem,
// using the wall only when user is at 0/eof"; to the rule "a pan's wall
// stretches at the wall, a zoom's limit gives about the stem", "yes";
// canvas_scroll.h's THE WALLS, the rule's one statement). THE PLATFORM HAS NO
// GIVE FOR A SCALE'S LIMIT: EdgeEffect is a scroll's edge, and
// ScaleGestureDetector keeps no velocity and feeds no edge. So the strength
// is the stretch's own — the edge's distance through dampStretchVector
// (gui_stretch_vector, scroll_physics.h), about 0.032 at its greatest, the
// borrowing — and the picture is ours: A UNIFORM HORIZONTAL SCALE OF THE
// RECT'S ROWS ABOUT A PIVOT, the place an output x reads being
// pivot + (x − pivot) / factor (gui_give_scale below), composed after the
// stretch's own mapping where both stand on one frame (the stretch's output
// place goes through the give), linear between two texels as the stretch
// reads, and A PLACE THE GIVE PUTS OUTSIDE THE ROW (a shrunk picture's two
// margins) THE PLAIN GROUND OF ITS ROW, the slide's gap's rule along x (the
// lane's tone over the lane's rows, the waveform's ground under them).

#include <cmath>

// StretchEffect.h, NON_ZERO_EPSILON and isZero: "This should be good for
// 1/25,000 of a screen and should be good for screens with less than ~8000
// pixels in one dimension with only 1/4 pixel cut-off." A vector no longer
// than this is no stretch (StretchEffect::isEmpty): HWUI then draws the
// layer plainly, and the canvas draws its frame as it draws every other.
inline constexpr float kStretchNonZeroEpsilon = 0.00004f;
inline bool gui_stretch_vector_empty(float vector) {
    return std::fabs(vector) <= kStretchNonZeroEpsilon;
}

// A FRAME WITH NEITHER A STRETCH NOR A GIVE (GuiCanvasDrawList::Stretch's
// `vector` and `give`): each under the same test, the give's damped vector
// being the stretch's own number. Its readers: the GL canvas's choice of the
// stretch pass (present_frame) and the slide's and the fade's yield to that
// pass (GuiInputHandler::step_canvas_slide, step_canvas_fade).
inline bool gui_stretch_frame_empty(float vector, float give) {
    return gui_stretch_vector_empty(vector) && gui_stretch_vector_empty(give);
}

// THE GIVE'S FACTOR (the head's THE GIVE), from the frame's signed give g,
// the zoom-fed edges' damped vectors merged as the stretch's are (the
// start's positive, the end's negative): PAST THE DEEPEST ZOOM-IN, g = v > 0,
// the picture MAGNIFIED by 1 + v; PAST THE WHOLE SONG, g = −v < 0, SHRUNK by
// 1 / (1 + v); 1 at g = 0.
inline float gui_give_scale(float give) {
    return give >= 0.0f ? 1.0f + give : 1.0f / (1.0f - give);
}

// StretchEffect.cpp, INTERPOLATION_STRENGTH_VALUE.
inline constexpr float kStretchInterpolationStrength = 0.7f;

// THE UNIFORMS OF ONE AXIS, as StretchEffect::getShader sets them from the
// layer's width and the vector's x (each member the uniform's own name less
// its axis letter): the affected distance and the viewport are the WHOLE
// width, so the whole row stretches.
struct GuiStretchUniforms {
    float overscroll                = 0.0f;  // uOverscrollX
    float stretch_affected_dist     = 0.0f;  // uStretchAffectedDistX = width
    float distance_stretched        = 0.0f;  // uDistanceStretchedX = width / (1 + |overscroll|)
    float inverse_distance_stretched = 0.0f; // uInverseDistanceStretchedX = 1 / width
    float dist_diff                 = 0.0f;  // uDistDiffX = distance stretched − width
    float viewport_width            = 0.0f;  // viewportWidth = width
};
inline GuiStretchUniforms gui_stretch_uniforms(float width, float vector) {
    GuiStretchUniforms u;
    u.overscroll                 = vector;
    u.stretch_affected_dist      = width;
    u.distance_stretched         = width / (1.0f + std::fabs(vector));
    u.inverse_distance_stretched = 1.0f / width;
    u.dist_diff                  = u.distance_stretched - width;
    u.viewport_width             = width;
    return u;
}

// THE STRETCH PASS'S FRAGMENT SHADER (GLSL ES 3.00; its vertex shader is the
// GL canvas's full-viewport triangle). u_frame is the frame as the canvas
// drew it, the layer; u_rect the stretched rows' rect in GL window px (x, y
// of its lower left corner, width, height). OUTSIDE THE RECT the frame's own
// texel is placed, never filtered (texelFetch at the fragment's pixel), so
// every other row of the surface is the frame's bytes. INSIDE IT the
// fragment's place in the row, measured from the rect's left edge at the
// pixel's center as HWUI's local coordinate is, goes through
// computeOverscroll — the three functions below are StretchEffect.cpp's,
// their arithmetic and names unchanged — and the layer is read at the place
// it answers, IN THE FRAGMENT'S OWN ROW: clamped into the row's own texels
// (the layer shader's SkTileMode::kClamp) and LINEAR between the two texels
// beside it (its SkFilterMode::kLinear), written out as their mix so no row
// reads another's. THE GIVE (the head's): where u_give_inverse is not 1 the
// place computeOverscroll answers goes once more through the give,
// u_pivot + (place − u_pivot) · u_give_inverse (u_pivot in px from the rect's
// left edge, u_give_inverse 1 / gui_give_scale), and a place that falls
// outside [0, width) is the plain ground of the fragment's row — u_lane over
// the surface rows above u_lane_end, u_ground from it down (u_height the
// surface's height, GL's rows running up), written as the list's words are,
// k / 255 a channel, alpha 1 — the slide's gap's rule along x
// (kSlideFragmentShader, gl_canvas.cpp). A FRAME WITH NO GIVE takes none of
// this: its u_give_inverse is 1 and the pixel is the stretch's alone, byte
// for byte. ONE FETCH A PIXEL STILL, two taps.
constexpr const char* kStretchFragmentShader =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "uniform highp sampler2D u_frame;\n"
    "uniform vec4 u_rect;\n"
    "uniform float uOverscrollX;\n"
    "uniform float uStretchAffectedDistX;\n"
    "uniform float uDistanceStretchedX;\n"
    "uniform float uInverseDistanceStretchedX;\n"
    "uniform float uDistDiffX;\n"
    "uniform float viewportWidth;\n"
    "uniform float uInterpolationStrength;\n"
    "uniform float u_give_inverse;\n"
    "uniform float u_pivot;\n"
    "uniform int u_height;\n"
    "uniform int u_lane_end;\n"
    "uniform uint u_lane;\n"
    "uniform uint u_ground;\n"
    "out vec4 o_color;\n"
    "vec3 word_rgb(uint w) {\n"
    "    return vec3(float((w >> 16u) & 255u), float((w >> 8u) & 255u),\n"
    "                float(w & 255u)) / 255.0;\n"
    "}\n"
    "float easeIn(float t, float d) {\n"
    "    return t * d;\n"
    "}\n"
    "float computeOverscrollStart(\n"
    "    float inPos,\n"
    "    float overscroll,\n"
    "    float uStretchAffectedDist,\n"
    "    float uInverseStretchAffectedDist,\n"
    "    float distanceStretched,\n"
    "    float interpolationStrength\n"
    ") {\n"
    "    float offsetPos = uStretchAffectedDist - inPos;\n"
    "    float posBasedVariation = mix(\n"
    "            1. ,easeIn(offsetPos, uInverseStretchAffectedDist), interpolationStrength);\n"
    "    float stretchIntensity = overscroll * posBasedVariation;\n"
    "    return distanceStretched - (offsetPos / (1. + stretchIntensity));\n"
    "}\n"
    "float computeOverscrollEnd(\n"
    "    float inPos,\n"
    "    float overscroll,\n"
    "    float reverseStretchDist,\n"
    "    float uStretchAffectedDist,\n"
    "    float uInverseStretchAffectedDist,\n"
    "    float distanceStretched,\n"
    "    float interpolationStrength,\n"
    "    float viewportDimension\n"
    ") {\n"
    "    float offsetPos = inPos - reverseStretchDist;\n"
    "    float posBasedVariation = mix(\n"
    "            1. ,easeIn(offsetPos, uInverseStretchAffectedDist), interpolationStrength);\n"
    "    float stretchIntensity = (-overscroll) * posBasedVariation;\n"
    "    return viewportDimension - (distanceStretched - (offsetPos / (1. + stretchIntensity)));\n"
    "}\n"
    "float computeOverscroll(\n"
    "    float inPos,\n"
    "    float overscroll,\n"
    "    float uStretchAffectedDist,\n"
    "    float uInverseStretchAffectedDist,\n"
    "    float distanceStretched,\n"
    "    float distanceDiff,\n"
    "    float interpolationStrength,\n"
    "    float viewportDimension\n"
    ") {\n"
    "  if (overscroll > 0.) {\n"
    "    if (inPos <= uStretchAffectedDist) {\n"
    "        return computeOverscrollStart(\n"
    "          inPos,\n"
    "          overscroll,\n"
    "          uStretchAffectedDist,\n"
    "          uInverseStretchAffectedDist,\n"
    "          distanceStretched,\n"
    "          interpolationStrength\n"
    "        );\n"
    "    } else {\n"
    "        return distanceDiff + inPos;\n"
    "    }\n"
    "  } else if (overscroll < 0.) {\n"
    "    float stretchAffectedDist = viewportDimension - uStretchAffectedDist;\n"
    "    if (inPos >= stretchAffectedDist) {\n"
    "        return computeOverscrollEnd(\n"
    "          inPos,\n"
    "          overscroll,\n"
    "          stretchAffectedDist,\n"
    "          uStretchAffectedDist,\n"
    "          uInverseStretchAffectedDist,\n"
    "          distanceStretched,\n"
    "          interpolationStrength,\n"
    "          viewportDimension\n"
    "        );\n"
    "    } else {\n"
    "        return -distanceDiff + inPos;\n"
    "    }\n"
    "  } else {\n"
    "    return inPos;\n"
    "  }\n"
    "}\n"
    "void main() {\n"
    "    ivec2 pixel = ivec2(gl_FragCoord.xy);\n"
    "    vec2 local = gl_FragCoord.xy - u_rect.xy;\n"
    "    if (local.x < 0.0 || local.y < 0.0 ||\n"
    "        local.x >= u_rect.z || local.y >= u_rect.w) {\n"
    "        o_color = vec4(texelFetch(u_frame, pixel, 0).rgb, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    float outU = computeOverscroll(\n"
    "        local.x,\n"
    "        uOverscrollX,\n"
    "        uStretchAffectedDistX,\n"
    "        uInverseDistanceStretchedX,\n"
    "        uDistanceStretchedX,\n"
    "        uDistDiffX,\n"
    "        uInterpolationStrength,\n"
    "        viewportWidth\n"
    "    );\n"
    "    if (u_give_inverse != 1.0) {\n"
    "        outU = u_pivot + (outU - u_pivot) * u_give_inverse;\n"
    "        if (outU < 0.0 || outU >= u_rect.z) {\n"
    "            bool lane = u_height - 1 - pixel.y < u_lane_end;\n"
    "            o_color = vec4(word_rgb(lane ? u_lane : u_ground), 1.0);\n"
    "            return;\n"
    "        }\n"
    "    }\n"
    "    float texel = clamp(outU, 0.5, u_rect.z - 0.5) - 0.5;\n"
    "    float left = floor(texel);\n"
    "    int x0 = int(u_rect.x) + int(left);\n"
    "    int x1 = min(x0 + 1, int(u_rect.x) + int(u_rect.z) - 1);\n"
    "    vec3 a = texelFetch(u_frame, ivec2(x0, pixel.y), 0).rgb;\n"
    "    vec3 b = texelFetch(u_frame, ivec2(x1, pixel.y), 0).rgb;\n"
    "    o_color = vec4(mix(a, b, texel - left), 1.0);\n"
    "}\n";
