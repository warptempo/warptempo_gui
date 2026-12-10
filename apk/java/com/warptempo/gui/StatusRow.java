package com.warptempo.gui;

import android.app.Activity;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.drawable.ClipDrawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.LayerDrawable;
import android.os.BatteryManager;
import android.text.format.DateFormat;
import android.view.View;
import android.widget.ImageView;
import android.widget.TextClock;
import android.widget.TextView;
import com.google.android.material.color.MaterialColors;
import java.util.Locale;

/**
 * THE STATUS ROW OF OURS (architect 2026-12-08: a status row of the app's
 * own at the screen's top, "as close to the real Samsung one as possible",
 * showing THE CLOCK, THE DATE AND THE BATTERY; "The top Bar looks good", of
 * the mock that drew the clock and the date at the left and the battery's
 * pill at the right, nothing else; the battery's one job, "I just need to
 * see if the cable is plugged in properly"). It stands where the system's
 * own status bar stands hidden (MainActivity's class comment, THE STATUS
 * BAR IS HIDDEN AND THE BOTTOM BAR SHOWS), at that bar's own height, read
 * from the platform while the bar is hidden and seated once (MainActivity
 * .seatPage; res/layout/main.xml's head, THE PAGE IS LAID WHERE THE SYSTEM
 * WOULD LAY IT), so a swiped-in status bar stands exactly over it, "without
 * laying anything over our app" (architect 2026-12-08). It shows no status
 * text, no cover art and no performance readout (architect 2026-12-08).
 * IT IS THE ONE STATUS ROW, UNDER EVERY PAGE TOO (architect 2026-12-09):
 * the system's status bar stays hidden under the full-screen pages, each
 * page's window laid below this row (PageShell's THE WINDOW), and the row
 * stands at rest while a page comes and goes, outside the main page's
 * motion (res/layout/main.xml's THE STATUS ROW STANDS OUTSIDE main_page).
 *
 * <p>NOTHING OF IT CROSSES THE CONTRACT: it is no UiSurface, reads no
 * section and sends no command; the clock is the platform's, the battery the
 * platform's sticky broadcast. MainActivity makes it once after the layout
 * is inflated and starts and stops it with the activity (start, stop).
 *
 * <p>STOCK PARTS ONLY, NO VIEW CLASS OF OURS (the planner's, 2026-12-08, his
 * glass to judge): two TextClocks, the clock and the date, and the battery's
 * pill, a LinearLayout whose background is two pill shapes of the
 * platform's own drawables (drawable/status_battery_pill.xml: the track,
 * the filled part a ClipDrawable cut at the level), holding the state's
 * glyph (an ImageView) and the level's number (a TextView).
 * - THE CLOCK is the user's own 12 / 24 hour setting, TextClock's two
 *   formats `h:mm` and `H:mm` (the real bar shows `2:18`, no AM / PM). THE
 *   DATE is the platform's best pattern for the skeleton `EEEMMMd` in the
 *   user's locale (DateFormat.getBestDateTimePattern; `Tue, Dec 8` in
 *   en-US), both its formats that one. Both tick by TextClock's own minute
 *   tick; nothing of ours runs a timer.
 * - THE BATTERY'S THREE STATES, from the sticky
 *   Intent.ACTION_BATTERY_CHANGED's stock fields alone (EXTRA_PLUGGED,
 *   EXTRA_STATUS; Samsung's private "protect" field is not read): PLUGGED
 *   AND CHARGING (BATTERY_STATUS_CHARGING), a bolt before the number;
 *   PLUGGED AND NOT CHARGING (plugged with any other status: full, or held
 *   by the tablet's battery protection), a shield with a check before the
 *   number; UNPLUGGED, no glyph, the number alone, centered. The glyphs are
 *   Material Symbols' filled `bolt` and `verified_user`
 *   (tools/icons/material_symbols.txt), each in a 10 dp box, so the
 *   shield's ink is about 6.7 dp wide and 8.25 dp tall in the 14 dp pill
 *   (the day drawing's; the night drawing's, drawable-night's, about 6.5
 *   by 8.0 dp, its ink 622 by 771 of the 960 units). THE
 *   GLYPH AND THE NUMBER STAND TOWARD THE PILL'S START, as the real one's
 *   do: the pill's paddings are 1 dp at its start and 3 dp at its end while
 *   a glyph shows, and 1 dp at both with the number alone, which then
 *   stands centered. THE PILL KEEPS ONE WIDTH ACROSS THE THREE: its minimum
 *   is the glyph's room plus the number plus the glyph's paddings, all
 *   counted whether a glyph shows or not, and never under the real pill's
 *   30 dp, so it is 30 dp with two digits and grows only for three, and
 *   pulling the cable moves nothing but the glyph and the number's
 *   centering. The level is the platform's percent
 *   (EXTRA_LEVEL over EXTRA_SCALE, as the system's bar computes it).
 * - A CHANGE IS AT ONCE: no cross-fade of ours between states (the real
 *   bar's is Samsung's own).
 *
 * <p>THE SIZES, THE WEIGHTS AND THE PLACES ARE THE TABLET'S OWN STATUS
 * BAR'S AS MEASURED (a capture of the swiped-in system bar, 2026-12-08,
 * device px at 2 px a dp: the clock's digits on rows 24..45 under a 60 px
 * bar, its ink from x 43, the date's ink from x 123, the pill x 2202..2261,
 * rows 22..49), the Android platform's own build on this tablet, level 4 of
 * the order of authority, taken by his ruling "as close to the real ... one
 * as possible" (a line of docs/engineering/stock_deviations.md). No Material
 * type role is 15: the clock and the date are 15 dp at weight 430, the
 * number 11 dp at weight 600 (the real pill's digits 16 px tall at about a
 * semibold weight, read at a 10x zoom beside ours, 2026-12-08) with
 * tabular digits (fontFeatureSettings tnum), each weight asked of the
 * system's face by android:textFontWeight. THE TWO ROADS OF THE WEIGHT:
 * the TextClocks are the platform's TextView (AppCompat's inflater swaps
 * no TextClock), whose constructor builds its typeface with the weight
 * (TextView.setTypefaceFromAttrs, Typeface.create(family, weight,
 * italic)), so their 430 is asked of the system face as it stands (the
 * clock and the date match the real bar as they render, 2026-12-08; the
 * weight the face draws for 430 is the face's nearest, not measured here).
 * THE NUMBER is a TextView the inflater makes AppCompat's, whose helper,
 * where the view names no font family, sets the text appearance's family
 * typeface over the weighted one at the end of its load
 * (AppCompatTextHelper.loadFromAttributes and updateTypefaceAndStyle,
 * AppCompat 1.7.0, read from its classes), so a weight alone drew the
 * regular face on the tablet (2026-12-08); the number therefore names the
 * family, sans-serif, the system's face, and the helper builds its
 * typeface from the family at the view's weight
 * (Typeface.create(Typeface.create("sans-serif", NORMAL), 600, false)).
 * THE SIZES ARE dp, NOT sp, BECAUSE THE SYSTEM'S
 * OWN STATUS BAR IGNORES THE FONT SCALE (measured 2026-12-08 at the font
 * scales 0.9, 1.08 and 1.3: the clock, the date and the pill pixel for
 * pixel the same, the bar 60 px tall at all three), and ours stands in its
 * place: a knowing exception to "a face's size is its role's sp". THE
 * PLACES, laid in whole or half dp (res/layout/main.xml's status row) on
 * Roboto's metrics at a 30 px em (digits 16.86 px wide, the colon 7.27 px,
 * the digit 2's left bearing 1.38 px, T's 0.73 px, the digits' height
 * 21.6 px, the line's top 31.7 px and bottom 8.1 px over and under the
 * baseline) and at a 22 px em for the number (Roboto between Medium and
 * Bold: digits 12.5 to 12.6 px wide and 15.9 px tall, 8's left bearing and
 * 0's right one about 1.05 px, ascent 20 px and descent 5 px as the paint
 * rounds them):
 * the clock 21 dp from the row's start (its ink then from x 43.4); the
 * clock and the date on ONE BASELINE 23 dp under the row's top
 * (firstBaselineToTopHeight; the digits then on rows 24.4..46); the date 11
 * dp after the clock's advance (after `2:18`, about 58 px, its ink then from
 * x 122.6); the pill 14 dp tall, 11 dp under the row's top and 21 dp from
 * its end; in it the glyph's 10 dp box centered and the number's 13 dp box
 * (the face's 20 + 5 px and a pixel) centered and set 0.5 dp down, so the
 * digits stand on rows 6.1..22 of the pill's 28 and the shield's ink on
 * rows 5.8..22.3; with `80` and a glyph, the glyph's box from 2.5 dp
 * inside the pill (the shield's ink from 4.2 dp), the digits' ink from 13
 * dp to 24.5 dp of the 30 (the real one's: the glyph's ink from about 4
 * dp, the digits from about 13 dp, ending before the pill's last fifth).
 * The content's center so stands below the row's center, as the real bar
 * pads its top.
 *
 * <p>THE TONES ARE THE THEME'S ROLES, NONE HAND-SET (the planner's,
 * 2026-12-08): the clock, the date and the pill's filled part
 * colorOnSurface, the text of the page's ground; the pill's unfilled part
 * colorOutline; the number and the glyph colorSurfaceContainerHigh, the
 * role taken for its nearness to the real bar's tone as measured (49494D
 * on the tablet, 2026-12-08; the role is 4D4D52 there,
 * docs/engineering/tablet_palette.md, and a dark neutral under Google's
 * baseline too), the planner's pick; the filled part colorError while the platform
 * says the battery is low (BatteryManager.EXTRA_BATTERY_LOW, the
 * platform's own word for low; no threshold of ours).
 *
 * <p>THE ROW PRESSES NOTHING: no click, no focus, no hover (HoverLayer
 * seats the buttons alone), no tooltip. Its content descriptions are the
 * platform's own for the TextClocks and, for the pill, the level's number
 * with a percent sign (values/status_row_strings.xml).
 *
 * <p>THE ROW REDRAWS THE WINDOW ONCE A MINUTE AND AT A BATTERY CHANGE,
 * NEVER PER FRAME: the canvas is another surface, and the main page's
 * window is otherwise still. The clock and the date, their width their
 * words', ask a layout of the window at their minute tick, as the pill
 * does where the number's width changes; the canvas's geometry is the
 * layout's and none of them moves it (res/layout/main.xml's head: the page
 * never relays the canvas).
 *
 * <p>ONE VIEW GROUP (status_row): everything of the row is its child.
 * THE ROW STANDS ALWAYS, A SWIPED-IN STATUS BAR LAID OVER IT ON THE SAME
 * PIXELS (2026-12-08; MainActivity's class comment, THE SWIPE-IN): the
 * system's bar is the platform's transient one, which comes in over the
 * page for a moment on its own translucent scrim and leaves by itself, so
 * the two read as one bar, the system's clock, date and battery on ours.
 * That is why the row is laid to the real bar's own pixels (THE SIZES, THE
 * WEIGHTS AND THE PLACES, above: his "as close to the real ... one as
 * possible"). Nothing of ours runs at the bar's coming or going.
 */
final class StatusRow {

    private final Activity activity;
    private final View battery;
    private final ImageView glyph;
    private final TextView level;
    private final GradientDrawable fill;
    private final ClipDrawable fillClip;
    private final int onSurface;
    private final int error;
    private final int minPillPx;
    private final int glyphPx;
    // The pill's start padding, and its end padding while a glyph shows
    // (the layout's; with no glyph the end takes the start's, so the number
    // alone stands centered).
    private final int padStartPx;
    private final int padEndGlyphPx;
    private boolean started;

    private final BroadcastReceiver receiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            show(intent);
        }
    };

    StatusRow(Activity activity) {
        this.activity = activity;
        final View row = activity.findViewById(R.id.status_row);
        final TextClock date = row.findViewById(R.id.status_date);
        final String pattern = DateFormat.getBestDateTimePattern(
                Locale.getDefault(), "EEEMMMd");
        date.setFormat12Hour(pattern);
        date.setFormat24Hour(pattern);

        battery = row.findViewById(R.id.status_battery);
        glyph = row.findViewById(R.id.status_battery_glyph);
        level = row.findViewById(R.id.status_battery_level);
        // The background is this view's alone; mutate() keeps the color and
        // level set below off the resource's shared state.
        final LayerDrawable pill = (LayerDrawable) battery.getBackground().mutate();
        fillClip = (ClipDrawable) pill.findDrawableByLayerId(R.id.status_battery_fill);
        fill = (GradientDrawable) fillClip.getDrawable();
        onSurface = MaterialColors.getColor(battery,
                com.google.android.material.R.attr.colorOnSurface);
        error = MaterialColors.getColor(battery,
                com.google.android.material.R.attr.colorError);
        minPillPx = battery.getMinimumWidth();
        glyphPx = glyph.getLayoutParams().width;
        padStartPx = battery.getPaddingStart();
        padEndGlyphPx = battery.getPaddingEnd();
    }

    // THE RECEIVER STANDS WHILE THE ACTIVITY IS STARTED (MainActivity's
    // onStart and onStop): the broadcast is sticky, so registering hands
    // back the last state at once and the row shows it before the window
    // does. ACTION_BATTERY_CHANGED is a protected system broadcast, so the
    // registration asks no export flag (targetSdk 34's rule asks one only
    // of a receiver for other apps' broadcasts).
    void start() {
        if (started) return;
        started = true;
        final Intent sticky = activity.registerReceiver(
                receiver, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        if (sticky != null) show(sticky);
    }

    void stop() {
        if (!started) return;
        started = false;
        activity.unregisterReceiver(receiver);
    }

    // THE BATTERY SHOWN (the class comment's three states, its width and its
    // tones), at once.
    private void show(Intent intent) {
        final int raw = intent.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
        final int scale = intent.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
        if (raw < 0 || scale <= 0) return;
        // The percent as the system's own bar computes it (SystemUI's
        // BatteryControllerImpl, AOSP, recalled and not re-read: the level
        // over the scale, truncated).
        final int percent = (int) (100f * raw / scale);
        final int plugged = intent.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0);
        final int status = intent.getIntExtra(BatteryManager.EXTRA_STATUS,
                BatteryManager.BATTERY_STATUS_UNKNOWN);
        final boolean low = intent.getBooleanExtra(
                BatteryManager.EXTRA_BATTERY_LOW, false);

        if (plugged == 0) {
            glyph.setVisibility(View.GONE);
        } else {
            glyph.setImageResource(status == BatteryManager.BATTERY_STATUS_CHARGING
                    ? R.drawable.ic_bolt_filled
                    : R.drawable.ic_verified_user_filled);
            glyph.setVisibility(View.VISIBLE);
        }
        final int padEndPx = plugged == 0 ? padStartPx : padEndGlyphPx;
        battery.setPaddingRelative(padStartPx, 0, padEndPx, 0);

        final String number = Integer.toString(percent);
        level.setText(number);
        battery.setMinimumWidth(Math.max(minPillPx,
                padStartPx + padEndGlyphPx + glyphPx
                + (int) Math.ceil(level.getPaint().measureText(number))));
        battery.setContentDescription(
                activity.getString(R.string.status_row_battery, percent));

        fill.setColor(low ? error : onSurface);
        fillClip.setLevel(Math.min(100, Math.max(0, percent)) * 100);
    }
}
