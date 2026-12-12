package com.warptempo.gui;

import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageView;
import android.widget.TextView;
import androidx.annotation.NonNull;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;
import com.google.android.material.listitem.ListItemCardView;
import com.google.android.material.listitem.ListItemViewHolder;
import java.util.Collections;
import java.util.List;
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
 * <p>THE PAGE, A PAGE AS EVERY PAGE IS (PageShell's class comment states
 * what every page shares: its window, its top bar, Back, its foot row):
 * <ul>
 * <li>THE TOP BAR titled with the page's name, "Renders" (architect
 *   2026-11-30: titles where Material's own components carry one;
 *   values/player_surface_strings.xml). THE WAY OUT, the bar's back arrow
 *   and the system's Back alike, taps the PLAYER key, the lit opener (roster
 *   "IconListen"), the one way out of an overlay with a scrub (the player has
 *   no leave button of its own; PageShell.tapOpener). The arrow's name is the
 *   opener's own tooltip, the leave word.
 * <li>THE LIST, a stock RecyclerView of the model's rows in Material's list
 *   item (layout/player_surface_row.xml; Rows, the projects page's rows
 *   too): a folder row the folder, a render row the audio file; THE
 *   HIGHLIGHTED ROW IS THE CHECKED ITEM, none where the model lights none; a
 *   tap is RowTap.
 * <li>THE FOOT ROW, the scrub's, the score page's row item for item (its
 *   one owner ScrubFoot, whose class comment states every rule of it): the
 *   model's buttons as keys, THE TRANSPORT (Skip Back, Play, Skip Forward)
 *   THE TRAILING KEYS AND EVERYTHING ELSE THE LEAD KEYS, the scrub and its
 *   time between; held on the system's long click where the model gives a
 *   hold line (the skips' 10 s, Delete's whole folder or every folder), the
 *   highlight pair repeating while held (architect 2026-12-11); the
 *   row's TWO LAMPS Repeat One and Archive (architect 2026-12-08: the
 *   Archive lamp switches the list between this project's batch folders
 *   and the archive, the title "Renders" in both), the lead keys seven with
 *   Share in Load in Place's seat in the archive's list, as the model names
 *   them. THE SCRUB is a time scrub over the item's
 *   frames, the time beside it the model's own words (Scrub.label,
 *   `mm:ss / mm:ss`).
 * </ul>
 *
 * <p>THE LIST'S SCROLL keeps the list's three rules (folder_overlay.h's head;
 * the listings GuiRenderPlayer::rebuild_rows and its callers): A TAP ON A ROW
 * NEVER SCROLLS (architect 2026-11-21); a
 * highlight moved by anything else (the walk pair, Play, the transport, the
 * auto-advance, the car) is brought into view by the least move; A NEW
 * LISTING IN ANOTHER PLACE (a folder entered, Up to the folders, the
 * Archive lamp's switch either way) rests at its top, or centered on its lit
 * row (the folder just left, the playing item, the render just written at
 * the open its end makes), while a new listing IN THE
 * SAME PLACE (a delete, which rebuilds the list it stood in) keeps the
 * scroll where it stood. THE MODEL SAYS WHICH PLACE (Overlay.place: the
 * root, a batch folder, the archive), the rows' kinds being unable to tell
 * the archive's renders from a folder's or to say anything of an empty
 * list.
 *
 * <p>A QUESTION OVER THE PLAYER (a delete's) is the questions' surface: it
 * stands over this page, and while it does the native side drops this page's
 * commands (Overlay.covered).
 */
final class PlayerSurface implements UiSurface {

    /** The roster key that opens the player and, lit, leaves it. */
    private static final String OPENER = "IconListen";

    /** The row's two lamps, by the buttons' names: checkable keys wearing
     *  the row's lit style, their lit faces their toggles' checked drawings
     *  (MainPageSurface's THE DRAWINGS), their lit bits the model's. */
    private static final Set<String> LAMPS = Set.of("RepeatOne", "Archive");

    /** The list's payload for a row whose lit state alone moved. */
    private static final Object LIGHT = new Object();

    private UiHub hub;

    // The page while it stands; null otherwise.
    private PageShell page;
    private RecyclerView list;
    private LinearLayoutManager layout;
    private ScrubFoot foot;
    private final Rows rows = new Rows(this::tapRow);

    // The listing shown and its place (Overlay.place), for the scroll's
    // rules; the row last tapped, which its highlight must not scroll to.
    private long shownListing;
    private int shownPlace = UiModels.Overlay.PLACE_NONE;
    private long tappedListing;
    private int tappedRow = -1;

    @Override
    public void attach(UiHub hub) {
        this.hub = hub;
        hub.subscribe(UiModels.Overlay.class, this::onOverlay);
        hub.subscribe(UiModels.Scrub.class, model -> {
            if (foot != null) foot.onScrub(model);
        });
        hub.subscribe(UiModels.Keys.class, faces -> {
            if (page != null) page.nameArrowByOpener(OPENER);
        });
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
        showRows(model);
        foot.showKeys(model);
    }

    // ---------------------------------------------------------------------
    // The page's window
    // ---------------------------------------------------------------------

    private void open() {
        if (page != null) return;
        page = new PageShell(hub, R.string.player_surface_title, PageShell.LIST,
                R.layout.scrub_foot, () -> PageShell.tapOpener(hub, OPENER));

        list = page.list();
        layout = new LinearLayoutManager(list.getContext());
        list.setLayoutManager(layout);
        list.setAdapter(rows);

        foot = new ScrubFoot(page, "player", LAMPS, PlayerSurface::drawing,
                hub.latest(UiModels.Scrub.class));
        page.nameArrowByOpener(OPENER);
        page.show();
    }

    private void close() {
        if (page == null) return;
        page.close();
        // THE ADAPTER OUTLIVES THE LIST: `rows` is the surface's, the list
        // the page's. RecyclerView registers its data observer on the adapter
        // at setAdapter and drops it only when the adapter is replaced (its
        // setAdapterInternal; a detach from the window keeps it), so the
        // outgoing list lets go of the adapter here, or every closed page's
        // list stays observed and alive.
        list.setAdapter(null);
        page = null;
        list = null;
        layout = null;
        foot = null;
        rows.show(Collections.emptyList(), -1, 0);
        shownListing = 0;
        shownPlace = UiModels.Overlay.PLACE_NONE;
        tappedListing = 0;
        tappedRow = -1;
    }

    // ---------------------------------------------------------------------
    // The list (the class comment's scroll rules)
    // ---------------------------------------------------------------------

    private void showRows(UiModels.Overlay model) {
        if (model.listing != shownListing) {
            final boolean samePlace = shownListing != 0 && model.place == shownPlace;
            rows.show(model.rows, model.highlight, model.listing);
            shownListing = model.listing;
            shownPlace = model.place;
            tappedRow = -1;
            if (!samePlace) {
                if (model.highlight >= 0) {
                    rows.center(list, model.highlight);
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

    private void tapRow(long listing, int row) {
        tappedListing = listing;
        tappedRow = row;
        UiCommands.rowTap(listing, row);
    }

    /**
     * THE LIST'S ROWS, THE RENDER PLAYER'S AND THE PROJECTS PAGE'S
     * (PickerSettingsSurface; architect 2026-12-06: the project chooser a
     * page as the player's is, "that page or that layout already shows a list
     * of folders to pick from"): ONE ROW FOR A FOLDER IN BOTH PAGES. The rows
     * of one listing, each Material's list item
     * (layout/player_surface_row.xml), a folder row wearing the folder, a
     * render row the audio file, THE LIT ROW THE CHECKED ITEM (none where the
     * model lights none), a disabled row taking no tap; a row's tap is handed
     * to the page's `tap` with the listing it was shown under. The rows
     * decide nothing of the scroll: each page says when to show, light and
     * center them, on its own rules.
     */
    static final class Rows extends RecyclerView.Adapter<ListItemViewHolder> {
        /** A row's tap: the listing the row was shown under, and the row. */
        interface Tap {
            void row(long listing, int row);
        }

        private final Tap tap;
        private List<UiModels.Row> items = Collections.emptyList();
        int highlight = -1;
        long listing;

        Rows(Tap tap) {
            this.tap = tap;
        }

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

        // THE LIT ROW CENTERED in `view`, this adapter's list on a
        // LinearLayoutManager, as close to center as the listing's ends
        // allow (folder_overlay.h's head), once the list has its height and
        // a row its own (every row is one height); nothing where the list
        // has since let go of this adapter or shows another listing.
        void center(RecyclerView view, int row) {
            final LinearLayoutManager layout = (LinearLayoutManager) view.getLayoutManager();
            if (view.getHeight() > 0 && view.getChildCount() > 0) {
                layout.scrollToPositionWithOffset(row,
                        (view.getHeight() - view.getChildAt(0).getHeight()) / 2);
                return;
            }
            final long id = listing;
            view.addOnLayoutChangeListener(new View.OnLayoutChangeListener() {
                @Override
                public void onLayoutChange(View v, int l, int t, int r, int b,
                                           int ol, int ot, int or, int ob) {
                    if (view.getHeight() <= 0 || view.getChildCount() <= 0) return;
                    view.removeOnLayoutChangeListener(this);
                    if (view.getAdapter() != Rows.this || listing != id) return;
                    layout.scrollToPositionWithOffset(row,
                            (view.getHeight() - view.getChildAt(0).getHeight()) / 2);
                }
            });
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
                if (at != RecyclerView.NO_POSITION) tap.row(id, at);
            } : null);
        }
    }

    // ---------------------------------------------------------------------
    // The keys
    // ---------------------------------------------------------------------

    // THE DRAWINGS: the Material Symbols the player's keys wear
    // (tools/icons/material_symbols.txt, "Render player"; the highlight pair
    // wears the main page's Down and Up), by the button's name, and
    // Play's by its word, the face its press runs (render_player_play_face:
    // Play, Pause, or Open Folder on a folder row). The row's two lamps,
    // Repeat One and Archive (home_storage, architect 2026-12-08: "Let's use
    // home storage"), wear their toggle selectors; every other key its
    // filled face alone, Share Material's share (MainPageSurface's THE
    // DRAWINGS states the rule).
    private static int drawing(UiModels.Button b) {
        switch (b.name) {
            case "RepeatOne":     return R.drawable.ic_repeat_one_toggle;
            case "HighlightDown": return R.drawable.ic_keyboard_arrow_down_filled;
            case "HighlightUp":   return R.drawable.ic_keyboard_arrow_up_filled;
            case "Up":            return R.drawable.ic_drive_folder_upload_filled;
            case "LoadInPlace":   return R.drawable.ic_check_filled;
            case "Share":         return R.drawable.ic_share_filled;
            case "Delete":        return R.drawable.ic_delete_filled;
            case "Archive":       return R.drawable.ic_home_storage_toggle;
            case "SkipBack":      return R.drawable.ic_fast_rewind_filled;
            case "SkipForward":   return R.drawable.ic_fast_forward_filled;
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
}
