package com.warptempo.gui;

import android.content.Context;
import android.graphics.Color;
import androidx.dynamicanimation.animation.SpringForce;
import com.google.android.material.color.MaterialColors;
import com.google.android.material.motion.MotionUtils;
import com.google.android.material.transition.FadeThroughProvider;

/**
 * THE CANVAS'S COLORS, READ ONCE (2026-11-30; the rule's owner is
 * src/gui/gui_theme.h's head, the mapping of each role to what the canvas
 * paints is its canvas_tones_from_scheme): the activity's theme roles the
 * canvas paints in, read with the library's own reader once the theme is
 * final (the palette the device config names laid on it, then
 * super.onCreate, MainActivity.onCreate), so they are the palette's the
 * chrome wears: the tablet's own, the default, or Google's
 * (res/values/themes.xml's head),
 * the five state opacities the canvas uses (the hover's, the press's and the
 * drag's layers, and the disabled state's container and content, architect
 * 2026-12-03: a marker's flag), the scrim's opacity
 * (architect 2026-12-03: the trim shows as Material's scrim over the waveform
 * outside it, src/gui/paint_handler.cpp's paint_trim_scrim), and the theme's
 * two spatial springs, the fast (a flag's corners, its enter, exit and
 * resize and the lane's switch; src/gui/gui_theme.h's canvas_scheme() names
 * every reader) and the default
 * (architect 2026-12-03: the waveform grows or shrinks on it at MAGNIFY's
 * edge, src/gui/app_state.h's AppState::magnify_spring, and a key's camera
 * move, the trim's scrim's edges, the two slides and a moved flag ride it),
 * both the Standard scheme's (architect 2026-12-04, send below), the
 * text highlight's alpha (architect 2026-12-03: the phase reset's lead-in
 * band, src/gui/paint_handler.cpp's paint_phase_reset_lead_in_band), and the
 * canvas's fade's two (architect 2026-12-06: the fade at an open and the
 * score viewer's fade-through, src/gui/canvas_scroll.h's THE FADE): the
 * fade-through's threshold, read off the library's FadeThroughProvider, and
 * the theme's slow effects spring, the Standard scheme's too, the fade's
 * clock (the bottom row's transition is MaterialFadeThrough itself on the
 * library's own clock, MainPageSurface.ROWS_FADE_THROUGH; send below), handed
 * down in one call to MainActivity.nativeCanvasScheme before nativeCreate
 * (the JNI contract, src/gui/android_bridge_glue.cpp's head). Nothing is
 * sent after the start,
 * so after a light / dark switch of the system the canvas keeps the
 * launch's tones until the next launch, and the mixed modes are accepted
 * (architect 2026-11-30).
 */
final class CanvasScheme {
    private CanvasScheme() {}

    // THE ROLES, IN GuiSchemeRole'S ORDER (src/gui/gui_theme.h, the order's
    // one owner): the native takes each color by its index there.
    private static final int[] ROLES = {
        // THE CANVAS'S GROUND, THE LANE'S AND THE WAVEFORM'S (architect
        // 2026-12-04, the canvas on one ground; 2026-12-06, the rows of
        // keys and the bars in the bands round it): the role the window
        // wears behind the canvas, res/values/themes.xml's
        // Base.Theme.Warptempo.Window.
        com.google.android.material.R.attr.colorSurface,
        com.google.android.material.R.attr.colorOnSurface,
        com.google.android.material.R.attr.colorOnSurfaceVariant,
        com.google.android.material.R.attr.colorOutline,
        com.google.android.material.R.attr.colorPrimary,
        com.google.android.material.R.attr.colorOnPrimary,
        com.google.android.material.R.attr.colorSecondary,
        // THE SCRIM'S COLOR: the library's one theme attribute for it,
        // scrimBackground (Material Components 1.14.0: every Material 3 theme
        // sets it, through its MaterialComponents bridge, to
        // mtrl_scrim_color, the spec's scrim role, black, at an alpha of 82
        // of 255; the search view's scrim wears it, mtrl_search_view.xml;
        // the spec's baseline md.sys.color.scrim is black, light and dark,
        // Color, static baseline tokens). Its alpha
        // is dropped at the native as every role's is; the strength crosses
        // as the scrim's own opacity (send, below).
        com.google.android.material.R.attr.scrimBackground,
        // MAGNIFY'S CORE (architect 2026-12-03: "inner core is very helpful
        // for orientation"): the role Material gives a mark on secondary,
        // drawn over the waveform's colorSecondary ink (src/gui/gui_theme.h's
        // canvas_tones_from_scheme).
        com.google.android.material.R.attr.colorOnSecondary,
        // THE PHASE RESET'S LEAD-IN BAND (architect 2026-12-03: "i like
        // tonal band"; "prioritize material truthfulness"): the theme's text
        // highlight, android:textColorHighlight, Material's and Android's
        // own mark for a selected span of content, the tint an editor's
        // selected text wears in this app (TextView reads the same
        // attribute). WHAT IT RESOLVES TO, read (Material Components 1.14.0,
        // its resources; AOSP android-15.0.0_r1, ColorStateList): on a
        // device with dynamic color the library's
        // ThemeOverlay.Material3.DynamicColors.Dark (values-v31; the
        // Expressive overlay MainActivity lays inherits it) sets it to
        // m3_dynamic_dark_highlighted_text, and the light overlay to
        // m3_dynamic_highlighted_text: one-item selectors, the dynamic
        // primary (m3_sys_color_dynamic_dark_primary /
        // _light_primary, at API 34 and up @android:color/system_primary_dark
        // / _light, the tablet's own accent) at android:alpha
        // material_emphasis_medium, 0.6. Under Google's own scheme (and where
        // the platform has no dynamic color) the library's baseline lists at
        // the same alpha: in light m3_highlighted_text on another role,
        // ?attr/colorOnPrimaryContainer, and in dark
        // m3_dark_highlighted_text on the dark baseline's primary,
        // m3_sys_color_dark_primary, named directly, not through the role
        // (Material Components 1.14.0, res/color, read). The reader below takes the list's default color
        // (Resources.getColor gives ColorStateList.getDefaultColor), whose
        // alpha the list's inflation already multiplied in
        // (ColorStateList.modulateColor: round(255 · 0.6) = 153). Its alpha
        // is dropped at the native as every role's is; the strength crosses
        // as its own opacity (send, below).
        android.R.attr.textColorHighlight,
        // AN UNSELECTED ENABLED MARKER'S FLAG (architect 2026-12-04:
        // "tonal. ok to build"): the secondary container role, the tonal
        // toggle icon button's own unselected container, and its text the
        // toggle's colorOnSecondaryContainer (src/gui/gui_theme.h's
        // canvas_tones_from_scheme owns why).
        com.google.android.material.R.attr.colorSecondaryContainer,
        com.google.android.material.R.attr.colorOnSecondaryContainer,
        // A SELECTED DISABLED MARKER'S FLAG (architect 2026-12-04: "A
        // disabled selected marker should look different"): the primary
        // container role and its content role, Material's pair (the spec's
        // Color roles, read: "On primary container: Text and icons against
        // primary container"; src/gui/gui_theme.h's canvas_tones_from_scheme
        // owns why).
        com.google.android.material.R.attr.colorPrimaryContainer,
        com.google.android.material.R.attr.colorOnPrimaryContainer,
    };

    // The index of `attr` in ROLES, so a reader of one role's color names the
    // role and restates no position of the order.
    private static int roleIndex(int attr) {
        for (int i = 0; i < ROLES.length; ++i) {
            if (ROLES[i] == attr) return i;
        }
        throw new IllegalStateException("CanvasScheme: a role not in ROLES");
    }

    // Reads every role off the themed context `themed` (the activity), the
    // five state opacities off their owner, res/values/canvas.xml, the
    // scrim's opacity off the library, the three springs off the theme, the
    // text highlight's opacity off the highlight's own color as read, and
    // the fade-through's threshold off the library, and sends them down.
    // THE SCRIM'S OPACITY IS THE LIBRARY'S TOKEN, read as it stands:
    // m3_comp_scrim_container_opacity, 0.32 (Material Components 1.14.0,
    // res/values only, no version override), the number every Material 3
    // dialog theme dims the window behind it by (android:backgroundDimAmount)
    // and the spec's "Scrims use the scrim color role at an opacity of 32%"
    // (Elevation, Applying elevation).
    // THE SPRING IS READ AS MaterialButton READS ITS PRESS MORPH'S
    // (MaterialButton.createSpringForce, Material Components 1.14.0): the
    // library's MotionUtils.resolveThemeSpringForce on the theme's
    // motionSpringFastSpatial, with that call's own fallback style, so the
    // canvas restates neither number. THE THEME'S MOTION SCHEME IS MATERIAL'S
    // STANDARD (architect 2026-12-04; res/values/hover.xml's
    // Base.Theme.Warptempo owns the rule and the spec it reads), so its
    // motionSpringFastSpatial is Motion.Material3.Spring.Standard.Fast.Spatial:
    // damping m3_sys_motion_standard_spring_fast_spatial_damping 0.9,
    // stiffness m3_sys_motion_standard_spring_fast_spatial_stiffness 1400.
    // THE DEFAULT SPATIAL SPRING IS READ THE SAME WAY, on the theme's
    // motionSpringDefaultSpatial (Material Components 1.14.0, res/values: an
    // attribute of the library's, which the app's base theme sets to
    // Motion.Material3.Spring.Standard.Default.Spatial: damping
    // m3_sys_motion_standard_spring_default_spatial_damping 0.9, stiffness
    // m3_sys_motion_standard_spring_default_spatial_stiffness 700). No class
    // of the library reads that attribute in 1.14.0, so the fallback style is
    // ours, the fast call's pattern: the Standard scheme's Default Spatial,
    // worn only by a theme that lacks the attribute. THE SLOW EFFECTS SPRING
    // IS READ THE SAME WAY (architect 2026-12-06, the canvas's fade,
    // src/gui/canvas_scroll.h's THE FADE, which says why this one), on the
    // theme's motionSpringSlowEffects (Material Components 1.14.0, res/values,
    // read: an attribute of the library's, which the app's base theme names
    // with the other five, res/values/hover.xml, as
    // Motion.Material3.Spring.Standard.Slow.Effects: damping
    // m3_sys_motion_standard_spring_slow_effects_damping 1, stiffness
    // m3_sys_motion_standard_spring_slow_effects_stiffness 800, res/values
    // only, no version override). No class of the library reads that
    // attribute in 1.14.0, so its fallback style is ours, the same pattern:
    // the Standard scheme's Slow Effects. THE THEME'S ATTRIBUTES AND THE
    // THREE FALLBACKS NAME THE SAME STYLES.
    // THE THREE PAIRS' CHARACTER, THE ONE STATEMENT OF IT (mass 1, a start
    // from rest; the arithmetic of SpringForce's underdamped and critically
    // damped arms, which the canvas's port runs, src/gui/spring_physics.h).
    // THE TWO SPATIAL PAIRS are under-damped,
    // so the value crosses its end once and comes back, by
    // exp(−π · 0.9 / √(1 − 0.9²)) = 0.152 % of the travel at its crest:
    // under a device px for a travel under about 650 px (a flag's width, a
    // corner, a bar's growth), about 3.5 px for a panel's 2,304, and a
    // camera's flight over many windows that share of its whole travel
    // (src/gui/canvas_scroll.h's THE CAMERA IN FLIGHT, 3, says what shows of
    // it at a wall). THE DEFAULT, ω0 = √700 = 26.46
    // rad/s, ωd = ω0 √(1 − 0.9²) = 11.53 rad/s: the first crossing of the end
    // 233 ms in, the crest at π / ωd = 272 ms, back at the end 506 ms in.
    // THE FAST, ω0 = √1400 = 37.42 rad/s, ωd = 16.31 rad/s: the first
    // crossing 165 ms in, the crest 193 ms, back at the end 358 ms in.
    // THE SLOW EFFECTS PAIR is critically damped, a ratio of exactly 1: the
    // value never crosses its end and has no crest, as the spec asks of an
    // effects spring ("where there shouldn't be any overshoot"); ω0 = √800 =
    // 28.28 rad/s, its share of the travel still to go (1 + ω0·t)·e^(−ω0·t),
    // within half an 8-bit step of the end (0.5 / 255 of the travel) 300 ms
    // in. Where each canvas motion comes to rest is its own minimum visible
    // change's (each motion's owner says).
    // THE FADE-THROUGH'S THRESHOLD IS READ AS MaterialFadeThrough's PROVIDER
    // HOLDS IT (Material Components 1.14.0, read): FadeThroughProvider's own
    // getProgressThreshold on a fresh provider, its default the library's
    // FADE_THROUGH_THRESHOLD, 0.35, the progress at which the outgoing
    // content is gone and the incoming begins (createAppear and
    // createDisappear); the canvas runs it on the share of its spring
    // (src/gui/canvas_scroll.h's THE FADE).
    static void send(Context themed) {
        final int[] argb = new int[ROLES.length];
        for (int i = 0; i < ROLES.length; ++i) {
            argb[i] = MaterialColors.getColor(themed, ROLES[i], "CanvasScheme");
        }
        final float hover =
                themed.getResources().getFloat(R.dimen.hover_state_layer_opacity);
        final float pressed =
                themed.getResources().getFloat(R.dimen.pressed_state_layer_opacity);
        final float dragged =
                themed.getResources().getFloat(R.dimen.dragged_state_layer_opacity);
        final float disabledContainer =
                themed.getResources().getFloat(R.dimen.disabled_container_opacity);
        final float disabledContent =
                themed.getResources().getFloat(R.dimen.disabled_content_opacity);
        final float scrim = themed.getResources().getFloat(
                com.google.android.material.R.dimen.m3_comp_scrim_container_opacity);
        final SpringForce spring = MotionUtils.resolveThemeSpringForce(
                themed,
                com.google.android.material.R.attr.motionSpringFastSpatial,
                com.google.android.material.R.style
                        .Motion_Material3_Spring_Standard_Fast_Spatial);
        final SpringForce defaultSpring = MotionUtils.resolveThemeSpringForce(
                themed,
                com.google.android.material.R.attr.motionSpringDefaultSpatial,
                com.google.android.material.R.style
                        .Motion_Material3_Spring_Standard_Default_Spatial);
        final SpringForce slowEffectsSpring = MotionUtils.resolveThemeSpringForce(
                themed,
                com.google.android.material.R.attr.motionSpringSlowEffects,
                com.google.android.material.R.style
                        .Motion_Material3_Spring_Standard_Slow_Effects);
        // THE TEXT HIGHLIGHT'S OPACITY: the alpha byte of the color read for
        // its role above, over 255 (0.6 on the tablet: 153 / 255), so the
        // strength is the theme's own and none is ours.
        final int highlight = argb[roleIndex(android.R.attr.textColorHighlight)];
        final float highlightOpacity = Color.alpha(highlight) / 255f;
        final float fadeThreshold = new FadeThroughProvider().getProgressThreshold();
        MainActivity.nativeCanvasScheme(argb, hover, pressed, dragged,
                disabledContainer, disabledContent, scrim,
                spring.getDampingRatio(), spring.getStiffness(),
                defaultSpring.getDampingRatio(), defaultSpring.getStiffness(),
                highlightOpacity, fadeThreshold,
                slowEffectsSpring.getDampingRatio(),
                slowEffectsSpring.getStiffness());
    }
}
