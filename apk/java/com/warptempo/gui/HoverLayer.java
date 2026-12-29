package com.warptempo.gui;

import android.animation.ValueAnimator;
import android.app.Dialog;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.DrawableWrapper;
import android.graphics.drawable.InsetDrawable;
import android.graphics.drawable.LayerDrawable;
import android.graphics.drawable.RippleDrawable;
import android.view.ContextThemeWrapper;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.animation.LinearInterpolator;
import android.widget.ImageButton;
import android.widget.ListAdapter;
import android.widget.ListView;
import androidx.appcompat.content.res.AppCompatResources;
import androidx.appcompat.widget.Toolbar;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.color.MaterialColors;
import com.google.android.material.listitem.ListItemCardView;

/**
 * THE HOVER, THE RULE'S ONE STATEMENT (architect 2026-11-30: every
 * interactive control of the chrome shows Material's hovered state, "what we
 * want is to stay truthful to Google, not Android"; 2026-12-01: "we should
 * build whatever fades Android uses or doesn't use in stock exactly as it
 * would look in a proper implementation with the hover functioning
 * correctly").
 *
 * <p>WHY OURS: measured on this tablet (dark theme, frame by frame), STOCK
 * DRAWS NO HOVER wherever the ripple is a view's background (the keys, lit
 * ones too, a pair's members, the text buttons, a popup menu's rows, a
 * single-choice list's rows, the toolbars' back arrows); where the ripple is
 * a view's foreground (the list item card) it draws one at 24 %, the
 * hovered color's 0.40 times 0.6, where AOSP gives the hover 0.2; and a
 * ripple whose hovered color is transparent still blips at the hover's exit.
 * The tablet's framework is closed, so why is not known. So every control's
 * hover is drawn here, AS AOSP'S RippleDrawable DRAWS IT (android-15.0.0_r1,
 * the patterned style it forces, FORCE_PATTERNED_STYLE), and the stock ripple
 * keeps the press, its wave and its focus. EVERY STOCK RIPPLE OF A CONTROL
 * THE LAYER IS SEATED ON (a button, the back arrow, the list item card) IS
 * KEPT FROM state_hovered (architect 2026-12-11), SO ON THOSE CONTROLS THE
 * LAYER IS THE ONE HOVER ON ANY FRAMEWORK: this tablet's drawing none where
 * the ripple is a background is a fact of its build and not the rule, and a
 * framework that draws a background ripple's hover as AOSP does would
 * otherwise show the two stacked. The list item card's ripple is kept from
 * it by its wrapper ({@link #listItemCard}), a button's and the back arrow's
 * by THE STRIKE below ({@link #button}, {@link Grounded}), each said at its
 * seat; what holds of a value list's selector, and a popup menu's, is said
 * at {@link #rows}.
 *
 * <p>THE STRIKE: the stock ripple is handed the view's state without
 * state_hovered right after it has taken the real one, inside the same pass,
 * before any draw. A button's: View.drawableStateChanged hands the view's
 * state to its background first and to its foreground after (AOSP, level 3,
 * the android15-release branch, read 2026-12-11: bg.setState(state), then the
 * default focus highlight, then fg.setState(state)), and the button's
 * foreground is the layer's probe, which strikes its background; the back
 * arrow's: the layer's own LayerDrawable hands its layers the state, then
 * strikes its stock layer. WHY NOTHING IS DRAWN BETWEEN THE TWO (AOSP, level
 * 3, RippleDrawable at android-15.0.0_r1, read 2026-12-11): the patterned
 * style is forced; onStateChange calls setBackgroundActive; hovered and not
 * pressed runs enterPatternedBackgroundAnimation, which sets the opacity to
 * 0, the target to 0.2 and only marks the animation to start at the next
 * draw; not hovered runs exitPatternedBackgroundAnimation, which sets the
 * target to 0 and marks the same; at the draw the animator runs from 0 to 0
 * and drawPatternedBackground returns at an opacity of 0. So a hover struck
 * out before the draw paints nothing, entry or exit. That is the unfocused
 * case: AOSP enters the patterned background for focus OR hover when not
 * pressed (the target 0.6 focused in a focused window, 0.2 otherwise), so a
 * focused control's ripple keeps its focus background after the strike,
 * which is stock's focus and no second hover (a hardware keyboard, the road
 * to focus, is closed for good here, KEYBOARD FOCUS IS NOT PORTED below).
 * Where the real state
 * holds no state_hovered the strike hands the ripple the state it already
 * holds, and Drawable.setState does nothing: a touch's press, and a pen's
 * (THE PEN MEETS THE EXIT, below), reach the stock ripple exactly as before,
 * its press, its wave and its focus the library's. ITS ONE KNOWN HOLE:
 * View.setBackgroundDrawable hands a NEW background the view's state itself,
 * not through the probe, so a button's background remade under a standing
 * hover would take the hover until the button next hands its foreground its
 * state; nothing in the app or the library remakes a seated button's
 * background ({@link #button} says what was read).
 *
 * <p>ANDROID'S HOVER FADE ({@link Core}): the hover layer is ONE OPACITY times
 * THE COLOR THE CONTROL'S MATERIAL 3 RIPPLE COLOR LIST GIVES ITS STATE NOW
 * (its own stock list where it has one: THE KINDS, below), the color's alpha
 * times the opacity rounded, its RGB opaque
 * (RippleDrawable.drawPatternedBackground, updateRipplePaint).
 * RippleDrawable.setBackgroundActive, at every state change:
 * <ul>
 * <li>hovered and not pressed: the opacity is set to 0 and runs to
 *     {@link #HOVER_OPACITY} (enterPatternedBackgroundAnimation), from 0 at
 *     every such change, a checked flip or a lift included;
 * <li>hovered and pressed: nothing; the opacity stays where it is, in the
 *     pressed state's color;
 * <li>not hovered: the opacity runs from where it is to 0
 *     (exitPatternedBackgroundAnimation);
 * </ul>
 * A DISABLED CONTROL TAKES NO HOVER (architect 2026-12-07, "6, I haven't
 * seen it, but I agree"; Material's States, Applying states, read: "Disabled
 * components can't be focused, dragged, or pressed, and they don't change
 * state when tapped or hovered over."; "A disabled button doesn't inherit
 * hover or other state layers"): {@link Core#onState} takes a state that
 * holds state_hovered without state_enabled as the same state not hovered,
 * so a control greyed under the hovering pen runs the hover's own exit
 * above, from where it stands to 0 over 80 ms, in the color its list gives
 * the greyed state not hovered (on a button's list, which names no enabled
 * state, the same drop as any of that control's exits; on a list item's
 * list its disabled item, on-surface at 0.1, a fifth of it 2 %); while it
 * stays greyed under the pen its layer stays at 0; and enabled again under
 * the pen, the platform's hovered state still standing, it runs the hover's
 * enter from 0. A control that is disabled when the pen
 * arrives never takes the hovered state at all (View.isHoverable is false
 * while disabled), so nothing here is asked. THIS DEPARTS FROM THE
 * PLATFORM'S RIPPLE, the layer's model elsewhere, which asks nothing of the
 * enabled state (RippleDrawable.onStateChange hands setBackgroundActive the
 * hovered, focused, pressed and window-focused states, the enabled one to
 * setRippleActive alone, the press's wave) while the view keeps its hovered
 * state, disabled or not, until its HOVER_EXIT (View.onHoverEvent, whose
 * `isHoverable() || isHovered()` lets a hovered view go on taking its hover
 * events; AOSP android-15.0.0_r1, read): a stock ripple keeps the hover of
 * a control greyed under the pen until the pen leaves. The layer is the
 * app's own, so the spec decides it. The enabled state read is the one the
 * control draws with, its drawable state (a list item card's, which
 * duplicates its ListItemLayout's, that layout's).
 * THE PEN MEETS THE EXIT AT EVERY PRESS: the platform sends a hovered view
 * its HOVER_EXIT before the tip's DOWN (View.onHoverEvent's
 * ACTION_HOVER_EXIT arm, setHovered(false); on this tablet a millisecond
 * ahead, src/gui/input_core.h's THE POINTER LEAVE'S THREE FIRES), so a
 * pen's press is an exit,
 * and the "hovered and pressed" arm is a mouse's, a pointer that hovers
 * with its button down, closed for good here.
 * Each run a ValueAnimator over {@link #FADE_MS}, linear
 * (startBackgroundAnimation), so under the system's "Remove animations" it
 * ends at once, as stock's does. On the library's Material 3 lists (on this
 * link, the manifest's floor of 30, their res/values-v28 alphas: hovered
 * m3_ripple_hovered_alpha 0.40, the default item m3_ripple_default_alpha
 * 0.16, pressed m3_ripple_pressed_alpha 0.10) that is: IN, 0 to 8 % over
 * 80 ms; OUT, an instant drop to 0.2 x 0.16 = 3.2 %, then to 0 over 80 ms.
 * KEYBOARD FOCUS IS NOT PORTED (stock's 0.6 / 0.2 by window focus): a
 * hardware keyboard is closed for good. RippleDrawable.jumpToCurrentState
 * leaves the patterned background's animation running (it ends the waves
 * alone), so a jump changes nothing here either.
 *
 * <p>THE KINDS, each with the list it feeds the layer and the seat that draws
 * it in the control's own shape ({@link #seat}, the one walk):
 * <ul>
 * <li>A MATERIALBUTTON (every key of every row and page, the three pairs'
 *     members, the text buttons of the dialogs, and the trim presets' and
 *     the BPM form's words and main act):
 *     the button's own ripple list (MaterialButton.getRippleColor, the
 *     styles' m3_button_ripple_color_selector; a main page's key's under
 *     the standard icon button's overlay, values/styles.xml's
 *     Widget.Warptempo.Key: on-surface-variant, and primary while lit; a
 *     foot row's key's under its style's overlay, the toolbar's content
 *     roles, Widget.Warptempo.FootKey: on-surface-variant, and
 *     on-secondary-container while lit; a foot row's word's the toolbar's
 *     label role, Widget.Warptempo.FootWord: on-surface-variant; a foot
 *     row's main act's the filled button's label, Widget.Warptempo.FootMain:
 *     on-primary), the layer composited over the
 *     button's container list as its tint ({@link #button}; a main page's
 *     key's is transparent in every state, the standard icon button's; a
 *     foot key's and a foot word's the band's role at rest and greyed, a
 *     foot key's the toolbar's selected container lit, their styles'
 *     backgroundTint; a foot row's main act's primary): an enabled
 *     main page's key's hover is 8 % of its glyph's role over the page's
 *     surface, lit or not; a foot key's and a foot word's over the band's
 *     container, a foot key's over the secondary container while lit; the
 *     main act's 8 % of on-primary over primary; each in the shape the button has
 *     in that state (the roles an enabled key wears; a key that greys under
 *     the hovering pen runs the hover's exit, as above).
 * <li>A LIST ITEM CARD (the settings page's, the trim presets', the BPM
 *     form's, the render player's and the projects page's rows): the card's
 *     own ripple list
 *     (MaterialCardView.getRippleColor, the list item style's
 *     m3_list_item_ripple_color_selector), drawn as the card's foreground
 *     color ({@link #listItemCard}).
 * <li>A LISTVIEW'S ROW (a popup menu's, MainPageSurface's THE TWO MENUS; an
 *     alert dialog's single-choice list's: a value
 *     list), a list item in Material's terms: the
 *     list item's list, m3_list_item_ripple_color_selector
 *     (colorOnSurface; the library has no ripple list of its own for a
 *     menu's row), drawn as the row's background ({@link #rows}).
 * <li>A TOOLBAR'S BACK ARROW, a page's top app bar's navigation icon, an
 *     icon button in Material's terms and no toolbar's key: the standard
 *     icon button's list, m3_button_ripple_color_selector under the standard
 *     icon button's theme overlay
 *     (ThemeOverlay.Material3Expressive.Button.IconButton.Standard) with its
 *     colorOnContainer the arrow's own role, the app bar's leading icon,
 *     on-surface (values/page_shell.xml's
 *     ThemeOverlay.Warptempo.PageBar.Navigation; architect 2026-12-07), a
 *     circle of the stock ground's own ripple
 *     radius under it ({@link #toolbar}). The library's
 *     own Material 3 ground for such a role, m3_selectable_item_background
 *     and its borderless twin, wears m3_control_ripple_color_selector, whose
 *     alphas on this tablet (its res/values-v34: hovered 0.1, default 0.2,
 *     pressed 0.12) are not Material's state layers, so it is not taken.
 * </ul>
 * THE TWO LAST KINDS DEPART FROM THEIR STOCK GROUND'S COLOR (architect
 * 2026-12-01: hover on every control "at Material's 8 %"; "what do you think
 * material design is intended to do ... that's what ours should look like"):
 * the list's selector is the framework's list_choice_background_material
 * (list_highlight_material), the back arrow's ground
 * toolbarNavigationButtonBackground (the background the library's
 * values-v24 Widget.Material3.Toolbar.Button.Navigation names) the
 * library's m3_default_control_background (AppCompat's
 * abc_color_highlight_material; the MaterialComponents bridge themes'
 * item, Material Components 1.14.0, read);
 * each ripple wears AppCompat's
 * pre-Material-3 colorControlHighlight, one color for every state, standing
 * there only because the library gives these roles no Material 3 ground.
 * Material gives a menu's list item and an icon button the hover state layer
 * of their content color, so the layer is fed the Material 3 list of the
 * component each control is, and every kind comes out alike: 8 % in, the
 * 3.2 % drop out.
 *
 * <p>WHERE THE LAYER STANDS AGAINST THE STOCK WAVE: on a button it is the
 * container's tint, under the ripple's wave, as stock draws its hover; on a
 * list item card (the foregroundContentDrawable, the layer above the
 * ripple's) and on a list's row (the row's background, above the list's
 * selector) it is above the wave, so the tail of the hover's exit, which a
 * pen's press begins (the drop to 3.2 %, then from where it stands in the
 * pressed state's color, at most 0.2 x 0.10 = 2 %, gone within 80 ms of the
 * press), lies over the wave's first frames instead of under them.
 *
 * <p>NOT HOVERED: a slider (its thumb's states are the library's own; the
 * settings page's slider row with it, which takes no tap), the snackbar,
 * the canvas (its hover is the native side's).
 *
 * <p>A light / dark switch while the app is open: a layer's lists are those
 * of its control's themed context when it was seated (the manifest's
 * configChanges holds uiMode, and nothing answers onConfigurationChanged), as
 * every view already inflated keeps its own colors.
 */
final class HoverLayer {

    private HoverLayer() {}

    /**
     * The hover's full opacity:
     * RippleDrawable.enterPatternedBackgroundAnimation's target for a hover.
     */
    static final float HOVER_OPACITY = 0.2f;

    /**
     * Each run of the fade: RippleDrawable.BACKGROUND_OPACITY_DURATION, linear
     * (LINEAR_INTERPOLATOR).
     */
    static final long FADE_MS = 80;

    /**
     * Seats the layer of every control under `root` that has none yet, by
     * THE KINDS of the class head: one walk, called by each surface once its
     * window or page is built (a dialog once it is shown: its buttons exist
     * then), and on each control a surface makes later (a key laid out anew,
     * a row an adapter makes). A control already seated is passed over.
     */
    static void seat(View root) {
        if (root instanceof MaterialButton) {
            button((MaterialButton) root);
        } else if (root instanceof ListItemCardView) {
            listItemCard((ListItemCardView) root);
        } else if (root instanceof ListView) {
            rows((ListView) root);
            return;
        } else if (root instanceof Toolbar) {
            toolbar((Toolbar) root);
        }
        if (root instanceof ViewGroup) {
            final ViewGroup group = (ViewGroup) root;
            for (int c = 0; c < group.getChildCount(); ++c) seat(group.getChildAt(c));
        }
    }

    /** Seats every control of the dialog's window ({@link #seat}). */
    static void seat(Dialog dialog) {
        seat(dialog.getWindow().getDecorView());
    }

    // -- The fade ------------------------------------------------------------

    /**
     * ANDROID'S HOVER FADE for one control (the class head's rules): its
     * stock ripple list, the state it last saw and the opacity, run by its
     * own ValueAnimator; `changed` runs at every state and every step.
     */
    static final class Core {
        private final ColorStateList list;
        private final Runnable changed;
        private int[] state = new int[0];
        private float opacity;
        private ValueAnimator fade;

        Core(ColorStateList list, Runnable changed) {
            this.list = list;
            this.changed = changed;
        }

        /**
         * The control's real drawable state, at every change of it; a
         * disabled control's is taken as not hovered (the class head's A
         * DISABLED CONTROL TAKES NO HOVER).
         */
        void onState(int[] now) {
            boolean hovered = false;
            boolean pressed = false;
            boolean enabled = false;
            for (int s : now) {
                if (s == android.R.attr.state_hovered) hovered = true;
                else if (s == android.R.attr.state_pressed) pressed = true;
                else if (s == android.R.attr.state_enabled) enabled = true;
            }
            if (hovered && !enabled) {
                hovered = false;
                now = withoutHover(now);
            }
            state = now;
            if (!hovered) {
                run(opacity, 0f);
            } else if (!pressed) {
                run(0f, HOVER_OPACITY);
            }
            changed.run();
        }

        private void run(float from, float to) {
            if (fade != null) fade.cancel();
            fade = null;
            opacity = from;
            if (from == to) return;
            fade = ValueAnimator.ofFloat(from, to);
            fade.setInterpolator(new LinearInterpolator());
            fade.setDuration(FADE_MS);
            fade.addUpdateListener(a -> {
                opacity = (float) a.getAnimatedValue();
                changed.run();
            });
            fade.start();
        }

        /**
         * The layer's ARGB now: the list's color for the state (Color.BLACK
         * where it names none, as updateRipplePaint reads it), its alpha
         * times the opacity rounded as drawPatternedBackground rounds it;
         * transparent at opacity 0.
         */
        int color() {
            if (opacity == 0f) return Color.TRANSPARENT;
            final int c = list.getColorForState(state, Color.BLACK);
            final int alpha = Math.min((int) (Color.alpha(c) * opacity + 0.5f), 255);
            return (alpha << 24) | (c & 0x00FFFFFF);
        }
    }

    // -- A MaterialButton ----------------------------------------------------

    /**
     * A button's layer: THE CONTAINER'S TINT is the style's container list's
     * color for the real state with the layer composited over it
     * (MaterialColors.layer), set at every state change and every step of
     * the fade, so the layer takes the container's own MaterialShapeDrawable,
     * its Expressive shape and press morph; one formula for the transparent
     * containers (the dialogs' text buttons, the main page's keys,
     * values/styles.xml's Widget.Warptempo.Key) and the filled ones (the
     * foot rows' keys and words, their container lists on the band's role,
     * Widget.Warptempo.FootKey and Widget.Warptempo.FootWord; a foot row's
     * main act, Widget.Warptempo.FootMain; the pairs). The
     * style's list is the tint the button stands with when seated, read once.
     * The real state reaches the core through a foreground that draws nothing
     * (MaterialButton and its helper set no foreground; View hands a
     * foreground the view's drawable state as it hands the background), and
     * that foreground strikes the hover from the button's background (the
     * class head's THE STRIKE).
     *
     * <p>THE BACKGROUND TAKES THE STRIPPED STATE WHOLE, and nothing of it
     * reads state_hovered (Material Components 1.14.0, the AAR's res and
     * classes, read 2026-12-11). MaterialButtonHelper.createBackground makes
     * it a RippleDrawable over an InsetDrawable of {the surface-color stroke
     * shape, the container shape}, its mask a third shape, and
     * FocusRingDrawable.layer adds the focus ring as a further layer of the
     * ripple. The shapes' list is m3expressive_button_shape_state_list for
     * every button kind here (res/xml: pressed, checked, the rest), and the
     * connected groups' inner corners'
     * m3expressive_connected_buttons_inner_corner_size_state_list (checkable
     * and pressed, checked, the rest). The container's tint is set
     * here as one color, and the lists it is read from name no hovered state
     * (color/button_container_color_selector.xml,
     * m3_standard_toolbar_icon_button_container_color_selector, the standard
     * icon button's transparent). No button kind here has a stroke (only the
     * library's outlined styles set strokeColor). The focus ring answers
     * state_focused with state_window_focused alone
     * (FocusRingDrawable.onStateChange). What reads the hover and keeps the
     * real state is not the background: the icon's and the text's lists (the
     * toolbar's text list names state_hovered) through the icon drawable and
     * the text, and the view's state list animator (the filled button's
     * m3_btn_state_list_anim, 1 dp of translationZ under the hover;
     * values/styles.xml's Widget.Warptempo.FootMain). AppCompat's tint pass
     * after View's (AppCompatButton.drawableStateChanged's
     * applySupportBackgroundTint, ResourceManagerInternal.tintDrawable,
     * AppCompat 1.7.0's classes, read 2026-12-11), where it acts, hands the
     * background the state the background holds, the stripped one.
     *
     * <p>NOTHING REMAKES A SEATED BUTTON'S BACKGROUND (the class head's THE
     * STRIKE, its one known hole; Material Components 1.14.0's and AppCompat
     * 1.7.0's classes, read 2026-12-11): MaterialButtonHelper.updateBackground,
     * the one caller of setInternalBackground, runs at loadFromAttributes, in
     * the constructor, before the seat; at setInsets, from MaterialButton's
     * setInsetTop / Bottom / Left / Right, which no class of the library but
     * MaterialButton calls and the app never calls; and at updateButtonShape
     * only below API 23, under the manifest's floor. The app sets no button's
     * background, and AppCompat's AlertController sets none on a dialog's
     * buttons.
     */
    static void button(MaterialButton button) {
        if (button.getForeground() instanceof StateProbe) return;
        final ColorStateList base = button.getBackgroundTintList();
        final StateProbe probe = new StateProbe(button);
        probe.core = new Core(button.getRippleColor(), () -> {
            final int container =
                    base.getColorForState(probe.getState(), base.getDefaultColor());
            final int layer = probe.core.color();
            button.setBackgroundTintList(ColorStateList.valueOf(
                    layer == Color.TRANSPARENT ? container
                                               : MaterialColors.layer(container, layer)));
        });
        button.setForeground(probe);
    }

    /**
     * A drawable that draws nothing, hands the state it is given to its core
     * and then strikes the hover from its button's background (the class
     * head's THE STRIKE).
     */
    private static final class StateProbe extends Drawable {
        private final MaterialButton button;
        Core core;

        StateProbe(MaterialButton button) {
            this.button = button;
        }

        /**
         * THE STRIKE RIDES EVERY HANDING, NOT ONLY A CHANGE: Drawable.setState
         * runs onStateChange only where the state differs from the drawable's
         * own, and the background's own is the stripped one, so wherever the
         * view hands the two the same state again under a standing hover, the
         * background takes it as a change, the hover with it, while this
         * probe would take none; so the strike follows every setState, the
         * core every change.
         */
        @Override
        public boolean setState(int[] state) {
            final boolean changed = super.setState(state);
            final Drawable background = button.getBackground();
            if (background != null) background.setState(withoutHover(state));
            return changed;
        }

        @Override
        public boolean isStateful() {
            return true;
        }

        @Override
        protected boolean onStateChange(int[] state) {
            core.onState(state);
            return false;
        }

        @Override
        public void draw(Canvas canvas) {}

        @Override
        public void setAlpha(int alpha) {}

        @Override
        public void setColorFilter(ColorFilter filter) {}

        @Override
        public int getOpacity() {
            return PixelFormat.TRANSPARENT;
        }
    }

    // -- A list item card ----------------------------------------------------

    /**
     * The layer of the card's clickable foreground that holds its ripple:
     * MaterialCardViewHelper.getClickableForeground builds that LayerDrawable
     * as {ripple, foregroundContentDrawable, checkedIcon} (Material Components
     * 1.14.0), and nothing of the helper replaces a layer but the checked
     * icon's (setCheckedIcon, by its layer id).
     */
    private static final int CARD_RIPPLE_LAYER = 0;

    /**
     * A list item card's layer: THE CARD'S FOREGROUND COLOR
     * (setCardForegroundColor, the foregroundContentDrawable, which rounds
     * with the hovered shape over the card's container, a checked row's
     * selected one included), fed the card's stock ripple list; and THE
     * CARD'S STOCK RIPPLE KEPT FROM THE HOVER: it never receives
     * state_hovered, and its press, its focus and its wave stay the
     * library's.
     *
     * <p>WHY THE STATE AND NOT THE COLOR: the card's ripple draws its hover
     * here at 24 % (the class head), and silenced by a transparent hovered
     * color it still blips at the exit. RippleDrawable.onStateChange starts
     * its background only from state_hovered or state_focused
     * (setBackgroundActive), so a ripple that never sees state_hovered draws
     * nothing for the hover, entry or exit.
     *
     * <p>THE SEAT: the ripple's own layer of the card's clickable foreground
     * (the card's foreground is an InsetDrawable over that LayerDrawable),
     * replaced by a wrapper around the same RippleDrawable, which also hands
     * the real state to the card's core. Every road the state takes to the
     * ripple runs through that layer: the card's own drawable state, which a
     * list item card duplicates from its ListItemLayout (the list item
     * style's duplicateParentState), reaches its foreground, which hands it
     * to each layer (LayerDrawable.onStateChange). The seat survives every
     * re-seat the library makes: the helper builds the ripple and the
     * LayerDrawable once and keeps them (getClickableForeground),
     * MaterialCardViewHelper.updateClickable (run by setClickable and
     * onAttachedToWindow) swaps that same LayerDrawable in and out of the
     * InsetDrawable, updateInsets wraps that same LayerDrawable in a new
     * InsetDrawable, and the helper's own ripple field still names the real
     * RippleDrawable, so setRippleColor (updateRippleColor) and
     * forceRippleRedraw act on it as stock.
     *
     * <p>WHAT KEEPS THE REAL STATE: the card's background (its color list,
     * m3_list_item_background_color_selector, names no hovered state; its
     * shape list, m3_list_item_shape_state_list, rounds the hovered row), the
     * foregroundContentDrawable (the same shape list), the checked icon (the
     * list item style's @null) and the focus ring (FocusRingDrawable, a
     * further layer, answering focus alone): each is its own layer or the
     * card's background, not under the wrapper. And the ripple's mask, the
     * foregroundShapeDrawable that shapes its wave from the same shape list:
     * the wrapper hands it the real state after the ripple has handed it the
     * stripped one, so a wave fading after a lift under the pen stays clipped
     * to the hovered row's rounding, as stock's.
     *
     * <p>Every list item card of the app is clickable from its layout, so its
     * clickable foreground stands from its construction.
     */
    static void listItemCard(ListItemCardView card) {
        final LayerDrawable layers =
                (LayerDrawable) ((InsetDrawable) card.getForeground()).getDrawable();
        if (layers.getDrawable(CARD_RIPPLE_LAYER) instanceof RippleWithoutHover) return;
        final Core[] core = new Core[1];
        core[0] = new Core(card.getRippleColor(), () -> card.setCardForegroundColor(
                ColorStateList.valueOf(core[0].color())));
        final RippleDrawable ripple = (RippleDrawable) layers.getDrawable(CARD_RIPPLE_LAYER);
        // THE RIPPLE'S BOUNDS, read before the wrap: DrawableWrapper's
        // constructor (setDrawable) hands the ripple the new wrapper's own
        // empty bounds, and LayerDrawable.setDrawable(int, Drawable) then
        // gives the wrapper the displaced child's bounds, which are those
        // empty ones.
        final Rect bounds = ripple.copyBounds();
        final RippleWithoutHover wrapper = new RippleWithoutHover(ripple, core[0]);
        layers.setDrawable(CARD_RIPPLE_LAYER, wrapper);
        // THE RIPPLE'S CALLBACK IS THE WRAPPER AGAIN: the constructor made it
        // so, and LayerDrawable.setDrawable(int, Drawable) then clears the
        // displaced child's callback, which is this same ripple; without it
        // the wave's own invalidateSelf would reach nobody.
        ripple.setCallback(wrapper);
        // What the constructor set on the ripple from the wrapper's defaults,
        // each brought back to the layers' own, the wrapper handing each on
        // (DrawableWrapper.onBoundsChange, onLevelChange,
        // onLayoutDirectionChanged, setVisible, and onStateChange above);
        // its hotspot it never touches.
        wrapper.setBounds(bounds);
        wrapper.setLevel(layers.getLevel());
        wrapper.setLayoutDirection(layers.getLayoutDirection());
        wrapper.setVisible(layers.isVisible(), false);
        wrapper.setState(layers.getState());
    }

    /**
     * The ripple's wrapper ({@link #listItemCard} says why): every other call
     * reaches the ripple as DrawableWrapper hands it on (draw, bounds,
     * hotspot, visibility, jumpToCurrentState).
     */
    private static final class RippleWithoutHover extends DrawableWrapper {
        final Core core;

        RippleWithoutHover(RippleDrawable ripple, Core core) {
            super(ripple);
            this.core = core;
        }

        @Override
        protected boolean onStateChange(int[] state) {
            final RippleDrawable ripple = (RippleDrawable) getDrawable();
            final boolean rippleChanged = ripple.setState(withoutHover(state));
            final boolean maskChanged =
                    ripple.findDrawableByLayerId(android.R.id.mask).setState(state);
            core.onState(state);
            return rippleChanged || maskChanged;
        }
    }

    /** `state` with state_hovered taken out. */
    private static int[] withoutHover(int[] state) {
        int kept = 0;
        for (int s : state) {
            if (s != android.R.attr.state_hovered) ++kept;
        }
        final int[] out = new int[kept];
        int n = 0;
        for (int s : state) {
            if (s != android.R.attr.state_hovered) out[n++] = s;
        }
        return out;
    }

    // -- A ListView's rows ---------------------------------------------------

    /**
     * A list's rows: each row's background is its layer, the row's bounds
     * filled, as the list's selector, masked by the row's rectangle, fills
     * them; fed the list item's list (the class head). The rows the list
     * adds later take theirs as they are added (ViewGroup.dispatchViewAdded,
     * which every addViewInLayout of a new row reaches; a recycled row keeps
     * its own). A row stands on no stock background of its own (AppCompat's
     * ListMenuView style sets no item background, Material 3's checked text
     * view none).
     *
     * <p>THE ROW'S HOVERED STATE: a row is not clickable, the list takes its
     * taps, so the row never takes the hovered state by itself
     * (View.isHoverable). So while the pen hovers over the list where no row
     * takes the event itself, the enabled row under it is set hovered and
     * every other row is not. A hovered row then takes its own hover events
     * (View.onHoverEvent keeps a hovered view's state), and the list, which
     * makes every child under the pen a hover target
     * (ViewGroup.dispatchHoverEvent), sends that row its HOVER_EXIT when the
     * pen leaves it, lifts off its range or touches down, at which the row
     * leaves the state itself. The list's own HOVER_EXIT, which it also takes
     * at the moment a hovered row takes the events over, changes nothing
     * here. The list's own hover handling runs on as stock (the listener
     * returns false).
     *
     * <p>THE LIST'S SELECTOR, the stock ripple beside the rows' layer, is
     * drawn by the list, not by a row, so no row strikes it; AOSP's
     * AbsListView.shouldShowSelector (level 3, the android15-release branch,
     * read 2026-12-11) is `(isFocused() && !isInTouchMode()) ||
     * (touchModeDrawsInPressedState() && isPressed())`, false under a
     * hovering pen in touch mode. AbsListView's hover handling past that was
     * not read whole, so what a framework's selector does under the hover is
     * not known here beyond it.
     */
    static void rows(ListView list) {
        if (list.getTag(R.id.hover_layer) != null) return;
        list.setTag(R.id.hover_layer, Boolean.TRUE);
        for (int c = 0; c < list.getChildCount(); ++c) row(list.getChildAt(c));
        list.setOnHierarchyChangeListener(new ViewGroup.OnHierarchyChangeListener() {
            @Override
            public void onChildViewAdded(View parent, View child) {
                row(child);
            }

            @Override
            public void onChildViewRemoved(View parent, View child) {}
        });
        list.setOnHoverListener((v, event) -> {
            final int action = event.getActionMasked();
            if (action != MotionEvent.ACTION_HOVER_ENTER
                    && action != MotionEvent.ACTION_HOVER_MOVE) {
                return false;
            }
            final int position =
                    list.pointToPosition((int) event.getX(), (int) event.getY());
            final ListAdapter adapter = list.getAdapter();
            final boolean live = position != ListView.INVALID_POSITION
                    && adapter != null && adapter.isEnabled(position);
            final View target = live
                    ? list.getChildAt(position - list.getFirstVisiblePosition())
                    : null;
            for (int c = 0; c < list.getChildCount(); ++c) {
                final View row = list.getChildAt(c);
                row.setHovered(row == target && row.isEnabled());
            }
            return false;
        });
    }

    private static void row(View row) {
        if (row.getBackground() instanceof Ground) return;
        row.setBackground(new Ground(AppCompatResources.getColorStateList(
                row.getContext(),
                com.google.android.material.R.color.m3_list_item_ripple_color_selector),
                -1f));
    }

    // -- The round grounds ---------------------------------------------------

    /**
     * A toolbar's back arrow (AppCompat's Toolbar makes it an ImageButton of
     * toolbarNavigationButtonStyle, whose ground is the theme's
     * toolbarNavigationButtonBackground, m3_default_control_background: a
     * ripple of 20 dp radius): the layer, fed the standard icon button's
     * list in the arrow's own role (the class head), as a circle of that
     * ripple's radius under the stock ground. The arrow is
     * the toolbar's child that wears the navigation icon
     * (Toolbar.getNavigationIcon is that button's drawable).
     */
    static void toolbar(Toolbar toolbar) {
        final Drawable icon = toolbar.getNavigationIcon();
        if (icon == null) return;
        for (int c = 0; c < toolbar.getChildCount(); ++c) {
            final View child = toolbar.getChildAt(c);
            if (child instanceof ImageButton && ((ImageButton) child).getDrawable() == icon) {
                underGround(child);
            }
        }
    }

    // The layer under a view's stock ripple ground, a circle of the ripple's
    // own radius (RippleDrawable.getRadius, the radius its background draws,
    // drawPatternedBackground) at the view's center; the two as one
    // LayerDrawable, the stock ripple on top as its own layer, so it keeps
    // its unbounded press (LayerDrawable.isProjected asks its layers).
    private static void underGround(View view) {
        final Drawable stock = view.getBackground();
        if (stock instanceof Grounded) return;
        final float radius = ((RippleDrawable) stock).getRadius();
        final Grounded grounded =
                new Grounded(new Ground(iconButtonList(view), radius), stock);
        view.setBackground(grounded);
        // THE STOCK RIPPLE'S CALLBACK IS THE LAYER AGAIN: the LayerDrawable's
        // constructor made it so, and View.setBackgroundDrawable then clears
        // the old background's callback, which is this same ripple; without
        // it the wave's own invalidateSelf would reach nobody. ITS VISIBILITY
        // COMES BACK BY ITSELF: the same call hides the old background where
        // the view is attached and then sets the new one's, and
        // LayerDrawable.setVisible hands the visibility to every layer
        // whether or not its own changed; where the view is not attached
        // neither is touched, and the attach sets the new background's.
        stock.setCallback(grounded);
    }

    // The standard icon button's ripple list in the back arrow's role: the
    // library's m3_button_ripple_color_selector under the standard icon
    // button's theme overlay with its colorOnContainer the app bar's leading
    // icon role, on-surface, the arrow's own tint (values/page_shell.xml's
    // ThemeOverlay.Warptempo.PageBar.Navigation), over the view's own themed
    // context.
    private static ColorStateList iconButtonList(View view) {
        return AppCompatResources.getColorStateList(
                new ContextThemeWrapper(view.getContext(),
                        R.style.ThemeOverlay_Warptempo_PageBar_Navigation),
                com.google.android.material.R.color.m3_button_ripple_color_selector);
    }

    /**
     * A stock ground with the layer under it, the stock ripple kept from the
     * hover (the class head's THE STRIKE): the LayerDrawable hands every
     * layer the real state as it does, then the stock ripple is handed it
     * without state_hovered; the layer under it keeps the real state. A
     * state handed again unchanged reaches no layer: this LayerDrawable's own
     * state is the real one, so Drawable.setState runs no onStateChange.
     */
    private static final class Grounded extends LayerDrawable {
        /** The stock ripple's layer, over the layer's own (index 0). */
        private static final int STOCK_LAYER = 1;

        Grounded(Ground layer, Drawable stock) {
            super(new Drawable[] {layer, stock});
        }

        @Override
        protected boolean onStateChange(int[] state) {
            final boolean layersChanged = super.onStateChange(state);
            final boolean stockChanged =
                    getDrawable(STOCK_LAYER).setState(withoutHover(state));
            return layersChanged || stockChanged;
        }
    }

    /**
     * The layer drawn as its own drawable: the bounds filled, or (radius at
     * or above 0) a circle of that radius at the bounds' center, in the
     * core's color now.
     */
    private static final class Ground extends Drawable {
        private final Core core;
        private final float radius;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);

        Ground(ColorStateList list, float radius) {
            this.radius = radius;
            this.core = new Core(list, this::invalidateSelf);
        }

        @Override
        public boolean isStateful() {
            return true;
        }

        @Override
        protected boolean onStateChange(int[] state) {
            core.onState(state);
            return true;
        }

        @Override
        public void draw(Canvas canvas) {
            final int color = core.color();
            if (color == Color.TRANSPARENT) return;
            paint.setColor(color);
            final Rect b = getBounds();
            if (radius < 0f) {
                canvas.drawRect(b, paint);
            } else {
                canvas.drawCircle(b.exactCenterX(), b.exactCenterY(), radius, paint);
            }
        }

        @Override
        public void setAlpha(int alpha) {}

        @Override
        public void setColorFilter(ColorFilter filter) {}

        @Override
        public int getOpacity() {
            return PixelFormat.TRANSLUCENT;
        }
    }
}
