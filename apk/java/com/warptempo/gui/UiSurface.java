package com.warptempo.gui;

/**
 * ONE SURFACE OF THE MATERIAL CHROME (architect 2026-11-29, the port to real
 * Material 3 components): a class of its own that shows some of the
 * snapshot's sections in Material views and sends the chrome's commands. The
 * whole of what a surface is given and may do is UiHub's class comment, the
 * surfaces' contract. A surface is listed once, in MainActivity.surfaces(),
 * and attached once, on the UI thread, after the layout is inflated and
 * before the native loop starts.
 */
interface UiSurface {
    /**
     * Find or make this surface's views and subscribe to the sections it
     * shows. Called once, on the UI thread; every model then arrives through
     * the listeners registered here.
     */
    void attach(UiHub hub);
}
