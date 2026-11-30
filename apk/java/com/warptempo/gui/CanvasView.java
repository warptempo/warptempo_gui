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
 * library paints the whole painted GUI with EGL, and the view that hands it every
 * pointer event. Its two halves of the JNI contract
 * (src/gui/android_bridge_glue.cpp's head) are called through MainActivity,
 * where the natives are declared, and always on the UI thread.
 *
 * <p>THE SURFACE: this view's own SurfaceHolder.Callback. Every
 * surfaceChanged hands the surface down (nativeSurfaceChanged: the first call
 * on a new surface waits until the loop has taken the window, a later one is
 * a resize and returns at once); surfaceDestroyed waits until the loop has let
 * the window go (nativeSurfaceDestroyed), the SurfaceHolder contract. Neither
 * is called under any lock. surfaceCreated does nothing: a surfaceChanged
 * always follows it. The layout keeps this view's size constant, so a resize
 * is the system's alone (res/layout/main.xml's head).
 *
 * <p>THE POINTER: touches (onTouchEvent), the hovering pen (onHoverEvent) and
 * the generic events, the stylus button's press and release among them
 * (onGenericMotionEvent), each go down as they are (nativeMotion, a native
 * copy decoded by the same on_input_event as ever) and are consumed. A
 * consumed hover event is not offered to onGenericMotionEvent as well, so no
 * event goes down twice. At a down the parent is told never to intercept the
 * gesture, so a gesture begun on the canvas runs on over the chrome until the
 * lift (the framework keeps the view that took the down as the touch target).
 * Focusable in touch mode, so a tap on the canvas takes focus from a key.
 *
 * <p>THE LIFT'S FLING (architect 2026-11-29: the waveform flings like a stock
 * Android list; the rule's owner is src/gui/canvas_scroll.h). The velocity
 * and the fling it makes are Android's own, read here and nowhere imitated: a
 * VelocityTracker takes every touch event of a gesture, as a stock scrolling
 * view feeds its own (HorizontalScrollView.onTouchEvent), and at the last
 * pointer's lift (ACTION_UP) the lifting pointer's x velocity is computed in
 * px a second, capped at the platform's maximum fling velocity; where it
 * passes the platform's minimum (ViewConfiguration's two scaled numbers, the
 * stock gate) the platform's scrollers are asked, once, what fling it makes
 * — the distance OverScroller.fling travels from 0 with no bounds (what
 * RecyclerView asks; getFinalX) and the duration Scroller.fling takes
 * (getDuration; OverScroller's own is hidden, and both classes compute it by
 * one formula from the scroll friction and the display's density) — and the
 * three numbers go down as ONE MESSAGE IMMEDIATELY BEFORE THE LIFT'S OWN
 * EVENT (nativeFling, then nativeMotion: the bridge's ordered queue keeps
 * them so). Each scroller is finished at once after it is read: it only
 * answered a question, and a scroller left running would fold its velocity
 * into the next fling it is asked (their flywheel). Whether a pan ended at
 * that lift, and so whether anything flings, is the native side's to know.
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
    // gate, the platform's distance and duration, one message.
    private void offerFling(MotionEvent lift) {
        velocityTracker.computeCurrentVelocity(1000, maximumFlingVelocity);
        final int velocity = (int) velocityTracker.getXVelocity(
                lift.getPointerId(lift.getActionIndex()));
        if (Math.abs(velocity) <= minimumFlingVelocity) return;
        flingDistance.fling(0, 0, velocity, 0,
                Integer.MIN_VALUE, Integer.MAX_VALUE, 0, 0);
        final int distance = flingDistance.getFinalX();
        flingDistance.abortAnimation();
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
