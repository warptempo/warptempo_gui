package com.warptempo.gui;

import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageView;
import android.widget.TextView;
import androidx.annotation.NonNull;
import androidx.recyclerview.widget.RecyclerView;
import com.google.android.material.listitem.ListItemCardView;
import com.google.android.material.listitem.ListItemViewHolder;
import java.util.Collections;
import java.util.List;

/**
 * THE ROWS OF THE TRIM PRESETS SHEET AND OF THE BPM FORM (PresetsBpmSurface,
 * architect 2026-11-29, the port to real Material 3 components): a
 * RecyclerView adapter of Material's expressive list items
 * (layout/presets_bpm_row.xml), the rows and the lit row exactly the OVERLAY
 * section's (UiModels.Overlay.rows and highlight). Each row wears its list's
 * one leading drawing; THE LIT ROW IS THE CHECKED CARD; a disabled row
 * (Row.KIND_DISABLED) is a disabled card, which takes no tap; A TAP ON A ROW
 * IS HANDED TO THE PAGE, which sends it with the listing it showed. The
 * words are the row's own, whole (a trim preset's name), or, where the list
 * SPLITS (the BPM form's `key=value` lines), the key on the first line and
 * the value under it, cut at the first `=`.
 *
 * <p>A LIT ROW THAT MOVES IS SCROLLED INTO VIEW by the least scroll
 * (LinearLayoutManager.scrollToPosition: none where the row is in view
 * already), so the highlight's walk pair and a list that comes back lit on a
 * named preset show the lit row; nothing else scrolls the list.
 */
final class PresetsBpmRows extends RecyclerView.Adapter<PresetsBpmRows.Holder> {

    /** The page's road for a tapped row (its index in the rows shown). */
    interface Tap {
        void onRow(int row);
    }

    // The payload of a change that moves only the lit row: the holder keeps
    // its view and sets its card's checked state, no crossfade.
    private static final Object LIT = new Object();

    private final int drawable;
    private final boolean split;
    private final Tap tap;
    private RecyclerView list;
    private List<UiModels.Row> rows = Collections.emptyList();
    private int highlight = -1;

    PresetsBpmRows(int drawable, boolean split, Tap tap) {
        this.drawable = drawable;
        this.split = split;
        this.tap = tap;
    }

    /** Show `rows` with `highlight` lit (-1 for none): the model's two. */
    void show(List<UiModels.Row> rows, int highlight) {
        final int before = this.highlight;
        this.highlight = highlight;
        if (!sameRows(this.rows, rows)) {
            this.rows = rows;
            notifyDataSetChanged();
        } else if (before != highlight) {
            if (before >= 0 && before < rows.size()) notifyItemChanged(before, LIT);
            if (highlight >= 0 && highlight < rows.size()) notifyItemChanged(highlight, LIT);
        } else {
            return;
        }
        if (list != null && highlight >= 0 && highlight < rows.size()
                && highlight != before) {
            list.scrollToPosition(highlight);
        }
    }

    private static boolean sameRows(List<UiModels.Row> a, List<UiModels.Row> b) {
        if (a.size() != b.size()) return false;
        for (int i = 0; i < a.size(); ++i) {
            final UiModels.Row x = a.get(i);
            final UiModels.Row y = b.get(i);
            if (x.kind != y.kind || !x.name.equals(y.name) || !x.value.equals(y.value)) {
                return false;
            }
        }
        return true;
    }

    @Override
    public void onAttachedToRecyclerView(@NonNull RecyclerView recyclerView) {
        list = recyclerView;
    }

    @Override
    public void onDetachedFromRecyclerView(@NonNull RecyclerView recyclerView) {
        list = null;
    }

    @Override
    public int getItemCount() {
        return rows.size();
    }

    @NonNull
    @Override
    public Holder onCreateViewHolder(@NonNull ViewGroup parent, int viewType) {
        final View view = LayoutInflater.from(parent.getContext())
                .inflate(R.layout.presets_bpm_row, parent, false);
        final Holder holder = new Holder(view);
        holder.icon.setImageResource(drawable);
        holder.card.setOnClickListener(v -> {
            final int row = holder.getBindingAdapterPosition();
            if (row != RecyclerView.NO_POSITION) tap.onRow(row);
        });
        // The barrel has no chrome road (UiKeys' class comment).
        holder.card.setOnContextClickListener(v -> true);
        return holder;
    }

    @Override
    public void onBindViewHolder(@NonNull Holder holder, int position,
                                 @NonNull List<Object> payloads) {
        if (payloads.isEmpty()) {
            onBindViewHolder(holder, position);
            return;
        }
        holder.lit(position == highlight, rows.get(position));
    }

    @Override
    public void onBindViewHolder(@NonNull Holder holder, int position) {
        final UiModels.Row row = rows.get(position);
        holder.bind(position, getItemCount());
        final int eq = split ? row.name.indexOf('=') : -1;
        if (split) {
            holder.label.setText(eq < 0 ? row.name : row.name.substring(0, eq));
            holder.supporting.setText(eq < 0 ? "" : row.name.substring(eq + 1));
            holder.supporting.setVisibility(View.VISIBLE);
        } else {
            holder.label.setText(row.name);
            holder.supporting.setVisibility(View.GONE);
        }
        holder.lit(position == highlight, row);
    }

    static final class Holder extends ListItemViewHolder {
        final ListItemCardView card;
        final ImageView icon;
        final TextView label;
        final TextView supporting;

        Holder(View view) {
            super(view);
            card = view.findViewById(R.id.presets_bpm_row_card);
            icon = view.findViewById(R.id.presets_bpm_row_icon);
            label = view.findViewById(R.id.presets_bpm_row_label);
            supporting = view.findViewById(R.id.presets_bpm_row_supporting);
        }

        // The card's checked state is set while it is enabled (a disabled
        // card does not toggle, MaterialCardView.toggle), then its enabled
        // state.
        void lit(boolean lit, UiModels.Row row) {
            card.setEnabled(true);
            card.setChecked(lit);
            card.setEnabled(row.kind != UiModels.Row.KIND_DISABLED);
        }
    }
}
