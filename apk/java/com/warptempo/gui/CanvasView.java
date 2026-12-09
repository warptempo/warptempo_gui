package com.warptempo.gui;

import android.content.Context;
import android.util.AttributeSet;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.VelocityTracker;
import android.view.ViewConfiguration;
import android.view.ViewParent;
import android.widget.OverScroller;
import android.widget.Scroller;

/**
 * THE CANVAS'S VIEW (architect 2026-11-29, the port to real Material 3
 * components): the SurfaceView on which the native
 * library paints the canvas with EGL (the lane, its ruler and its flags, the
 * waveform; the Material chrome around it and over it is views and windows
 * of its own), and the view that hands the native side every pointer
 * event this view receives. Its two halves of the JNI contract
 * (src/gui/android_bridge_glue.cpp's head) are called through MainActivity,
 * where the natives are declared, and always on the UI thread.
 *
 * <p>THE SURFACE: this view's own SurfaceHolder.Callback. Every
 * surfaceChanged hands the surface down (nativeSurfaceChanged: the first call
 * on a new surface waits until the loop has taken the window, a later one is
 * a resize and returns at once); surfaceDestroyed waits until the loop has let
 * the window go (nativeSurfaceDestroyed), the SurfaceHolder contract. Neither
 * is called under any lock. surfaceCreated does nothing: a surfaceChanged
 * always follows it. The layout never relays this view, its height the
 * room between the rows from the page's first layout on (the page's two
 * system heights seated once before it, MainActivity.seatPage), and no
 * bar's coming or going reaches it, so a resize is the window's own alone
 * (res/layout/main.xml's head). THE
 * VIEW'S ALPHA is PageShell's alone (its THE MOTION: the canvas fades on its
 * own alpha as a page comes and goes, the surface untouched).
 *
 * <p>THE POINTER: touches (onTouchEvent), the hovering pen (onHoverEvent) and
 * the generic events, the stylus button's press and release among them
 * (onGenericMotionEvent), each go down as they are (nativeMotion, a native
 * copy decoded by the platform's on_input_event) and are consumed. A
 * consumed hover event is not offered to onGenericMotionEvent as well, so no
 * event goes down twice. At a down the parent is told never to intercept the
 * gesture, so a gesture begun on the canvas runs on over the chrome until the
 * lift (the framework keeps the view that took the down as the touch target).
 * Focusable, in touch mode too, so the window's focus may rest on it (where
 * the framework seats a focus in touch mode, it takes a view focusable in
 * touch mode). A TAP TAKES NO FOCUS: onTouchEvent never runs View's own,
 * which is where a touch asks for focus.
 *
 * <p>THE LIFT'S FLING (architect 2026-11-29: the waveform flings like a stock
 * Android list; the rule's owner is src/gui/canvas_scroll.h). The velocity
 * and the fling it makes are Android's own, read here and nowhere imitated: a
 * VelocityTracker takes every touch event of a gesture, as a stock scrolling
 * view feeds its own (HorizontalScrollView.onTouchEvent), and at the last
 * pointer's lift (ACTION_UP) the lifting pointer's x velocity is computed in
 * px a second, capped at the platform's maximum fling velocity; where it
 * passes the platform's minimum (ViewConfiguration's two scaled numbers, the
 * stock gate) the platform's scrollers are asked, once, what fling they make
 * of it, and the three numbers go down as ONE MESSAGE IMMEDIATELY BEFORE THE
 * LIFT'S OWN EVENT (nativeFling, then nativeMotion: the bridge's ordered
 * queue keeps them so). THE DISTANCE IS THE ONE A STOCK LIST'S FLING ENDS AT
 * (level 3, architect 2026-12-01): OverScroller.fling from 0 with no bounds
 * (Integer.MIN_VALUE to Integer.MAX_VALUE, RecyclerView's ViewFlinger.fling,
 * read in the linked androidx.recyclerview 1.2.1), then its getFinalX —
 * SplineOverScroller.fling's mSplineDistance, the spline's distance
 * TRUNCATED toward zero ((int) (totalDistance * Math.signum(velocity)));
 * Scroller.fling ROUNDS the same distance (Math.round), a device px farther on
 * about half the lifts. THE DURATION IS Scroller's getDuration, because
 * OverScroller's getDuration is hidden from the SDK (@hide): at AOSP
 * android-15.0.0_r1 the two classes compute it by one formula
 * (getSplineFlingDuration, (int) (1000 * exp(l / (DECELERATION_RATE - 1)))
 * with l = getSplineDeceleration of the same velocity) from the same inputs
 * (the scroll friction ViewConfiguration.getScrollFriction, the physical
 * coefficient GRAVITY_EARTH x 39.37 x density x 160 x 0.84, INFLEXION 0.35),
 * so the pair is the one fling OverScroller makes, which the ported curve
 * (src/gui/scroll_physics.h) reads as one. Each scroller is finished at once
 * after it is read: it only answered a question, and a scroller left running
 * would fold its velocity into the next fling it is asked (its flywheel;
 * the native side ends a fling at every down). Whether a pan, or the pen
 * barrel's zoom (architect 2026-12-01: its lift takes the same offer),
 * ended at that lift, and so whether anything flings, is the native side's
 * to know.
 */
public final class CanvasView extends SurfaceView implements SurfaceHolder.Callback {

    private final int minimumFlingVelocity;
    private final int maximumFlingVelocity;
    private final OverScroller flingDistance;
    private final Scroller flingDuration;
    private VelocityTracker velocityTracker;

    public CanvasView(Context context, AttributeSet attrs) {
        super(context, attrs);
        getHolder().addCallback(this);
        setFocusable(true);
        setFocusableInTouchMode(true);
        // No focus highlight at a key event: FOCUS HAS NO PAINT on the canvas.
        setDefaultFocusHighlightEnabled(false);
        final ViewConfiguration configuration = ViewConfiguration.get(context);
        minimumFlingVelocity = configuration.getScaledMinimumFlingVelocity();
        maximumFlingVelocity = configuration.getScaledMaximumFlingVelocity();
        flingDistance = new OverScroller(context);
        flingDuration = new Scroller(context);
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width,
                               int height) {
        MainActivity.nativeSurfaceChanged(holder.getSurface());
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        MainActivity.nativeSurfaceDestroyed();
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        final int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            final ViewParent parent = getParent();
            if (parent != null) parent.requestDisallowInterceptTouchEvent(true);
            if (velocityTracker == null) velocityTracker = VelocityTracker.obtain();
            else velocityTracker.clear();
        }
        if (velocityTracker != null) {
            velocityTracker.addMovement(event);
            if (action == MotionEvent.ACTION_UP) offerFling(event);
        }
        MainActivity.nativeMotion(event);
        if (velocityTracker != null && (action == MotionEvent.ACTION_UP
                || action == MotionEvent.ACTION_CANCEL)) {
            velocityTracker.recycle();
            velocityTracker = null;
        }
        return true;
    }

    // THE LIFT'S FLING, the class comment's rule: the velocity, the stock
    // gate, the distance OverScroller's fling ends at (a stock list's) and
    // the duration Scroller answers for the same fling (OverScroller's own
    // getter is hidden; the class comment says why the two are one fling's),
    // one message.
    private void offerFling(MotionEvent lift) {
        velocityTracker.computeCurrentVelocity(1000, maximumFlingVelocity);
        final int velocity = (int) velocityTracker.getXVelocity(
                lift.getPointerId(lift.getActionIndex()));
        if (Math.abs(velocity) <= minimumFlingVelocity) return;
        flingDistance.fling(0, 0, velocity, 0,
                Integer.MIN_VALUE, Integer.MAX_VALUE,
                Integer.MIN_VALUE, Integer.MAX_VALUE);
        final int distance = flingDistance.getFinalX();
        flingDistance.forceFinished(true);
        flingDuration.fling(0, 0, velocity, 0,
                Integer.MIN_VALUE, Integer.MAX_VALUE, 0, 0);
        final int duration = flingDuration.getDuration();
        flingDuration.forceFinished(true);
        MainActivity.nativeFling(velocity, distance, duration);
    }

    @Override
    public boolean onHoverEvent(MotionEvent event) {
        MainActivity.nativeMotion(event);
        return true;
    }

    @Override
    public boolean onGenericMotionEvent(MotionEvent event) {
        MainActivity.nativeMotion(event);
        return true;
    }
}
