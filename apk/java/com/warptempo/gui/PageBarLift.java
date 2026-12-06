package com.warptempo.gui;

import android.view.View;
import androidx.coordinatorlayout.widget.CoordinatorLayout;
import androidx.recyclerview.widget.RecyclerView;

/**
 * THE PAGES' TOP BARS FOLLOW THEIR LIST AFTER EVERY LAYOUT (architect
 * 2026-12-01: "we follow the spec unless there's a reason to discuss it";
 * the bars' arrangement and roles are stated once, at
 * layout/page_shell.xml's head, every page's). The library's arrangement
 * decides the lift at a nested scroll of the list (a drag, a fling) and at the
 * CoordinatorLayout's layout, where AppBarLayout.BaseBehavior.onLayoutChild
 * runs BEFORE the list's own layout of that pass and so reads the list as it
 * stood; the pre-draw dispatch that follows (CoordinatorLayout's
 * onChildViewsChanged) skips a bar whose rect has not changed. So a change
 * of the list the surface makes itself, a scrollToPosition (entering a
 * folder, the walk keys, the car, a preset just saved) or rows that leave
 * (a delete), reaches the bar only at a later layout or drag.
 *
 * <p>THIS IS OURS, ON THE LIBRARY'S PUBLIC API: after every layout of the
 * page's window (ViewTreeObserver.OnGlobalLayoutListener, which
 * ViewRootImpl.performTraversals dispatches after performLayout and before
 * the draw, for every traversal that laid anything out) it asks the
 * CoordinatorLayout to dispatch its dependents' change for each view the
 * list depends on (CoordinatorLayout.getDependencies /
 * dispatchDependentViewsChanged, the very call its pre-draw makes on a moved
 * bar). The library then decides as it always does:
 * AppBarLayout.ScrollingViewBehavior.onDependentViewChanged pins the list
 * under the bar (where it already stands) and updateLiftedStateIfNeeded sets
 * the lift by AppBarLayout.shouldLift, with the library's own transition. No
 * rule of the lift is restated here. NOT RecyclerView.OnScrollListener:
 * RecyclerView 1.2.1 calls onScrolled(0, 0) after a layout only where the
 * first or last laid-out position changed (dispatchLayoutStep3's
 * didChildRangeChange), so a scroll of part of a row, which can carry the
 * list to its top or off it, would not reach it.
 */
final class PageBarLift {

    private PageBarLift() {}

    /** The bar over `list`, a CoordinatorLayout's child, follows it. */
    static void follow(RecyclerView list) {
        final CoordinatorLayout coordinator = (CoordinatorLayout) list.getParent();
        list.getViewTreeObserver().addOnGlobalLayoutListener(() -> {
            for (View bar : coordinator.getDependencies(list)) {
                coordinator.dispatchDependentViewsChanged(bar);
            }
        });
    }
}
