package com.warptempo.gui;

import android.app.Activity;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.content.res.Resources;
import android.content.res.TypedArray;
import android.content.res.XmlResourceParser;
import android.graphics.Typeface;
import android.graphics.drawable.ClipDrawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.LayerDrawable;
import android.os.BatteryManager;
import android.text.format.DateFormat;
import android.util.Log;
import android.view.View;
import android.widget.ImageView;
import android.widget.TextClock;
import android.widget.TextView;
import com.google.android.material.color.MaterialColors;
import java.io.IOException;
import java.util.Locale;
import org.xmlpull.v1.XmlPullParser;
import org.xmlpull.v1.XmlPullParserException;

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
 * BAR'S: the sizes, the places and the number's weight AS MEASURED (a
 * capture of the swiped-in system bar, 2026-12-08,
 * device px at 2 px a dp: the clock's digits on rows 24..45 under a 60 px
 * bar, its ink from x 43, the date's ink from x 123, the pill x 2202..2261,
 * rows 22..49), the clock's and the date's weight READ FROM THE SYSTEM AT
 * EVERY LAUNCH (THE CLOCK'S WEIGHT, below); the Android platform's own build
 * on this tablet, level 4 of
 * the order of authority, taken by his ruling "as close to the real ... one
 * as possible" (a line of docs/engineering/stock_deviations.md). No Material
 * type role is 15: the clock and the date are 15 dp at the system bar's
 * weight, the
 * number 11 dp at weight 600 (the real pill's digits 16 px tall at about a
 * semibold weight, read at a 10x zoom beside ours, 2026-12-08) with
 * tabular digits (fontFeatureSettings tnum), its weight asked of the
 * system's face by android:textFontWeight.
 *
 * <p>THE CLOCK'S WEIGHT IS THE SYSTEM BAR'S OWN, READ AT EVERY LAUNCH
 * (architect 2026-12-11: One UI 9 draws its bar's clock and date heavier
 * than One UI 8.5, whose weight the row had kept as measured; "Match", and
 * "detect the weight and just apply the same weight so that if they ever go
 * back to non-bold, we don't have to update the app"). readClockWeight
 * reads it through a package context of com.android.systemui (visible to
 * the app with no queries element in the manifest on this tablet, read 2026-12-11;
 * where a system hides it the read fails): that package's layout
 * `status_bar`, walked to the first element whose android:id is that
 * package's id `clock`, AOSP's own name for the status bar's clock,
 * WHATEVER ITS CLASS (One UI 9.0's is Samsung's QSClockIndicatorView, one
 * view drawing the time and the date; a class is the maker's to rename, the
 * id is the platform's name), and there its android:textFontWeight, a
 * literal or a reference to an integer of that package, else its view
 * style's, else its text appearance's (its own, else its view style's), in
 * TextView's precedence; a theme attribute is not followed (the package
 * context carries no theme of the bar's) and a value outside 1..1000 is no
 * value (systemClockWeight says what is followed and what is not). ANY FAILURE GIVES THE FALLBACK, CLOCK_WEIGHT_FALLBACK, 600, One UI
 * 9.0's own as read 2026-12-11 (build X520XXSBDZK4: the element's literal
 * 600, family "sec", 15 dp). ONE LOG LINE at the launch says which,
 * "status row: the system bar's clock weight N, read" or "... not read
 * (reason), 600 stands": the line a later system's drift shows on. The
 * weight is seated on both TextClocks once, at the row's construction
 * (MainActivity.onCreate, ON THE UI THREAD: a few milliseconds of another
 * package's resource parsing, once a launch, since the activity ends its
 * process at every destroy). Only the weight follows the bar: its family
 * ("sec") is not taken, the row asks the system's face; THE TONE STAYS
 * colorOnSurface by his word ("you can just leave the color in our app's
 * color", 2026-12-11) where One UI 9's bar draws its clock white; the
 * number's 600 is the measured one and reads nothing. He runs the tablet
 * on Android 17 and later alone (2026-12-11): no arm for an older One UI.
 *
 * <p>THE TWO ROADS OF THE WEIGHT: the TextClocks are the platform's TextView
 * (AppCompat's inflater swaps no TextClock), and seatWeight gives them the
 * read weight as the platform's constructor gives a layout's
 * android:textFontWeight (TextView.setTypefaceFromAttrs:
 * setTypeface(Typeface.create(family, weight, italic))), over the typeface
 * the view's attributes built (none names a family here, so the system
 * default), so the weight is asked of the system face as it stands; the
 * weight the face draws is the face's nearest, not measured here.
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

    private static final String TAG = "warptempo";

    // THE CLOCK'S WEIGHT'S FALLBACK (the class comment's THE CLOCK'S
    // WEIGHT): One UI 9.0's own, its status bar's clock element's literal
    // android:textFontWeight as read 2026-12-11, seated wherever the read
    // fails.
    private static final int CLOCK_WEIGHT_FALLBACK = 600;

    // The package that draws the system's status bar, its layout and the
    // clock's id in it (the class comment's THE CLOCK'S WEIGHT).
    private static final String SYSTEM_UI = "com.android.systemui";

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
        final TextClock clock = row.findViewById(R.id.status_clock);
        final TextClock date = row.findViewById(R.id.status_date);
        final String pattern = DateFormat.getBestDateTimePattern(
                Locale.getDefault(), "EEEMMMd");
        date.setFormat12Hour(pattern);
        date.setFormat24Hour(pattern);
        final int weight = readClockWeight(activity);
        seatWeight(clock, weight);
        seatWeight(date, weight);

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

    // THE CLOCK'S WEIGHT, READ (the class comment's THE CLOCK'S WEIGHT): the
    // system bar's own, or CLOCK_WEIGHT_FALLBACK on any failure, with the
    // launch's one log line saying which. Never ends the launch: a
    // RuntimeException out of another package's resources is a failure to
    // read like any other.
    private static int readClockWeight(Context context) {
        String reason;
        try {
            final int weight = systemClockWeight(context);
            Log.i(TAG, "status row: the system bar's clock weight " + weight
                    + ", read");
            return weight;
        } catch (NotRead e) {
            reason = e.getMessage();
        } catch (PackageManager.NameNotFoundException e) {
            reason = "no package " + SYSTEM_UI;
        } catch (XmlPullParserException | IOException | RuntimeException e) {
            reason = e.getClass().getSimpleName() + ": " + e.getMessage();
        }
        Log.w(TAG, "status row: the system bar's clock weight not read ("
                + reason + "), " + CLOCK_WEIGHT_FALLBACK + " stands");
        return CLOCK_WEIGHT_FALLBACK;
    }

    // The walk itself: SystemUI's layout `status_bar` to its first element
    // whose android:id is SystemUI's id `clock`, whatever its class, and
    // there the weight in TextView's own precedence: the element's own
    // android:textFontWeight first, else its view style's own, else its
    // TEXT APPEARANCE's, the element's android:textAppearance else the one
    // its view style names. WHAT IS FOLLOWED: a literal integer or a
    // reference to an integer of SystemUI's, on the element, in the style or
    // in the text appearance. WHAT IS NOT: a THEME ATTRIBUTE (?attr/...) on
    // the element or in either style, since the package context carries
    // SystemUI's resources and no theme of its status bar's (createPackage
    // Context names none): such a weight is no value, a failure like any
    // other (readClockWeight), so the fallback stands and the launch's line
    // says it was not read. The read runs once, synchronously, ON THE UI
    // THREAD in MainActivity.onCreate (the constructor), WITH NO TIMEOUT OF
    // OURS: another package's resources, parsed in place.
    private static int systemClockWeight(Context context)
            throws NotRead, PackageManager.NameNotFoundException,
            XmlPullParserException, IOException {
        final Context systemUi = context.createPackageContext(SYSTEM_UI, 0);
        final Resources res = systemUi.getResources();
        final int layout = res.getIdentifier("status_bar", "layout", SYSTEM_UI);
        if (layout == 0) throw new NotRead("no layout status_bar");
        final int clockId = res.getIdentifier("clock", "id", SYSTEM_UI);
        if (clockId == 0) throw new NotRead("no id clock");
        try (XmlResourceParser parser = res.getLayout(layout)) {
            for (int event = parser.next(); event != XmlPullParser.END_DOCUMENT;
                    event = parser.next()) {
                if (event != XmlPullParser.START_TAG) continue;
                final int idAt = attributeAt(parser, android.R.attr.id);
                if (idAt < 0 || parser.getAttributeResourceValue(idAt, 0) != clockId) {
                    continue;
                }
                final int weightAt = attributeAt(parser, android.R.attr.textFontWeight);
                if (weightAt >= 0) {
                    final int ref = parser.getAttributeResourceValue(weightAt, 0);
                    return inRange(ref != 0 ? res.getInteger(ref)
                            : parser.getAttributeIntValue(weightAt, -1));
                }
                final Resources.Theme theme = systemUi.getTheme();
                final int appearanceAt =
                        attributeAt(parser, android.R.attr.textAppearance);
                int appearance = appearanceAt < 0 ? 0
                        : parser.getAttributeResourceValue(appearanceAt, 0);
                final int style = parser.getStyleAttribute();
                if (style != 0) {
                    // Ascending ids, as obtainStyledAttributes asks.
                    final TypedArray a = theme.obtainStyledAttributes(style,
                            new int[] {android.R.attr.textAppearance,
                                       android.R.attr.textFontWeight});
                    try {
                        if (a.hasValue(1)) return inRange(a.getInt(1, -1));
                        if (appearance == 0) appearance = a.getResourceId(0, 0);
                    } finally {
                        a.recycle();
                    }
                }
                if (appearance != 0) {
                    final TypedArray a = theme.obtainStyledAttributes(appearance,
                            new int[] {android.R.attr.textFontWeight});
                    try {
                        if (a.hasValue(0)) return inRange(a.getInt(0, -1));
                    } finally {
                        a.recycle();
                    }
                }
                throw new NotRead("the clock names no weight");
            }
        }
        throw new NotRead("no element with id clock");
    }

    // The index of the attribute named by its resource id, or -1: matched by
    // the platform's attribute id, not by its name's string.
    private static int attributeAt(XmlResourceParser parser, int attr) {
        for (int i = 0; i < parser.getAttributeCount(); i++) {
            if (parser.getAttributeNameResource(i) == attr) return i;
        }
        return -1;
    }

    private static int inRange(int weight) throws NotRead {
        if (weight < 1 || weight > 1000) {
            throw new NotRead("weight " + weight + " out of 1..1000");
        }
        return weight;
    }

    // A read that found no weight; its message is the log line's reason.
    private static final class NotRead extends Exception {
        NotRead(String reason) {
            super(reason);
        }
    }

    // THE WEIGHT SEATED as the platform seats a layout's
    // android:textFontWeight (the class comment's THE TWO ROADS OF THE
    // WEIGHT): Typeface.create over the typeface the view's attributes
    // built, upright, through setTypeface (which adds the system's Bold
    // text adjustment as it does for the attribute).
    private static void seatWeight(TextView view, int weight) {
        view.setTypeface(Typeface.create(view.getTypeface(), weight, false));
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
