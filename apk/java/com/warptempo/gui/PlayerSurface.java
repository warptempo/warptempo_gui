package com.warptempo.gui;

import android.util.Log;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;
import androidx.activity.OnBackPressedCallback;
import androidx.annotation.NonNull;
import androidx.appcompat.app.AppCompatDialog;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;
import com.google.android.material.appbar.MaterialToolbar;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.listitem.ListItemCardView;
import com.google.android.material.listitem.ListItemViewHolder;
import com.google.android.material.slider.Slider;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * THE RENDER PLAYER AS A MATERIAL PAGE (architect 2026-11-29, the port to real
 * Material 3 components): a full-screen dialog over the app while the OVERLAY
 * section says the player stands (Overlay.owner OWNER_PLAYER), taken down
 * when it says otherwise, whoever closed the player. Every rule of the player
 * (what a row, a key or the scrub does, what is lit, greyed or worded) is
 * src/gui/render_player.{h,cpp}'s and arrives in the models; this class shows
 * them and sends the commands, and decides nothing. A page, not a dialog,
 * by the lists' rule (src/gui/folder_overlay.h's head: a list with keys of
 * its own is a full-screen page).
 *
 * <p>THE PAGE (layout/player_surface.xml; its window values/player_surface.xml):
 * <ul>
 * <li>THE TOP BAR, a MaterialToolbar titled with the page's name, "Renders"
 *   (architect 2026-11-30: titles where Material's own components carry
 *   one; values/player_surface_strings.xml), and the back arrow, which
 *   LEAVES: it taps the PLAYER key, the lit opener (roster "IconListen"), the
 *   one way out of an overlay with a scrub (the player has no leave button of
 *   its own). The system's Back sends the same tap. The arrow's name is the
 *   opener's own tooltip, the leave word.
 * <li>THE LIST, a stock RecyclerView of the model's rows in Material's list
 *   item (layout/player_surface_row.xml): a folder row the folder, a render
 *   row the audio file; THE HIGHLIGHTED ROW IS THE CHECKED ITEM, none where
 *   the model lights none; a tap is RowTap.
 * <li>THE FOOT ROW, the model's buttons in the model's order as keys
 *   (layout/player_surface_key.xml), THE TRANSPORT (Go to Start, Play, Next
 *   Track) FLUSH RIGHT AND EVERYTHING ELSE AT THE LEFT, the scrub and its
 *   time between (the row's order, architect 2026-11-10). Every
 *   button the model publishes is shown; each is greyed and lit as the model
 *   says, named by its word with its hold's line under it, and acts by
 *   OverlayAct, held on the system's long click where the model gives a hold
 *   line (Go to Start's and Next Track's twins, Delete's whole folder or
 *   every folder).
 * <li>THE SCRUB, Material's Slider, continuous: taken, carried and dropped as
 *   the SCRUB section's Begin / Move / End (a tap on the track is all three:
 *   the knob jumps there, as the stock Slider takes a tap); its position follows the
 *   model while no drag holds it; the time beside it is the model's own
 *   words (Scrub.label, `mm:ss / mm:ss`); its stock floating value label,
 *   shown while the knob is held, the time the drop seeks to in the same
 *   spelling (Scrub.positionWords).
 * </ul>
 *
 * <p>THE LIST'S SCROLL keeps the list's three rules (folder_overlay.h's head;
 * the listings GuiRenderPlayer::rebuild_rows and its callers): A TAP ON A ROW
 * NEVER SCROLLS (architect 2026-11-21); a
 * highlight moved by anything else (the walk pair, Play, the transport, the
 * auto-advance, the car) is brought into view by the least move; A NEW
 * LISTING of the other kind (a folder entered, Up to the folders) rests at
 * its top, or centered on its lit row (the folder just left, the playing
 * item), while a new listing of the same kind (a delete, which rebuilds the
 * list it stood in) keeps the scroll where it stood. The root lists folders
 * alone and a folder renders alone, so the first row's kind tells the two
 * apart.
 *
 * <p>A QUESTION OVER THE PLAYER (a delete's) is the questions' surface: it
 * stands over this page, and while it does the native side drops this page's
 * commands (Overlay.covered).
 */
final class PlayerSurface implements UiSurface {

    private static final String TAG = "warptempo";

    /** The roster key that opens the player and, lit, leaves it. */
    private static final String OPENER = "IconListen";

    /** The transport, flush right of the scrub (the class comment). */
    private static final Set<String> TRANSPORT = Set.of("Home", "PlayPause", "NextTrack");

    /** The one lamp of the row: a checkable key, its lit face its toggle's
     *  checked drawing (MainPageSurface's THE DRAWINGS). */
    private static final String LAMP = "RepeatOne";

    /** The list's payload for a row whose lit state alone moved. */
    private static final Object LIGHT = new Object();

    private UiHub hub;

    // The page while it stands; null otherwise.
    private AppCompatDialog dialog;
    private MaterialToolbar toolbar;
    private RecyclerView list;
    private LinearLayoutManager layout;
    private LinearLayout keysLeft;
    private LinearLayout keysRight;
    private Slider slider;
    private TextView time;
    private final PlayerSurfaceRows rows = new PlayerSurfaceRows();

    // The models the page shows. `overlay` is the newest player model: every
    // key's command carries its session.
    private UiModels.Overlay overlay;
    private UiModels.Scrub scrub;

    // The keys by the buttons' names, in the order last laid out.
    private final Map<String, MaterialButton> keys = new HashMap<>();
    private List<String> keyOrder = Collections.emptyList();
    private final Map<String, String> unmapped = new HashMap<>();

    // The listing shown and its first row's kind (-1 empty), for the scroll's
    // rules; the row last tapped, which its highlight must not scroll to.
    private long shownListing;
    private int shownKind = -1;
    private long tappedListing;
    private int tappedRow = -1;

    // A scrub gesture: its session from the Begin to the End, and whether
    // it sent a Move; `atDrop` from a drop that sent one until the next
    // SCRUB model, the knob left where it was dropped (the stop callback
    // says why).
    private boolean dragging;
    private long dragSession;
    private boolean dragMoved;
    private boolean atDrop;

    @Override
    public void attach(UiHub hub) {
        this.hub = hub;
        hub.subscribe(UiModels.Overlay.class, this::onOverlay);
        hub.subscribe(UiModels.Scrub.class, this::onScrub);
        hub.subscribe(UiModels.Keys.class, faces -> nameLeave());
    }

    // ---------------------------------------------------------------------
    // The models
    // ---------------------------------------------------------------------

    private void onOverlay(UiModels.Overlay model) {
        if (model.owner != UiModels.Overlay.OWNER_PLAYER) {
            close();
            return;
        }
        open();
        overlay = model;
        showRows(model);
        showKeys(model);
        showScrub();
    }

    private void onScrub(UiModels.Scrub model) {
        scrub = model;
        atDrop = false;
        if (dialog != null) showScrub();
    }

    // ---------------------------------------------------------------------
    // The page's window
    // ---------------------------------------------------------------------

    private void open() {
        if (dialog != null) return;
        dialog = new AppCompatDialog(hub.activity(), R.style.ThemeOverlay_Warptempo_PlayerSurface);
        dialog.setContentView(R.layout.player_surface);
        // The screen stays on while the page stands, as it does under the
        // activity's own window (MainActivity.onCreate's flag).
        dialog.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        // BACK LEAVES, as the arrow does: a callback always enabled takes
        // every Back, so the dialog never cancels itself; the model closes it.
        dialog.getOnBackPressedDispatcher().addCallback(new OnBackPressedCallback(true) {
            @Override
            public void handleOnBackPressed() {
                leave();
            }
        });

        toolbar = dialog.findViewById(R.id.player_toolbar);
        toolbar.setNavigationOnClickListener(v -> leave());

        list = dialog.findViewById(R.id.player_list);
        layout = new LinearLayoutManager(list.getContext());
        list.setLayoutManager(layout);
        list.setAdapter(rows);
        // The top bar follows the list (PageBarLift).
        PageBarLift.follow(list);

        keysLeft = dialog.findViewById(R.id.player_keys_left);
        keysRight = dialog.findViewById(R.id.player_keys_right);
        time = dialog.findViewById(R.id.player_time);
        slider = dialog.findViewById(R.id.player_scrub);
        // The stock floating value label, worded as the time the drop seeks
        // to (the End's own rounding of the knob's value).
        slider.setLabelFormatter(value -> scrub == null
                ? "" : scrub.positionWords(Math.round(value)));
        slider.addOnSliderTouchListener(new Slider.OnSliderTouchListener() {
            // ONE BEGIN A TOUCH: Material's BaseSlider calls this at the down
            // and again at an up that follows the down with no move (1.14.0's
            // onTouchEvent), so a start while the drag stands is that second
            // call and sends nothing.
            @Override
            public void onStartTrackingTouch(@NonNull Slider s) {
                if (dragging || scrub == null) return;
                dragging = true;
                dragMoved = false;
                dragSession = scrub.session;
                UiCommands.scrubBegin(dragSession);
            }

            // THE KNOB STAYS WHERE IT WAS DROPPED UNTIL THE MODEL ANSWERS
            // (2026-11-30): after a touch that sent a Move (a drag, or a tap
            // on the track, which the library snaps the knob to) the End's
            // seek moves the position and a SCRUB model follows a tick and a
            // post later; the model in hand until then is older than the
            // drop, so nothing seats the knob from it — not this callback,
            // not an OVERLAY model's showScrub (a resume's Pause word crosses
            // at once, the sounding SCRUB section up to a beat later):
            // showScrub waits on `atDrop`, and the next SCRUB model seats the
            // knob (onScrub). A drop on the position the model already holds
            // may bring no model: the knob already stands there. A touch that
            // sent no Move seeks nothing (the Scrub door's own rule), so the
            // knob goes back on the model's place at once.
            @Override
            public void onStopTrackingTouch(@NonNull Slider s) {
                if (!dragging) return;
                dragging = false;
                UiCommands.scrubEnd(dragSession, Math.round(s.getValue()));
                if (dragMoved) atDrop = true;
                dragMoved = false;
                showScrub();
            }
        });
        slider.addOnChangeListener((s, value, fromUser) -> {
            if (fromUser && dragging) {
                dragMoved = true;
                UiCommands.scrubMove(dragSession, Math.round(value));
            }
        });

        nameLeave();
        dialog.show();
        // The page's timed notices stand above its foot row of keys and scrub.
        hub.inFront(dialog, dialog.findViewById(R.id.player_foot));
        HoverLayer.seat(dialog);
    }

    private void close() {
        if (dialog == null) return;
        dialog.dismiss();
        // THE ADAPTER OUTLIVES THE LIST: `rows` is the surface's, the list
        // the page's. RecyclerView registers its data observer on the adapter
        // at setAdapter and drops it only when the adapter is replaced (its
        // setAdapterInternal; a detach from the window keeps it), so the
        // outgoing list lets go of the adapter here, or every closed page's
        // list stays observed and alive.
        list.setAdapter(null);
        dialog = null;
        toolbar = null;
        list = null;
        layout = null;
        keysLeft = null;
        keysRight = null;
        slider = null;
        time = null;
        overlay = null;
        keys.clear();
        keyOrder = Collections.emptyList();
        rows.show(Collections.emptyList(), -1, 0);
        shownListing = 0;
        shownKind = -1;
        tappedListing = 0;
        tappedRow = -1;
        dragging = false;
        dragMoved = false;
        atDrop = false;
    }

    // THE WAY OUT: the lit opener's tap, the glyph it wears carried as every
    // key tap carries it (the native side refuses it where the opener is
    // not live, under a question).
    private void leave() {
        final UiModels.Roster roster = hub.latest(UiModels.Roster.class);
        final UiModels.Keys faces = hub.latest(UiModels.Keys.class);
        if (roster == null || faces == null) return;
        final int index = roster.indexOf(OPENER);
        if (index < 0 || index >= faces.keys.size()) return;
        UiCommands.keyTap(index, false, faces.keys.get(index).glyph);
    }

    // The arrow's name: the opener's tooltip, which reads the leave word.
    private void nameLeave() {
        if (toolbar == null) return;
        final UiModels.Roster roster = hub.latest(UiModels.Roster.class);
        final UiModels.Keys faces = hub.latest(UiModels.Keys.class);
        if (roster == null || faces == null) return;
        final int index = roster.indexOf(OPENER);
        if (index < 0 || index >= faces.keys.size()) return;
        toolbar.setNavigationContentDescription(faces.keys.get(index).tooltip);
    }

    // ---------------------------------------------------------------------
    // The list (the class comment's scroll rules)
    // ---------------------------------------------------------------------

    private void showRows(UiModels.Overlay model) {
        final int kind = model.rows.isEmpty() ? -1 : model.rows.get(0).kind;
        if (model.listing != shownListing) {
            final boolean sameKind = shownListing != 0 && kind == shownKind;
            rows.show(model.rows, model.highlight, model.listing);
            shownListing = model.listing;
            shownKind = kind;
            tappedRow = -1;
            if (!sameKind) {
                if (model.highlight >= 0) {
                    center(model.highlight);
                } else {
                    layout.scrollToPosition(0);
                }
            }
            return;
        }
        final int lit = model.highlight;
        if (lit == rows.highlight) return;
        rows.light(lit);
        final boolean tapped = tappedListing == model.listing && tappedRow == lit;
        if (!tapped) tappedRow = -1;
        if (lit >= 0 && !tapped) layout.scrollToPosition(lit);
    }

    // The lit row centered in the list, once the list has its height and a
    // row its own (every row is one height).
    private void center(int row) {
        final RecyclerView view = list;
        if (view.getHeight() > 0 && view.getChildCount() > 0) {
            layout.scrollToPositionWithOffset(row,
                    (view.getHeight() - view.getChildAt(0).getHeight()) / 2);
            return;
        }
        view.addOnLayoutChangeListener(new View.OnLayoutChangeListener() {
            @Override
            public void onLayoutChange(View v, int l, int t, int r, int b,
                                       int ol, int ot, int or, int ob) {
                if (view.getHeight() <= 0 || view.getChildCount() <= 0) return;
                view.removeOnLayoutChangeListener(this);
                if (list != view || rows.listing != shownListing) return;
                layout.scrollToPositionWithOffset(row,
                        (view.getHeight() - view.getChildAt(0).getHeight()) / 2);
            }
        });
    }

    private void tapRow(long listing, int row) {
        tappedListing = listing;
        tappedRow = row;
        UiCommands.rowTap(listing, row);
    }

    /** THE LIST'S ADAPTER: the rows of one listing and its lit row. */
    private final class PlayerSurfaceRows extends RecyclerView.Adapter<ListItemViewHolder> {
        private List<UiModels.Row> items = Collections.emptyList();
        int highlight = -1;
        long listing;

        void show(List<UiModels.Row> rows, int lit, long id) {
            items = rows;
            highlight = lit;
            listing = id;
            notifyDataSetChanged();
        }

        // A new lit row in the same listing: the two rows rebound in place
        // (a payload, so the stock animator does not cross-fade them).
        void light(int lit) {
            final int before = highlight;
            highlight = lit;
            if (before >= 0 && before < items.size()) notifyItemChanged(before, LIGHT);
            if (lit >= 0 && lit < items.size()) notifyItemChanged(lit, LIGHT);
        }

        @Override
        public int getItemCount() {
            return items.size();
        }

        @NonNull
        @Override
        public ListItemViewHolder onCreateViewHolder(@NonNull ViewGroup parent, int type) {
            final View view = LayoutInflater.from(parent.getContext())
                    .inflate(R.layout.player_surface_row, parent, false);
            HoverLayer.seat(view);
            return new ListItemViewHolder(view);
        }

        @Override
        public void onBindViewHolder(@NonNull ListItemViewHolder holder, int position) {
            holder.bind();
            final UiModels.Row row = items.get(position);
            final View item = holder.itemView;
            final ListItemCardView card = item.findViewById(R.id.player_row_card);
            final ImageView icon = item.findViewById(R.id.player_row_icon);
            final TextView name = item.findViewById(R.id.player_row_name);
            icon.setImageResource(row.kind == UiModels.Row.KIND_FOLDER
                    ? R.drawable.ic_folder : R.drawable.ic_audio_file);
            name.setText(row.name);
            card.setChecked(position == highlight);
            final boolean live = row.kind != UiModels.Row.KIND_DISABLED;
            card.setEnabled(live);
            final long id = listing;
            card.setOnClickListener(live ? v -> {
                final int at = holder.getBindingAdapterPosition();
                if (at != RecyclerView.NO_POSITION) tapRow(id, at);
            } : null);
        }
    }

    // ---------------------------------------------------------------------
    // The keys
    // ---------------------------------------------------------------------

    private void showKeys(UiModels.Overlay model) {
        final List<String> names = new ArrayList<>(model.buttons.size());
        for (UiModels.Button b : model.buttons) names.add(b.name);
        if (!names.equals(keyOrder)) layKeys(names);
        for (UiModels.Button b : model.buttons) {
            final MaterialButton key = keys.get(b.name);
            if (key == null) continue;
            key.setEnabled(b.enabled);
            if (key.isCheckable()) key.setChecked(b.lit);
            final int drawing = drawing(b);
            if (drawing != 0) {
                key.setIconResource(drawing);
            } else if (!b.word.equals(unmapped.get(b.name))) {
                unmapped.put(b.name, b.word);
                Log.w(TAG, "player key '" + b.name + "' (" + b.word
                        + ") has no drawing in the player's table");
            }
            key.setTooltipText(b.hold.isEmpty() ? b.word : b.word + "\n" + b.hold);
            if (b.hold.isEmpty()) {
                key.setOnLongClickListener(null);
                key.setLongClickable(false);
            } else {
                final String name = b.name;
                key.setOnLongClickListener(v -> {
                    act(name, true);
                    return true;
                });
            }
        }
    }

    // The keys laid out anew: one per button, the transport in the right
    // group and the rest in the left, each in the model's order.
    private void layKeys(List<String> names) {
        keysLeft.removeAllViews();
        keysRight.removeAllViews();
        keys.clear();
        final LayoutInflater inflater = LayoutInflater.from(keysLeft.getContext());
        for (String name : names) {
            final LinearLayout group = TRANSPORT.contains(name) ? keysRight : keysLeft;
            final MaterialButton key = (MaterialButton) inflater.inflate(
                    R.layout.player_surface_key, group, false);
            key.setCheckable(LAMP.equals(name));
            key.setOnClickListener(v -> act(name, false));
            group.addView(key);
            HoverLayer.seat(key);
            keys.put(name, key);
        }
        keyOrder = names;
    }

    // A key's act: the button the newest model names, under its session.
    private void act(String name, boolean held) {
        if (overlay == null) return;
        final UiModels.Button b = overlay.button(name);
        if (b == null) return;
        UiCommands.overlayAct(overlay.session, b.act, held);
    }

    // THE DRAWINGS: the Material Symbols the player's keys wear
    // (tools/icons/material_symbols.txt, "Render player"; the highlight pair
    // wears the main page's Down and Up), by the button's name, and
    // Play's by its word, the face its press runs (render_player_play_face:
    // Play, Pause, or Open Folder on a folder row). Repeat One, the row's
    // lamp, wears its toggle selector; every other key its filled face alone
    // (MainPageSurface's THE DRAWINGS states the rule).
    private static int drawing(UiModels.Button b) {
        switch (b.name) {
            case "RepeatOne":     return R.drawable.ic_repeat_one_toggle;
            case "HighlightDown": return R.drawable.ic_keyboard_arrow_down_filled;
            case "HighlightUp":   return R.drawable.ic_keyboard_arrow_up_filled;
            case "Up":            return R.drawable.ic_drive_folder_upload_filled;
            case "LoadInPlace":   return R.drawable.ic_check_filled;
            case "Delete":        return R.drawable.ic_delete_filled;
            case "Home":          return R.drawable.ic_skip_previous_filled;
            case "NextTrack":     return R.drawable.ic_skip_next_filled;
            case "PlayPause":
                switch (b.word) {
                    case "Pause":       return R.drawable.ic_pause_filled;
                    case "Open Folder": return R.drawable.ic_folder_open_filled;
                    default:            return R.drawable.ic_play_arrow_filled;
                }
            default:
                return 0;
        }
    }

    // ---------------------------------------------------------------------
    // The scrub
    // ---------------------------------------------------------------------

    // THE MODEL ONTO THE SCRUB, DOING NO WORK THAT SHOWS NOTHING: the section
    // changes at every tick of a play, so a label's text is set only where
    // its words differ from what it shows (a set text asks the window for a
    // layout, the label's width wrapping its words) and each of the slider's
    // setters runs only for a value that changed.
    private void showScrub() {
        if (slider == null) return;
        final boolean shown = scrub != null && scrub.kind == UiModels.Scrub.KIND_TIME;
        final boolean live = shown && scrub.live;
        if (slider.isEnabled() != live) slider.setEnabled(live);
        final String label = shown ? scrub.label : "";
        if (!label.contentEquals(time.getText())) time.setText(label);
        if (dragging || atDrop) return;
        // The range is the item's frames; with no item a range of one, the
        // knob at its start (the slider asks for valueTo above valueFrom).
        final float to = shown && scrub.length > 0 ? (float) scrub.length : 1f;
        final float at = shown ? Math.max(0f, Math.min((float) scrub.position, to)) : 0f;
        // The range and the value always valid together: a wider range
        // first, a narrower one after the value has come inside it.
        if (to >= slider.getValueTo()) {
            if (slider.getValueTo() != to) slider.setValueTo(to);
            if (slider.getValue() != at) slider.setValue(at);
        } else {
            if (slider.getValue() != at) slider.setValue(at);
            slider.setValueTo(to);
        }
    }
}
