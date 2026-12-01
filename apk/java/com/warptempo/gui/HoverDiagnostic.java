package com.warptempo.gui;

import android.content.Context;
import android.view.ContextThemeWrapper;
import android.view.View;

/**
 * DIAGNOSTIC: THE HOVER DIAGNOSTIC BUILD's choices, by control. The matrix
 * and what each variant switches is stated once, in res/values/hover_diagnostic.xml's
 * head; each method below names its row of that matrix, and each caller
 * marks its site with a DIAGNOSTIC comment.
 */
final class HoverDiagnostic {

    private HoverDiagnostic() {}

    // DIAGNOSTIC: A, the settings page's row variants, as RecyclerView view
    // types: TODAY the unchanged row (rows 0, 4, 5, 9 and any row past the
    // table), the letters the variants.
    static final int TODAY = 0;
    private static final char[] SETTINGS_VARIANTS = {
        'A', 'B', 'C', 'D', 0, 0, 'E', 'F', 'G',
    };

    /** DIAGNOSTIC: A, the view type of the settings page's row at `position`. */
    static int settingsRowType(int position) {
        if (position < 0 || position >= SETTINGS_VARIANTS.length) return TODAY;
        final char v = SETTINGS_VARIANTS[position];
        return v == 0 || v == 'A' ? TODAY : v;
    }

    /** DIAGNOSTIC: A, the letter shown after a row's name, " [B]", or "". */
    static String settingsRowLabel(int position) {
        if (position < 0 || position >= SETTINGS_VARIANTS.length) return "";
        final char v = SETTINGS_VARIANTS[position];
        return v == 0 ? "" : " [" + v + "]";
    }

    /** DIAGNOSTIC: A, F is the classic row (no card, no ListItemLayout). */
    static boolean settingsRowClassic(int type) {
        return type == 'F';
    }

    /** DIAGNOSTIC: A, the row's layout for its view type. */
    static int settingsRowLayout(int type) {
        return settingsRowClassic(type)
                ? R.layout.hover_diagnostic_settings_row_classic
                : R.layout.picker_settings_row;
    }

    /**
     * DIAGNOSTIC: A, the context a card row is inflated in: the variant's
     * theme overlay, which points listItemCardViewStyle at its card style.
     */
    static Context settingsRowContext(Context context, int type) {
        final int overlay;
        switch (type) {
            case 'B': overlay = R.style.ThemeOverlay_Warptempo_HoverDiagnostic_RowB; break;
            case 'C': overlay = R.style.ThemeOverlay_Warptempo_HoverDiagnostic_RowC; break;
            case 'D': overlay = R.style.ThemeOverlay_Warptempo_HoverDiagnostic_RowD; break;
            case 'E': overlay = R.style.ThemeOverlay_Warptempo_HoverDiagnostic_RowE; break;
            case 'G': overlay = R.style.ThemeOverlay_Warptempo_HoverDiagnostic_RowG; break;
            default: return context;
        }
        return new ContextThemeWrapper(context, overlay);
    }

    /** DIAGNOSTIC: B2, Warp / Phase Reset's pair stays stock (no HoverFill.container). */
    static boolean pairStock(int pairId) {
        return pairId == R.id.pair_markers;
    }

    /** DIAGNOSTIC: B4, the three-dot menu is stock (no HoverFill.rows, the stock row style). */
    static boolean menuStock(View familyKey) {
        return familyKey.getId() == R.id.key_overflow;
    }

    /** DIAGNOSTIC: B4, the context a family's menu is built in. */
    static Context menuContext(View familyKey) {
        final Context context = familyKey.getContext();
        return menuStock(familyKey)
                ? new ContextThemeWrapper(context,
                        R.style.ThemeOverlay_Warptempo_HoverDiagnostic_StockMenu)
                : context;
    }

    /** DIAGNOSTIC: B5, the value list's rows are stock; the project picker's stay ours. */
    static boolean choiceStock(int owner) {
        return owner == UiModels.Overlay.OWNER_VALUE_LIST;
    }

    /** DIAGNOSTIC: B5, the single-choice dialog's theme override (0: the theme's own). */
    static int choiceTheme(int owner) {
        return choiceStock(owner)
                ? R.style.ThemeOverlay_Warptempo_HoverDiagnostic_StockChoice
                : 0;
    }

    /** DIAGNOSTIC: B3, the trim presets page's word button layout: "Save As" stock. */
    static int presetsWordLayout(String name) {
        return "SaveAs".equals(name)
                ? R.layout.hover_diagnostic_presets_word_stock
                : R.layout.presets_bpm_word;
    }
}
