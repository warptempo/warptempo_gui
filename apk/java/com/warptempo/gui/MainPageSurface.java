package com.warptempo.gui;

import android.view.ViewGroup;
import com.google.android.material.appbar.MaterialToolbar;
import com.google.android.material.button.MaterialButton;

/**
 * THE MAIN PAGE'S MATERIAL PART (architect 2026-11-29, the port to real
 * Material 3 components): the top bar's title and the row of six keys
 * (res/layout/main.xml), over the canvas on which the painted page still
 * stands whole. THE TITLE is the BAR section's (UiModels.Bar.title). THE SIX
 * KEYS are bound BY NAME to their roster keys through UiKeys.bind, which
 * owns each key's face, tap, hold, repeat and tooltip: Play / Stop, Undo,
 * Redo, Follow, Zoom In and Zoom Out. THE DRAWINGS are this surface's table,
 * from the native drawings' names to the Material Symbols under
 * res/drawable/: Play / Stop's two faces, the other five one each (FOLLOW's
 * a checkable pair, its filled form the lit one).
 */
final class MainPageSurface implements UiSurface {

    private static final UiKeys.Icons ICONS = new UiKeys.Icons()
            .put("MediaPlaybackStart", R.drawable.ic_play_arrow)
            .put("MediaPlaybackStop", R.drawable.ic_stop)
            .put("EditUndo", R.drawable.ic_undo)
            .put("EditRedo", R.drawable.ic_redo)
            .put("GoJump", R.drawable.ic_my_location_toggle)
            .put("ZoomIn", R.drawable.ic_zoom_in)
            .put("ZoomOut", R.drawable.ic_zoom_out);

    @Override
    public void attach(UiHub hub) {
        final ViewGroup root = hub.root();
        final MaterialToolbar toolbar = root.findViewById(R.id.toolbar);
        hub.subscribe(UiModels.Bar.class, bar -> toolbar.setTitle(bar.title));

        bind(hub, R.id.key_play_stop, "TransportPlayStop");
        bind(hub, R.id.key_undo, "Undo");
        bind(hub, R.id.key_redo, "Redo");
        bind(hub, R.id.key_follow, "IconFollow");
        bind(hub, R.id.key_zoom_in, "IconZoomIn");
        bind(hub, R.id.key_zoom_out, "IconZoomOut");
    }

    private static void bind(UiHub hub, int viewId, String rosterName) {
        final MaterialButton button = hub.root().findViewById(viewId);
        UiKeys.bind(hub, button, rosterName, ICONS);
    }
}
