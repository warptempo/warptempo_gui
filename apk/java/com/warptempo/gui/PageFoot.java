package com.warptempo.gui;

import android.view.LayoutInflater;
import android.widget.Button;
import android.widget.LinearLayout;
import com.google.android.material.button.MaterialButton;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * THE FOOT ROW OF A LIST PAGE'S OWN BUTTONS, one owner for the three pages
 * that carry one: the trim presets', the BPM form's (PresetsBpmSurface) and
 * the projects page's (PickerSettingsSurface; architect 2026-12-08: the
 * projects page takes the trim presets' shape whole). Its content is
 * layout/presets_bpm_foot.xml, inflated by the page's shell into the band
 * (PageShell: the band, its 64 dp and its ends).
 *
 * <p>THE MODEL'S BUTTONS IN THE MODEL'S ORDER, flush right, each an
 * OverlayAct sent through the page's `Act`, greyed as the model greys it:
 * a glyph key where this class's table draws the name (GLYPHS: the
 * highlight's walk pair, their drawings here, their hover names and their
 * accessibility labels the model's words, UiKeys.name), THE PAGE'S MAIN ACT,
 * Render, the foot's one filled button (MAIN_ACT), and every other button
 * the docked toolbar's text button wearing its word (values/styles.xml's
 * Widget.Warptempo.FootKey, Widget.Warptempo.FootMain and
 * Widget.Warptempo.FootWord; architect 2026-12-07). The page hands over the
 * buttons it shows here, its leave act left out (the leave act is the
 * page's back arrow and no foot button).
 *
 * <p>THE HOLD: a button whose model carries a hold line (Button.hold; the
 * trim presets' Render, whose hold is Render All) sends its long click held,
 * at the system's delay, the pointer still down, and the lift then sends
 * nothing; its hover name is its word and that line. A button that REPEATS
 * (Button.repeats: the highlight's walk pair; architect 2026-12-11, the rule
 * at app_state.h's redesign_button_repeats) runs its plain act while held,
 * the run UiKeys.Repeat's, which owns its start, its rate and its end. Every
 * other button takes no long-click listener: its long press is a tap at the
 * lift, or, on a key, the system's tooltip (UiKeys' class comment, the same
 * rule). THE ROW REBINDS AT EVERY MODEL, and a run's own steps bring models:
 * the run survives them, its button's Repeat bound again to the same act
 * (UiKeys.Repeat.on keeps a run in flight), and only a new layout of the row,
 * whose old views leave their window, ends it.
 *
 * <p>The views stand across models while the names stay the same, rebound in
 * place; a change of the names lays the row out anew. Each act is looked up
 * by name in the model the page shows when it is sent (the page's `Act`), so
 * an act whose button has left finds nothing to send.
 */
final class PageFoot {

    /** The page's road for a button's act: its name, and whether held. */
    interface Act {
        void send(String name, boolean held);
    }

    /**
     * A page's main act, its Render (TrimPresetsButtonAct, BpmFormButtonAct):
     * THE FOOT'S ONE FILLED BUTTON (the class comment), told from the other
     * words by its name, as the glyph keys are by theirs (GLYPHS). The
     * projects page has none (ProjectsButtonAct: its act is a row's tap).
     */
    private static final String MAIN_ACT = "Render";

    /** The glyph buttons' drawings, by the overlay button's name: each a
     *  default icon button's filled face (MainPageSurface's THE DRAWINGS). */
    private static final Map<String, Integer> GLYPHS = new HashMap<>();
    static {
        GLYPHS.put("HighlightDown", R.drawable.ic_keyboard_arrow_down_filled);
        GLYPHS.put("HighlightUp", R.drawable.ic_keyboard_arrow_up_filled);
    }

    private final LinearLayout row;
    private final Act act;
    // The row's buttons, by name, in the order last laid out.
    private final List<String> names = new ArrayList<>();
    private final Map<String, MaterialButton> views = new HashMap<>();
    // Each button's run (UiKeys.Repeat), by name, made with its view.
    private final Map<String, UiKeys.Repeat> repeats = new HashMap<>();

    /** The foot of `shell`, built with layout/presets_bpm_foot.xml. */
    PageFoot(PageShell shell, Act act) {
        this.row = shell.find(R.id.presets_bpm_foot_buttons);
        this.act = act;
    }

    /** The row shown with `foot`, the model's buttons but the leave act. */
    void bind(List<UiModels.Button> foot) {
        if (!sameNames(foot)) {
            for (UiKeys.Repeat r : repeats.values()) r.off();
            row.removeAllViews();
            names.clear();
            views.clear();
            repeats.clear();
            final LayoutInflater inflater = LayoutInflater.from(row.getContext());
            for (UiModels.Button b : foot) {
                final Integer glyph = GLYPHS.get(b.name);
                final int layout = glyph != null ? R.layout.presets_bpm_key
                        : b.name.equals(MAIN_ACT) ? R.layout.presets_bpm_main
                        : R.layout.presets_bpm_word;
                final MaterialButton view =
                        (MaterialButton) inflater.inflate(layout, row, false);
                if (glyph != null) view.setIconResource(glyph);
                final String name = b.name;
                view.setOnClickListener(v -> act.send(name, false));
                row.addView(view);
                HoverLayer.seat(view);
                names.add(name);
                views.put(name, view);
                repeats.put(name, new UiKeys.Repeat(view));
            }
        }
        for (UiModels.Button b : foot) {
            face(views.get(b.name), repeats.get(b.name), b, GLYPHS.containsKey(b.name));
        }
    }

    /**
     * A button's face from its model: enabled, the word (a word button
     * wears it, a key names itself by it on hover and is labeled by it,
     * UiKeys.name), the hold or the run (`repeat`, the button's own). A
     * WORD BUTTON'S LABEL IS ITS WORD AS IT WEARS IT, its text, the same
     * words a key's label takes from its hover name's first line, so it gets
     * no content description; its tooltip stands only where its hold gives
     * it a second line.
     */
    private void face(Button view, UiKeys.Repeat repeat, UiModels.Button b, boolean glyph) {
        view.setEnabled(b.enabled);
        if (glyph) {
            UiKeys.name(view, b.word, b.hold);
        } else {
            view.setText(b.word);
            view.setTooltipText(b.hold.isEmpty() ? null : b.word + "\n" + b.hold);
        }
        final String name = b.name;
        if (!b.hold.isEmpty()) {
            repeat.off();
            view.setOnLongClickListener(v -> {
                act.send(name, true);
                return true;
            });
        } else if (b.repeats) {
            repeat.on(() -> act.send(name, false));
        } else {
            repeat.off();
        }
    }

    private boolean sameNames(List<UiModels.Button> buttons) {
        if (buttons.size() != names.size()) return false;
        for (int i = 0; i < buttons.size(); ++i) {
            if (!buttons.get(i).name.equals(names.get(i))) return false;
        }
        return true;
    }
}
