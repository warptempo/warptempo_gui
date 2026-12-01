package com.warptempo.gui;

import android.content.res.ColorStateList;
import android.graphics.drawable.DrawableWrapper;
import android.graphics.drawable.InsetDrawable;
import android.graphics.drawable.LayerDrawable;
import android.graphics.drawable.RippleDrawable;
import android.view.MotionEvent;
import android.view.View;
import android.widget.ListAdapter;
import android.widget.ListView;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.card.MaterialCardView;
import com.google.android.material.color.MaterialColors;

/**
 * THE HOVER'S CODE ROADS (architect 2026-11-30, every interactive control of
 * the chrome shows Material's hovered state; res/values/hover.xml's head is
 * THE RULE, and its roads 2 and 4 and the code half of road 3 are these):
 * where a resource alone cannot give a control its hover, the site that
 * builds the control calls one of these once.
 *
 * <p>{@link #container}: A BUTTON WITH A FILLED CONTAINER (the view pairs'
 * tonal members). A color state list names one color per state and cannot
 * composite two, so the hovered container, the stock container with the
 * content color's state layer over it, is computed here from the button's own
 * two stock lists.
 *
 * <p>{@link #rows}: A LISTVIEW'S ROWS (a popup menu's, an alert dialog's
 * single-choice list's). A row is not clickable, the list takes its taps, so
 * the row never takes the hovered state by itself (View.isHoverable); its fill
 * is its background (hover.xml's styles), and this gives it the state.
 *
 * <p>{@link #listItemCard}: A LIST ITEM CARD'S STOCK RIPPLE, kept from the
 * hover so that the card's hover is its fill alone (hover.xml's road 3).
 */
final class HoverFill {

    private HoverFill() {}

    /**
     * The layer of the card's clickable foreground that holds its ripple:
     * MaterialCardViewHelper.getClickableForeground builds that LayerDrawable
     * as {ripple, foregroundContentDrawable, checkedIcon} (Material Components
     * 1.14.0), and nothing of the helper replaces a layer but the checked
     * icon's (setCheckedIcon, by its layer id).
     */
    private static final int CARD_RIPPLE_LAYER = 0;

    /**
     * Keeps THE CARD'S STOCK RIPPLE FROM THE HOVER (architect 2026-12-01: the
     * card lists' hover is brought to the same 8 % as every other control's):
     * the ripple never receives state_hovered, and its press, its focus and
     * its wave stay the library's.
     *
     * <p>WHY THE STATE AND NOT THE COLOR: measured on this tablet, the card's
     * ripple draws its hover at 24 % (the hovered color's 0.40 times 0.6, where
     * AOSP's RippleDrawable gives the hover 0.2), stacked on the fill; and a
     * ripple whose hovered color is transparent still blips at the hover's
     * exit, its background opacity having run under an invisible color and
     * fading out in the resting one. RippleDrawable.onStateChange starts its
     * background only from state_hovered or state_focused
     * (setBackgroundActive), so a ripple that never sees state_hovered draws
     * nothing for the hover, entry or exit.
     *
     * <p>THE SEAT: the ripple's own layer of the card's clickable foreground
     * (the card's foreground is an InsetDrawable over that LayerDrawable),
     * replaced by a wrapper around the same RippleDrawable. Every road the
     * state takes to the ripple runs through that layer: the card's own
     * drawable state, which a list item card duplicates from its
     * ListItemLayout (the list item style's duplicateParentState), reaches its
     * foreground, which hands it to each layer (LayerDrawable.onStateChange).
     * The seat survives every re-seat the library makes: the helper builds the
     * ripple and the LayerDrawable once and keeps them (getClickableForeground),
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
     * foregroundContentDrawable (the same shape list, and the fill of road
     * 3), the checked icon (the list item style's @null) and the focus ring
     * (FocusRingDrawable, a further layer, answering focus alone): each is its
     * own layer or the card's background, not under the wrapper. And the
     * ripple's mask, the foregroundShapeDrawable that shapes its wave from the
     * same shape list: the wrapper hands it the real state after the ripple
     * has handed it the stripped one, so a wave fading after a lift under the
     * pen stays clipped to the hovered row's rounding, as stock's.
     *
     * <p>Called once for every list item card of the app, at the site that
     * makes its row (the settings page, the trim presets and the BPM form, the
     * render player): every such card is clickable from its layout, so its
     * clickable foreground stands from its construction.
     */
    static void listItemCard(MaterialCardView card) {
        final LayerDrawable layers =
                (LayerDrawable) ((InsetDrawable) card.getForeground()).getDrawable();
        final RippleWithoutHover wrapper = new RippleWithoutHover(
                (RippleDrawable) layers.getDrawable(CARD_RIPPLE_LAYER));
        layers.setDrawable(CARD_RIPPLE_LAYER, wrapper);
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

        RippleWithoutHover(RippleDrawable ripple) {
            super(ripple);
        }

        @Override
        protected boolean onStateChange(int[] state) {
            final RippleDrawable ripple = (RippleDrawable) getDrawable();
            final boolean rippleChanged = ripple.setState(withoutHover(state));
            final boolean maskChanged =
                    ripple.findDrawableByLayerId(android.R.id.mask).setState(state);
            return rippleChanged || maskChanged;
        }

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
    }

    /**
     * Gives the button a backgroundTint list that is its stock one with THE
     * HOVERED FILL layered over the container: in every enabled, unpressed,
     * hovered state, the stock container color with the content color the
     * button's stock ripple list (rippleColor) gives that hovered state, at the
     * hover state-layer opacity (R.dimen.hover_state_layer_opacity; the
     * ripple's own alpha is the pre-scaled one hover.xml's head names, so only
     * its color is read), composited by the library's MaterialColors.layer.
     * Every other state keeps the stock container. The stock list of a
     * MaterialButton style varies only with enabled, checkable and checked
     * (m3_button_background_color_selector), which the states below cover.
     * Called once, after inflation; the colors are those of the button's own
     * themed context as it stands then. A system light / dark switch does not
     * rebuild the activity (the manifest's configChanges holds uiMode, and
     * nothing here answers onConfigurationChanged), so the list keeps the
     * mode it was built in, as every view already inflated keeps its own
     * colors.
     */
    static void container(MaterialButton button) {
        final ColorStateList base = button.getBackgroundTintList();
        final ColorStateList ripple = button.getRippleColor();
        final float opacity =
                button.getResources().getFloat(R.dimen.hover_state_layer_opacity);
        final int enabled = android.R.attr.state_enabled;
        final int hovered = android.R.attr.state_hovered;
        final int pressed = android.R.attr.state_pressed;
        final int checkable = android.R.attr.state_checkable;
        final int checked = android.R.attr.state_checked;
        // The three kinds a button is: checkable and checked, checkable and
        // unchecked, uncheckable; each as a selector spec and as a state.
        final int[][] kindSpecs = {
            {checkable, checked}, {checkable, -checked}, {-checkable},
        };
        final int[][] kindStates = {{checkable, checked}, {checkable}, {}};
        final int[][] specs = new int[1 + 2 * kindSpecs.length][];
        final int[] colors = new int[specs.length];
        int n = 0;
        specs[n] = new int[] {-enabled};
        colors[n++] = base.getColorForState(new int[] {}, base.getDefaultColor());
        for (int k = 0; k < kindSpecs.length; ++k) {
            final int[] state = concat(new int[] {enabled, hovered}, kindStates[k]);
            final int container = base.getColorForState(state, base.getDefaultColor());
            final int content = ripple.getColorForState(state, ripple.getDefaultColor());
            specs[n] = concat(new int[] {hovered, -pressed}, kindSpecs[k]);
            colors[n++] = MaterialColors.layer(container, content | 0xFF000000, opacity);
        }
        for (int k = 0; k < kindSpecs.length; ++k) {
            specs[n] = kindSpecs[k];
            colors[n++] = base.getColorForState(
                    concat(new int[] {enabled}, kindStates[k]), base.getDefaultColor());
        }
        button.setBackgroundTintList(new ColorStateList(specs, colors));
    }

    /**
     * Gives the list's rows the hovered state: while the pen hovers over the
     * list where no row takes the event itself, the enabled row under it is
     * set hovered and every other row is not. A hovered row then takes its own
     * hover events (View.onHoverEvent keeps a hovered view's state), and the
     * list, which makes every child under the pen a hover target
     * (ViewGroup.dispatchHoverEvent), sends that row its HOVER_EXIT when the
     * pen leaves it, lifts off its range or touches down, at which the row
     * leaves the state itself. The list's own HOVER_EXIT, which it also takes
     * at the moment a hovered row takes the events over, changes nothing
     * here. The list's own hover handling runs on as stock (the listener
     * returns false).
     */
    static void rows(ListView list) {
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

    private static int[] concat(int[] a, int[] b) {
        final int[] out = new int[a.length + b.length];
        System.arraycopy(a, 0, out, 0, a.length);
        System.arraycopy(b, 0, out, a.length, b.length);
        return out;
    }
}
