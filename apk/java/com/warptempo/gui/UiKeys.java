package com.warptempo.gui;

import android.util.Log;
import android.view.View;
import com.google.android.material.button.MaterialButton;
import java.util.HashMap;
import java.util.Map;

/**
 * A ROSTER KEY ON A MATERIAL BUTTON (architect 2026-11-29, the port to real
 * Material 3 components): UiKeys.bind makes one MaterialButton the chrome's
 * twin of one key of the native roster, BY NAME (UiModels.Roster), and owns
 * the whole of that key's behavior, so a surface that shows roster keys
 * writes one bind a key and no listener of its own:
 * <pre>
 *   UiKeys.bind(hub, button, "TransportPlayStop", icons);
 * </pre>
 * `icons` is the surface's own table from the native drawings' names to its
 * Material drawables (UiKeys.Icons, built once by the surface), or NULL FOR A
 * KEY THAT WEARS NO DRAWING BY DESIGN (the tab pair's two, whose faces are
 * their layout's letters): such a key's face is its layout's alone, and the
 * drawing the model names it is never looked up.
 *
 * <p>THE FACE, from the KEYS section (UiModels.Key), at every change:
 * <ul>
 * <li>ENABLED exactly where the key is present and enabled (Key.live). The
 *   binding never hides a key: a key absent from the page is disabled here,
 *   and whether it stands on its row at all is its surface's to show
 *   (MainPageSurface sets an unseated key, Key.seated, gone). Every key
 *   starts disabled, the truth until the first KEYS section.
 * <li>LIT is the button's checked state where the button is checkable, set
 *   from the model alone (the layout turns toggleCheckedStateOnClick off).
 * <li>THE DRAWING follows Key.icon through the surface's table; a name the
 *   table lacks is one logcat line and the key keeps its drawing. A key
 *   bound with no table has none to follow.
 * <li>THE TOOLTIP is the system's (a hovering pen, a long press), its words
 *   the KEYS section's (Key.tooltip, Key.tooltipHold): the key's name as it stands now and, on a second
 *   line, what its hold does; and THE ACCESSIBILITY LABEL, its content
 *   description, is the first line, both set by {@link #name} in one call.
 * </ul>
 *
 * <p>THE ACTS, each a UiCommands.keyTap carrying the glyph the key wears:
 * <ul>
 * <li>A CLICK is the tap, one act a press: no key repeats (architect
 *   2026-11-30: "There's no need for key repeats because I can drag markers.
 *   And for nudge, I don't do key repeats because I'm precise placing."; a
 *   stock button sends one click a press).
 * <li>THE HOLD IS THE SYSTEM'S LONG CLICK (architect 2026-11-29: "yes, accept
 *   the stock"): on a key that admits a hold (Key.admitsHold) the long click
 *   sends the tap held, at the system's own delay, the pointer still down,
 *   and the lift then sends nothing. A key with no hold takes no long-click
 *   listener: the system's long press shows its tooltip and its lift sends
 *   nothing, the framework's own behavior for a view with a tooltip.
 * <li>A TAP MADE WITH THE STYLUS BUTTON HELD is the platform's: a stock button
 *   with no context-click listener clicks on it, so it is the tap (architect
 *   2026-11-30: stock wherever Google's design has an answer).
 * </ul>
 * The native side's door refuses what must be refused
 * (GuiInputHandler::ui_key_tap: a key last published absent or disabled, a
 * glyph the key no longer wears, a contact on the canvas, a veil raised while
 * the tap was in flight; a key published live whose act has since become
 * refused dispatches and its act answers for itself), so nothing here guards
 * a tap.
 */
final class UiKeys {

    private static final String TAG = "warptempo";

    private UiKeys() {
    }

    /**
     * A SURFACE'S ICON TABLE: the native drawings' names (the KEYS section's
     * `icon`, src/gui/icons.h's list) to the surface's own drawables.
     */
    static final class Icons {
        private final Map<String, Integer> drawables = new HashMap<>();

        Icons put(String name, int drawable) {
            drawables.put(name, drawable);
            return this;
        }

        /** The drawable for `name`, 0 where the table has none. */
        int drawable(String name) {
            final Integer id = drawables.get(name);
            return id == null ? 0 : id;
        }
    }

    /**
     * Bind `button` to the roster key named `name` (the class comment);
     * `icons` null for a key that wears no drawing.
     */
    static void bind(UiHub hub, MaterialButton button, String name, Icons icons) {
        new Binding(hub, button, name, icons);
    }

    /**
     * A KEY'S TWO NAMES, ITS HOVER NAME AND ITS ACCESSIBILITY LABEL, SET IN
     * ONE CALL so the two never disagree (architect 2026-12-07, "5 agree"):
     * the hover name is the system's tooltip, `act` and, on a second line,
     * `hold` where the key has a hold that differs; the label is the key's
     * content description, `act` alone. Material's spec, read: "The
     * accessibility label for icon buttons describes the action the button
     * is executing" (Icon buttons, Accessibility); "Label each button
     * according to the button and icon button accessibility guidance"
     * (Button groups, Accessibility); "All actions inside the toolbar should
     * follow their respective accessibility guidelines" (Toolbars,
     * Accessibility). So the label is the act's name and not the hold's line,
     * which tells a second act. The words are the model's own, the ones the
     * hover name already carries (a roster key's Key.tooltip and
     * Key.tooltipHold, the KEYS section's; a page's key's Button.word and
     * Button.hold, the OVERLAY section's), so the contract carries nothing
     * for the label, and a key whose name changes with its next act (Play
     * and Stop, Save's faces) changes its label with its hover name; a
     * history view's stand-in is a key of its own, named by its own words. Every key of the chrome that wears no visible
     * word is named here: a roster key (Binding below; the tab pair's two
     * letters among them, their label the act's name and not the letter) and
     * a page's foot key (ScrubFoot, PresetsBpmSurface). A key that wears its
     * word has that word as its label already (PresetsBpmSurface's face).
     * View.setContentDescription returns at once for words it already holds
     * (AOSP android-15.0.0_r1, read), so a model that changes nothing of a
     * key costs the label nothing.
     */
    static void name(View key, String act, String hold) {
        key.setContentDescription(act);
        key.setTooltipText(hold.isEmpty() ? act : act + "\n" + hold);
    }

    private static final class Binding {
        private final UiHub hub;
        private final MaterialButton button;
        private final String name;
        private final Icons icons;

        private int index = -1;          // the key's roster index, -1 unbound
        private UiModels.Key key;        // the face last applied, null before
        private int drawable;            // the drawable last set, 0 before
        private String unmapped = "";    // the last drawing name logged missing

        Binding(UiHub hub, MaterialButton button, String name, Icons icons) {
            this.hub = hub;
            this.button = button;
            this.name = name;
            this.icons = icons;
            button.setEnabled(false);
            button.setOnClickListener(v -> tap(false));
            hub.subscribe(UiModels.Roster.class, this::onRoster);
            hub.subscribe(UiModels.Keys.class, this::onKeys);
        }

        private void onRoster(UiModels.Roster model) {
            index = model.indexOf(name);
            if (index < 0) {
                Log.w(TAG, "chrome key '" + name + "' is not in the roster");
                return;
            }
            // The faces may have arrived before the names: take the newest.
            final UiModels.Keys faces = hub.latest(UiModels.Keys.class);
            if (faces != null) onKeys(faces);
        }

        private void onKeys(UiModels.Keys model) {
            if (index < 0 || index >= model.keys.size()) return;
            final UiModels.Key face = model.keys.get(index);
            final UiModels.Key before = key;
            key = face;
            button.setEnabled(face.live());
            if (button.isCheckable()) button.setChecked(face.lit);
            if (icons != null) setIcon(face.icon);
            name(button, face.tooltip, face.tooltipHold);
            if (before == null || before.admitsHold != face.admitsHold) {
                bindHold(face);
            }
        }

        private void setIcon(String iconName) {
            final int id = icons.drawable(iconName);
            if (id == 0) {
                if (!unmapped.equals(iconName)) {
                    unmapped = iconName;
                    Log.w(TAG, "chrome key '" + name + "' wears '" + iconName
                            + "', which its surface's table lacks; it keeps its drawing");
                }
                return;
            }
            if (id != drawable) {
                button.setIconResource(id);
                drawable = id;
            }
        }

        // THE HOLD'S TWO SHAPES (the class comment): a key with a hold sends
        // its long click held; any other key leaves the long press to the
        // framework.
        private void bindHold(UiModels.Key face) {
            if (face.admitsHold) {
                button.setOnLongClickListener(v -> {
                    tap(true);
                    return true;
                });
            } else {
                button.setOnLongClickListener(null);
                button.setLongClickable(false);
            }
        }

        private void tap(boolean held) {
            if (index < 0 || key == null) return;
            UiCommands.keyTap(index, held, key.glyph);
        }
    }
}
