package com.warptempo.gui;

import android.content.res.ColorStateList;
import android.view.MotionEvent;
import android.view.View;
import android.widget.ListAdapter;
import android.widget.ListView;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.color.MaterialColors;

/**
 * THE HOVER'S TWO CODE ROADS (architect 2026-11-30, every interactive control
 * of the chrome shows Material's hovered state; res/values/hover.xml's head is
 * THE RULE, and its roads 2 and 4 are these): where a resource alone cannot
 * give a control the hovered fill, the site that builds the control calls one
 * of these once.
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
 */
final class HoverFill {

    private HoverFill() {}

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
