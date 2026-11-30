package com.warptempo.gui;

import android.content.Context;
import com.google.android.material.color.MaterialColors;

/**
 * THE CANVAS'S COLORS, READ ONCE (2026-11-30; the rule's owner is
 * src/gui/gui_theme.h's head, the mapping of each role to what the canvas
 * paints is its canvas_tones_from_scheme): the activity's theme roles the
 * canvas paints in, read with the library's own reader once the theme is
 * applied (Material dynamic color and super.onCreate, MainActivity.onCreate),
 * and the two state-layer opacities the canvas uses, handed down in one call
 * to MainActivity.nativeCanvasScheme before nativeCreate (the JNI contract,
 * src/gui/android_bridge_glue.cpp's head). Nothing is sent after the start,
 * so after a light / dark switch of the system the canvas keeps the
 * launch's tones until the next launch, and the mixed modes are accepted
 * (architect 2026-11-30).
 */
final class CanvasScheme {
    private CanvasScheme() {}

    // THE ROLES, IN GuiSchemeRole'S ORDER (src/gui/gui_theme.h, the order's
    // one owner): the native takes each color by its index there.
    private static final int[] ROLES = {
        com.google.android.material.R.attr.colorSurface,
        com.google.android.material.R.attr.colorOnSurface,
        com.google.android.material.R.attr.colorOnSurfaceVariant,
        com.google.android.material.R.attr.colorOutline,
        com.google.android.material.R.attr.colorOutlineVariant,
        com.google.android.material.R.attr.colorPrimary,
        com.google.android.material.R.attr.colorOnPrimary,
        com.google.android.material.R.attr.colorSecondary,
        com.google.android.material.R.attr.colorOnSecondary,
    };

    // Reads every role off the themed context `themed` (the activity) and the
    // two opacities off their owners — the hover's res/values/hover.xml, the
    // press's res/values/canvas.xml — and sends them down.
    static void send(Context themed) {
        final int[] argb = new int[ROLES.length];
        for (int i = 0; i < ROLES.length; ++i) {
            argb[i] = MaterialColors.getColor(themed, ROLES[i], "CanvasScheme");
        }
        final float hover =
                themed.getResources().getFloat(R.dimen.hover_state_layer_opacity);
        final float pressed =
                themed.getResources().getFloat(R.dimen.pressed_state_layer_opacity);
        MainActivity.nativeCanvasScheme(argb, hover, pressed);
    }
}
