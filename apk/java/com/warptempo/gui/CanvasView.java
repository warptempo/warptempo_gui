package com.warptempo.gui;

import android.content.Context;
import android.util.AttributeSet;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.ViewParent;

/**
 * THE CANVAS'S VIEW (architect 2026-11-29, the port to real Material 3
 * components; Package 0, the spike): the SurfaceView on which the native
 * library paints the whole old GUI with EGL, and the view that hands it every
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
 */
public final class CanvasView extends SurfaceView implements SurfaceHolder.Callback {

    public CanvasView(Context context, AttributeSet attrs) {
        super(context, attrs);
        getHolder().addCallback(this);
        setFocusable(true);
        setFocusableInTouchMode(true);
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
        if (event.getActionMasked() == MotionEvent.ACTION_DOWN) {
            final ViewParent parent = getParent();
            if (parent != null) parent.requestDisallowInterceptTouchEvent(true);
        }
        MainActivity.nativeMotion(event);
        return true;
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
