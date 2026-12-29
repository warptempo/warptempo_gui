package com.warptempo.gui;

import android.util.Log;
import android.view.View;
import android.view.ViewConfiguration;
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
 * <p>THE ACTS, each a UiCommands.keyTap carrying the glyph the key wears (a
 * run's step keyRunStep, the same tap with the run bit; the run's end
 * keyRunEnd):
 * <ul>
 * <li>A CLICK is the tap, one act a press (a stock button sends one click a
 *   press, at the lift).
 * <li>THE HOLD IS THE SYSTEM'S LONG CLICK (architect 2026-11-29: "yes, accept
 *   the stock"), in one of three shapes: on a key that admits a hold
 *   (Key.admitsHold) the long click sends the tap held, at the system's own
 *   delay, the pointer still down, and the lift then sends nothing; on a key
 *   that REPEATS (Key.repeats, the four arrows; architect 2026-12-11, the
 *   rule at app_state.h's redesign_button_repeats) the long click starts a
 *   run of plain taps, each carrying the run bit, and the run's end is sent
 *   once ({@link Repeat}; the preview's render waits for it,
 *   GuiTargetRender's THE HELD KEY'S RUN); any other key takes no long-click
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
     * letters among them, their label the act's name and not the letter), a
     * menu's key (MainPageSurface's THE TWO MENUS, its words the menu's) and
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

    /**
     * THE RUN OF A KEY THAT REPEATS WHILE HELD, the chrome's half of the rule
     * (architect 2026-12-11; which keys repeat and why, and which do not, is
     * stated once at app_state.h's redesign_button_repeats, published as the
     * KEYS section's Key.repeats and the OVERLAY section's Button.repeats) and
     * THE ONE OWNER OF ITS NUMBERS. One Repeat a button, used by the three
     * binding sites: a roster key (Binding below), a list page's foot key
     * (PageFoot) and a scrub page's foot key (ScrubFoot).
     * <ul>
     * <li>THE RUN STARTS AT THE SYSTEM'S LONG CLICK, the same hold every other
     *   key has (View's long click, at the system's long-press time): the
     *   long click sends ONE STEP AT ONCE, the pointer still down, then one
     *   more every {@link ViewConfiguration#getKeyRepeatDelay()} ms, THE
     *   SYSTEM'S KEY-REPEAT RATE (50 ms unless the system's setting says
     *   otherwise), read when the run starts. THE CANVAS PACES ITS PICTURE BY
     *   THAT SAME CALL: under a run it moves what a step moves (the
     *   re-warped picture, the camera, a nudged flag) one step's travel a
     *   period, and its period is this number as
     *   the activity sent it once at the start (MainActivity's
     *   nativeViewConfiguration; src/gui/platform_gestures.h's
     *   key_repeat_delay_ms; src/gui/canvas_scroll.h's THE PACED SHARE). Each
     *   step is posted one period after the last one ran, so the steps come
     *   no faster than that pace. No setting and no device key:
     *   the arrows are the on-screen form of the arrow keys, so Android's
     *   rule for a held arrow key is the nearest stock answer (the platform,
     *   level 3 of the order of authority; Material's spec and library have
     *   no repeating button), and ONE RATE serves every repeating key.
     * <li>A STEP IS THE BUTTON'S PLAIN ACT, the binding site's own (a roster
     *   key's tap not held, carrying the run bit; a page key's act not held),
     *   sent through the same door a click takes; nothing here guards a fast
     *   run.
     * <li>THE RUN GOES ON while the button is pressed, enabled and attached to
     *   its window, and ENDS FOR GOOD at the first check that fails: the
     *   lift, the pointer leaving the button (the framework unpresses it), the
     *   key greyed by a model (EVERY BUTTON IS TRUTHFUL), the view detached. A
     *   new press starts the next run. A run that ends takes its pending step
     *   with it, as does the button leaving its window and the button bound
     *   to anything else ({@link #off}), so no step fires after the listener
     *   is replaced or the view has left. THE RUN HAS ONE END ({@link #end}),
     *   whichever of these reached it, and a binding site that asks is told
     *   it there once for every run that stood: the roster's (Binding below)
     *   sends it down as the run's end, the preview's render waiting for it
     *   (GuiTargetRender's THE HELD KEY'S RUN, src/gui/target_render.h); the
     *   pages' feet ask nothing.
     * <li>THE LISTENER RETURNS TRUE, so the lift sends no click, and a
     *   repeating key's long press shows no tooltip (the hovering pen still
     *   shows its hover name). A short press stays what it is: one click at
     *   the lift.
     * <li>A REBIND TO THE SAME RUN KEEPS A RUN IN FLIGHT ({@link #on}): a page
     *   whose foot rebinds at every model, its run's own steps causing those
     *   models, does not cut it.
     * </ul>
     */
    static final class Repeat implements View.OnLongClickListener, Runnable {
        private final View button;
        private final Runnable ended; // told the run's end, null where none
        private Runnable step;       // the step bound, null while off
        private boolean running;     // a run stands
        private long delay;          // the run's period, read at its start

        Repeat(View button) {
            this(button, null);
        }

        /**
         * A run whose binding site is told its end: `ended` runs ONCE for
         * every run that stood, at that run's one end ({@link #end}).
         */
        Repeat(View button, Runnable ended) {
            this.button = button;
            this.ended = ended;
            button.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {
                @Override
                public void onViewAttachedToWindow(View v) {
                }

                @Override
                public void onViewDetachedFromWindow(View v) {
                    end();
                }
            });
        }

        /**
         * The button repeats `step` while held: its long click is the run's
         * start. A run in flight goes on, its next step `step`.
         */
        void on(Runnable step) {
            this.step = step;
            button.setOnLongClickListener(this);
        }

        /**
         * The button does not repeat: a run in flight ends, and the button is
         * left with no long-click listener and not long-clickable, for the
         * binding site to give it the long click it has instead, if any.
         */
        void off() {
            end();
            step = null;
            button.setOnLongClickListener(null);
            button.setLongClickable(false);
        }

        @Override
        public boolean onLongClick(View v) {
            end();
            if (step == null) return false;
            delay = ViewConfiguration.getKeyRepeatDelay();
            running = true;
            run();
            return true;
        }

        // One step of the run, while its button is still held, enabled and
        // in its window; the run's end at the first check that fails.
        @Override
        public void run() {
            if (!running) return;
            if (step == null || !button.isPressed() || !button.isEnabled()
                    || !button.isAttachedToWindow()) {
                end();
                return;
            }
            step.run();
            if (running) button.postDelayed(this, delay);
        }

        // THE RUN'S ONE END, whichever check, detach, off() or new long
        // click reached it; a run that stood tells its binding site once.
        private void end() {
            final boolean stood = running;
            running = false;
            button.removeCallbacks(this);
            if (stood && ended != null) ended.run();
        }
    }

    private static final class Binding {
        private final UiHub hub;
        private final MaterialButton button;
        private final String name;
        private final Icons icons;
        private final Repeat repeat;     // the key's run, where it repeats

        private int index = -1;          // the key's roster index, -1 unbound
        private UiModels.Key key;        // the face last applied, null before
        private int drawable;            // the drawable last set, 0 before
        private String unmapped = "";    // the last drawing name logged missing

        Binding(UiHub hub, MaterialButton button, String name, Icons icons) {
            this.hub = hub;
            this.button = button;
            this.name = name;
            this.icons = icons;
            this.repeat = new Repeat(button, this::runEnded);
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

        // THE HOLD'S THREE SHAPES (the class comment): a key with a hold sends
        // its long click held; a key that repeats runs its tap (Repeat, each
        // step the tap on the newest face's glyph, carrying the run bit, and
        // the run's end told once); any other key leaves the long press to
        // the framework.
        private void bindHold(UiModels.Key face) {
            if (face.admitsHold) {
                repeat.off();
                button.setOnLongClickListener(v -> {
                    tap(true);
                    return true;
                });
            } else if (face.repeats) {
                repeat.on(this::runStep);
            } else {
                repeat.off();
            }
        }

        private void tap(boolean held) {
            if (index < 0 || key == null) return;
            UiCommands.keyTap(index, held, key.glyph);
        }

        // A STEP OF THE RUN: the plain tap with the run bit; and THE RUN'S
        // END, sent once for every run that stood (GuiTargetRender's THE
        // HELD KEY'S RUN, src/gui/target_render.h: the preview's render
        // waits for it).
        private void runStep() {
            if (index < 0 || key == null) return;
            UiCommands.keyRunStep(index, key.glyph);
        }

        private void runEnded() {
            if (index < 0) return;
            UiCommands.keyRunEnd(index);
        }
    }
}
