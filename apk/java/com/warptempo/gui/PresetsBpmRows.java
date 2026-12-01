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
 * THE ROWS OF THE TRIM PRESETS PAGE AND OF THE BPM FORM'S PAGE
 * (PresetsBpmSurface, architect 2026-11-29, the port to real Material 3
 * components): a RecyclerView adapter of Material's expressive list items,
 * the rows and the lit row exactly the OVERLAY section's
 * (UiModels.Overlay.rows and highlight). THE LIT ROW IS THE CHECKED CARD; a
 * disabled row (Row.KIND_DISABLED) is a disabled card, which takes no tap; A
 * TAP ON A ROW IS HANDED TO THE PAGE, which sends it with the listing it
 * showed. Two shapes, one a list:
 * <ul>
 * <li>A PRESET'S ROW ({@link #presets}; layout/presets_bpm_row.xml): one
 *   line, the row's own words whole (the preset's name), wearing the list's
 *   one leading drawing.
 * <li>A FIELD'S ROW ({@link #form}; layout/presets_bpm_form_row.xml, the
 *   settings page's two-line row, no leading drawing; architect 2026-12-01):
 *   the BPM form's `name=value` line SPLIT at the first `=`, the field's name
 *   over its value; AN EMPTY VALUE READS "Not set", androidx preference's
 *   word for a text preference holding none (values/presets_bpm_strings.xml
 *   cites it), the model's value staying empty.
 * </ul>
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

    private final int layout;
    // The leading drawing of a preset's row; 0 on a field's row, which has
    // none.
    private final int drawable;
    private final boolean split;
    private final Tap tap;
    private RecyclerView list;
    private List<UiModels.Row> rows = Collections.emptyList();
    private int highlight = -1;

    private PresetsBpmRows(int layout, int drawable, boolean split, Tap tap) {
        this.layout = layout;
        this.drawable = drawable;
        this.split = split;
        this.tap = tap;
    }

    /** The trim presets' rows, each wearing `drawable` (the class comment). */
    static PresetsBpmRows presets(int drawable, Tap tap) {
        return new PresetsBpmRows(R.layout.presets_bpm_row, drawable, false, tap);
    }

    /** The BPM form's rows, the name over the value (the class comment). */
    static PresetsBpmRows form(Tap tap) {
        return new PresetsBpmRows(R.layout.presets_bpm_form_row, 0, true, tap);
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
                .inflate(layout, parent, false);
        final Holder holder = new Holder(view);
        if (holder.icon != null) holder.icon.setImageResource(drawable);
        holder.card.setOnClickListener(v -> {
            final int row = holder.getBindingAdapterPosition();
            if (row != RecyclerView.NO_POSITION) tap.onRow(row);
        });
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
        if (split) {
            final int eq = row.name.indexOf('=');
            final String value = eq < 0 ? "" : row.name.substring(eq + 1);
            holder.label.setText(eq < 0 ? row.name : row.name.substring(0, eq));
            if (value.isEmpty()) {
                holder.supporting.setText(R.string.presets_bpm_form_not_set);
            } else {
                holder.supporting.setText(value);
            }
        } else {
            holder.label.setText(row.name);
        }
        holder.lit(position == highlight, row);
    }

    static final class Holder extends ListItemViewHolder {
        final ListItemCardView card;
        final ImageView icon;          // null on a field's row
        final TextView label;
        final TextView supporting;     // null on a preset's row

        Holder(View view) {
            super(view);
            card = view.findViewById(R.id.presets_bpm_row_card);
            HoverLayer.seat(card);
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
