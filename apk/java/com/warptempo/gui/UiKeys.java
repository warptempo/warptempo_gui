package com.warptempo.gui;

import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.MotionEvent;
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
 * Material drawables (UiKeys.Icons, built once by the surface).
 *
 * <p>THE FACE, from the KEYS section (UiModels.Key), at every change:
 * <ul>
 * <li>ENABLED exactly where the key is present and enabled (Key.live). A key
 *   absent from the page is shown disabled, never hidden, so no row relays.
 *   Every key starts disabled, the truth until the first KEYS section.
 * <li>LIT is the button's checked state where the button is checkable, set
 *   from the model alone (the layout turns toggleCheckedStateOnClick off).
 * <li>THE DRAWING follows Key.icon through the surface's table; a name the
 *   table lacks is one logcat line and the key keeps its drawing.
 * <li>THE TOOLTIP is the system's (a hovering pen, a long press), its words
 *   the native tooltip's: the key's name as it stands now and, on a second
 *   line, what its hold does.
 * </ul>
 *
 * <p>THE ACTS, each a UiCommands.keyTap carrying the glyph the key wears:
 * <ul>
 * <li>A CLICK is the tap.
 * <li>THE HOLD IS THE SYSTEM'S LONG CLICK (architect 2026-11-29: "yes, accept
 *   the stock"): on a key that admits a hold (Key.admitsHold) the long click
 *   sends the tap held, at the system's own delay, the pointer still down,
 *   and the lift then sends nothing. A key with no hold takes no long-click
 *   listener: the system's long press shows its tooltip and its lift sends
 *   nothing, the framework's own behavior for a view with a tooltip.
 * <li>A REPEATING KEY (Key.repeats: Undo, Redo, the four arrows) REPEATS
 *   WHILE IT IS HELD, at the native side's own two numbers (Roster's
 *   repeatDelayMs and repeatPeriodMs): the first fire one delay after the
 *   press, a plain tap, then one every period, each marked a repeat. A fire
 *   goes out only while the framework still holds the button pressed and
 *   enabled, so a pointer that slides off ends the burst, as it ends any
 *   press. A burst that fired consumes its lift; a lift before the first
 *   fire is one tap. The key consumes its long click so no tooltip rises
 *   under a held repeat.
 * <li>THE BARREL HAS NO CHROME ROAD: a stock button clicks on a tap made with
 *   the stylus button held, so each key takes that tap's context click and
 *   consumes it, and View then ignores the lift that follows.
 * </ul>
 * The native side refuses what must be refused (a key that went dead while
 * the tap was in flight, a tap made while a contact is on the canvas), so
 * nothing here guards a tap.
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

    /** Bind `button` to the roster key named `name` (the class comment). */
    static void bind(UiHub hub, MaterialButton button, String name, Icons icons) {
        new Binding(hub, button, name, icons);
    }

    private static final class Binding {
        private final UiHub hub;
        private final MaterialButton button;
        private final String name;
        private final Icons icons;
        private final Handler handler = new Handler(Looper.getMainLooper());
        private final Runnable fire = this::fireRepeat;

        private UiModels.Roster roster;
        private int index = -1;          // the key's roster index, -1 unbound
        private UiModels.Key key;        // the face last applied, null before
        private int drawable;            // the drawable last set, 0 before
        private String unmapped = "";    // the last drawing name logged missing
        private boolean repeatFired;     // this press's burst has fired
        private boolean holdConsumed;    // this press's long click was taken
        private boolean clickSpent;      // this press's click is the burst's

        Binding(UiHub hub, MaterialButton button, String name, Icons icons) {
            this.hub = hub;
            this.button = button;
            this.name = name;
            this.icons = icons;
            button.setEnabled(false);
            button.setOnClickListener(v -> click());
            button.setOnContextClickListener(v -> true);
            hub.subscribe(UiModels.Roster.class, this::onRoster);
            hub.subscribe(UiModels.Keys.class, this::onKeys);
        }

        private void onRoster(UiModels.Roster model) {
            roster = model;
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
            setIcon(face.icon);
            button.setTooltipText(face.tooltipHold.isEmpty()
                    ? face.tooltip
                    : face.tooltip + "\n" + face.tooltipHold);
            if (before == null || before.admitsHold != face.admitsHold
                    || before.repeats != face.repeats) {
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

        // THE HOLD'S THREE SHAPES (the class comment): a repeating key
        // watches its own press for the burst and consumes its long click; a
        // key with a hold sends its long click held; any other key leaves
        // the long press to the framework.
        private void bindHold(UiModels.Key face) {
            handler.removeCallbacks(fire);
            if (face.repeats) {
                button.setOnTouchListener((v, event) -> {
                    watchRepeat(event);
                    return false;
                });
                button.setOnLongClickListener(v -> {
                    holdConsumed = true;
                    return true;
                });
            } else if (face.admitsHold) {
                button.setOnTouchListener(null);
                button.setOnLongClickListener(v -> {
                    tap(true, false);
                    return true;
                });
            } else {
                button.setOnTouchListener(null);
                button.setOnLongClickListener(null);
                button.setLongClickable(false);
            }
        }

        // A REPEATING KEY'S PRESS, watched and never consumed (the button's
        // own click, press state and ripple run as stock). The first fire is
        // armed at the down and the lift ends the burst. THE LIFT OWES
        // EXACTLY ONE ACT TO A PRESS THAT NEVER FIRED AND NONE TO ONE THAT
        // DID, whichever side of the system's long-press delay the lift
        // falls (that delay is the user's setting, shorter or longer than
        // the repeat's): the framework sends its click only where the long
        // click was not consumed, so a burst that fired spends that click
        // (click below), and a press whose long click was consumed before
        // any fire is tapped here, at its lift on the still-pressed button.
        private void watchRepeat(MotionEvent event) {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    repeatFired = false;
                    holdConsumed = false;
                    clickSpent = false;
                    handler.removeCallbacks(fire);
                    if (roster != null) handler.postDelayed(fire, roster.repeatDelayMs);
                    break;
                case MotionEvent.ACTION_UP:
                    handler.removeCallbacks(fire);
                    if (!button.isPressed()) break;
                    if (repeatFired) {
                        clickSpent = !holdConsumed;
                    } else if (holdConsumed) {
                        tap(false, false);
                    }
                    break;
                case MotionEvent.ACTION_CANCEL:
                    handler.removeCallbacks(fire);
                    break;
                default:
                    break;
            }
        }

        private void fireRepeat() {
            if (!button.isPressed() || !button.isEnabled() || roster == null) return;
            tap(false, repeatFired);
            repeatFired = true;
            handler.postDelayed(fire, roster.repeatPeriodMs);
        }

        // The framework's click: the tap, but after a burst that fired,
        // whose fires were the acts (watchRepeat).
        private void click() {
            if (clickSpent) {
                clickSpent = false;
                return;
            }
            tap(false, false);
        }

        private void tap(boolean held, boolean repeat) {
            if (index < 0 || key == null) return;
            UiCommands.keyTap(index, held, key.glyph, repeat);
        }
    }
}
