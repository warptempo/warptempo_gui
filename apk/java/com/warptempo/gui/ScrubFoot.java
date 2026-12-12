package com.warptempo.gui;

import android.util.Log;
import android.view.LayoutInflater;
import android.widget.LinearLayout;
import android.widget.TextView;
import androidx.annotation.NonNull;
import com.google.android.material.button.MaterialButton;
import com.google.android.material.slider.Slider;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * THE SCRUB'S FOOT ROW, ONE OWNER FOR THE PAGES THAT HAVE ONE (architect
 * 2026-12-06: "Note also how the player has the same scrub as the score, and
 * so this would bring them both into alignment"): the render player's page
 * (PlayerSurface) and the score's (ScoreSurface), each the shell's foot band
 * (PageShell) filled by layout/scrub_foot.xml. The page hands it its lamps
 * (the player's two, Repeat One and Archive; the score's none) and its
 * drawings; every other rule of the row is stated here once, the models
 * deciding what each rule is applied to:
 * <ul>
 * <li>THE KEYS: the model's buttons in the model's order
 *   (layout/scrub_foot_key.xml), THE TRANSPORT TRAILING after the label and
 *   EVERYTHING ELSE LEADING before the slider (TRANSPORT; the player's row
 *   and the score's, architect 2026-11-10); THE LEAD KEYS TAKE THEIR ROOM
 *   FROM THE SLIDER, which is weighted to whatever the row leaves
 *   (layout/scrub_foot.xml), so a key more at the lead (the player's seven,
 *   architect 2026-12-08: "Number 3. Agree") gives the scrub 40 dp less at
 *   its left end and moves no key; each greyed and lit as the model
 *   says (the page's lamps the checkable keys, wearing the row's lit
 *   style), wearing the page's drawing for it (a button with none is one
 *   logcat line), named by its word with its hold's line under it and
 *   labeled by its word (UiKeys.name, the one owner of both), acting by
 *   OverlayAct. HELD ON THE SYSTEM'S LONG CLICK WHERE THE MODEL GIVES A HOLD
 *   LINE; A RUN OF ITS PLAIN ACT WHERE THE MODEL SAYS IT REPEATS
 *   (Button.repeats: the player's highlight pair and the score's Prev / Next
 *   Page; architect 2026-12-11, the rule at app_state.h's
 *   redesign_button_repeats), the run UiKeys.Repeat's, which owns its start,
 *   its rate and its end; a key with neither has no long-click listener and
 *   is not long-clickable, its long press left to the platform. THE ROW
 *   REBINDS ITS KEYS AT EVERY OVERLAY MODEL, and a run's own steps bring
 *   models: the run survives them, its key's Repeat bound again to the same
 *   act (UiKeys.Repeat.on keeps a run in flight), and only a new layout of
 *   the keys, whose old views leave their window, ends it. THE
 *   KEYS ARE LAID ANEW WHEN THE MODEL'S NAMES OR ITS SESSION CHANGE, each
 *   acting under the session it was laid out with (UiCommands' class
 *   comment: a command carries the session of the model its view was built
 *   from), its act code the newest model's.
 * <li>THE SCRUB, Material's Slider, IN THE SCRUB SECTION'S OWN UNITS: a time
 *   scrub continuous over its frames, a page scrub stepped by one over its
 *   pages' indices (architect 2026-10-27: "the thumb follows the pen
 *   continuously, the page under it changes in steps"); LIVE WHERE THE MODEL
 *   SAYS IT TAKES A PRESS AND IT HAS A LENGTH. Taken, carried and dropped as
 *   the Scrub door's Begin / Move / End (a tap on the track is all three: the
 *   knob jumps there, as the stock Slider takes a tap), the gesture's
 *   commands under the session of its Begin; its position follows the model
 *   while no drag holds it; its stock floating value label, shown while the
 *   knob is held, the place the drop goes to (Scrub.positionWords: the time,
 *   or the page's number). ITS ACCESSIBILITY LABEL NAMES WHAT IT SCRUBS
 *   (architect 2026-12-07, "5 agree"; Sliders, Accessibility, read: "The
 *   accessibility label for a slider is typically the same as the slider's
 *   adjacent text label"): the label beside it is a value and no name, and
 *   the model carries none, so the words are the row's own string
 *   resources (values/scrub_foot_strings.xml), the time scrub's or the page
 *   scrub's by the SCRUB model's kind, not by the page (the score viewer
 *   shows a time scrub with its soundtrack, a page scrub without). They
 *   are the slider's content description, the road the library's slider
 *   reads: BaseSlider's AccessibilityHelper.onPopulateNodeForVirtualView
 *   puts the slider's content description before the value's type and the
 *   formatter's words on the knob's node (Material Components 1.14.0,
 *   read).
 * <li>THE LABEL beside it: the time scrub's clock (Scrub.label), the page
 *   scrub's page cell (Scrub.pages), as the model spells them.
 * </ul>
 */
final class ScrubFoot {

    private static final String TAG = "warptempo";

    /**
     * THE TRANSPORT, the trailing keys (the class comment), by the buttons'
     * names: the skips and Play (the player's and the score's soundtrack),
     * and the page pair (the score's page road).
     */
    private static final Set<String> TRANSPORT =
            Set.of("SkipBack", "PlayPause", "SkipForward", "PrevPage", "NextPage");

    /** The page's drawing for a button, a drawable; 0 where it has none. */
    interface Drawings {
        int of(UiModels.Button b);
    }

    private final String pageName;
    private final Set<String> lamps;
    private final Drawings drawings;
    private final LinearLayout keysLead;
    private final LinearLayout keysTrail;
    private final Slider slider;
    private final TextView label;
    // The slider's two labels (the class comment's THE SCRUB).
    private final CharSequence timeName;
    private final CharSequence pagesName;

    // The newest OVERLAY and SCRUB models the row shows.
    private UiModels.Overlay overlay;
    private UiModels.Scrub scrub;

    // The keys by the buttons' names, the names in the order last laid out
    // and the session they were laid out with; the words already logged as
    // wanting a drawing.
    private final Map<String, MaterialButton> keys = new HashMap<>();
    private final Map<String, UiKeys.Repeat> repeats = new HashMap<>();
    private List<String> keyOrder = Collections.emptyList();
    private long keySession;
    private final Map<String, String> unmapped = new HashMap<>();

    // A scrub gesture: its session from the Begin to the End, and whether
    // it sent a Move; `atDrop` from a drop that sent one until the next
    // SCRUB model, the knob left where it was dropped (the stop callback
    // says why).
    private boolean dragging;
    private long dragSession;
    private boolean dragMoved;
    private boolean atDrop;

    /**
     * The foot of `shell` (its foot row scrub_foot.xml), named `pageName` in
     * its log lines, its checkable keys `lamps` by the buttons' names (empty
     * for none), its keys' drawings `drawings`, showing `scrub` (the newest
     * SCRUB model, null before the first) until the next.
     */
    ScrubFoot(PageShell shell, String pageName, Set<String> lamps, Drawings drawings,
              UiModels.Scrub scrub) {
        this.pageName = pageName;
        this.lamps = lamps;
        this.drawings = drawings;
        this.scrub = scrub;
        keysLead = shell.find(R.id.scrub_foot_lead);
        keysTrail = shell.find(R.id.scrub_foot_trail);
        label = shell.find(R.id.scrub_foot_label);
        slider = shell.find(R.id.scrub_foot_slider);
        timeName = slider.getResources().getText(R.string.scrub_foot_time);
        pagesName = slider.getResources().getText(R.string.scrub_foot_pages);
        slider.setLabelFormatter(value -> this.scrub == null
                ? "" : this.scrub.positionWords(Math.round(value)));
        slider.addOnSliderTouchListener(new Slider.OnSliderTouchListener() {
            // ONE BEGIN A TOUCH: Material's BaseSlider calls this at the down
            // and again at an up that follows the down with no move (1.14.0's
            // onTouchEvent), so a start while the drag stands is that second
            // call and sends nothing.
            @Override
            public void onStartTrackingTouch(@NonNull Slider s) {
                if (dragging || ScrubFoot.this.scrub == null) return;
                dragging = true;
                dragMoved = false;
                dragSession = ScrubFoot.this.scrub.session;
                UiCommands.scrubBegin(dragSession);
            }

            // THE KNOB STAYS WHERE IT WAS DROPPED UNTIL THE MODEL ANSWERS
            // (2026-11-30): after a touch that sent a Move (a drag, or a tap
            // on the track, which the library snaps the knob to) the End's
            // seek moves the position and a SCRUB model follows a tick and a
            // post later; the model in hand until then is older than the
            // drop, so nothing seats the knob from it — not this callback,
            // not an OVERLAY model's showKeys (a resume's Pause word crosses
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
        showScrub();
    }

    /** The newest OVERLAY model of the page onto the keys, then the scrub. */
    void showKeys(UiModels.Overlay model) {
        overlay = model;
        final List<String> names = new ArrayList<>(model.buttons.size());
        for (UiModels.Button b : model.buttons) names.add(b.name);
        if (!names.equals(keyOrder) || model.session != keySession) {
            layKeys(names, model.session);
        }
        for (UiModels.Button b : model.buttons) {
            final MaterialButton key = keys.get(b.name);
            if (key == null) continue;
            key.setEnabled(b.enabled);
            if (key.isCheckable()) key.setChecked(b.lit);
            final int drawing = drawings.of(b);
            if (drawing != 0) {
                key.setIconResource(drawing);
            } else if (!b.word.equals(unmapped.get(b.name))) {
                unmapped.put(b.name, b.word);
                Log.w(TAG, pageName + " key '" + b.name + "' (" + b.word
                        + ") has no drawing in the page's table");
            }
            UiKeys.name(key, b.word, b.hold);
            final UiKeys.Repeat repeat = repeats.get(b.name);
            final String name = b.name;
            final long session = keySession;
            if (!b.hold.isEmpty()) {
                repeat.off();
                key.setOnLongClickListener(v -> {
                    act(session, name, true);
                    return true;
                });
            } else if (b.repeats) {
                repeat.on(() -> act(session, name, false));
            } else {
                repeat.off();
            }
        }
        // The newest SCRUB model onto the row: it may have come before the
        // page stood (the hub hands the OVERLAY over before it).
        showScrub();
    }

    /** The newest SCRUB model onto the slider and the label. */
    void onScrub(UiModels.Scrub model) {
        scrub = model;
        atDrop = false;
        showScrub();
    }

    // The keys laid out anew: one per button, in the model's order, the
    // transport after the label and the rest before the slider.
    private void layKeys(List<String> names, long session) {
        for (UiKeys.Repeat r : repeats.values()) r.off();
        keysLead.removeAllViews();
        keysTrail.removeAllViews();
        keys.clear();
        repeats.clear();
        final LayoutInflater inflater = LayoutInflater.from(keysLead.getContext());
        for (String name : names) {
            final LinearLayout group = TRANSPORT.contains(name) ? keysTrail : keysLead;
            final MaterialButton key = (MaterialButton) inflater.inflate(
                    R.layout.scrub_foot_key, group, false);
            key.setCheckable(lamps.contains(name));
            key.setOnClickListener(v -> act(session, name, false));
            group.addView(key);
            HoverLayer.seat(key);
            keys.put(name, key);
            repeats.put(name, new UiKeys.Repeat(key));
        }
        keyOrder = names;
        keySession = session;
    }

    // A key's act: the button the newest model names, under the session the
    // key was laid out with.
    private void act(long session, String name, boolean held) {
        if (overlay == null) return;
        final UiModels.Button b = overlay.button(name);
        if (b == null) return;
        UiCommands.overlayAct(session, b.act, held);
    }

    // THE MODEL ONTO THE SCRUB, DOING NO WORK THAT SHOWS NOTHING: the section
    // changes at every tick of a play, so the label's text is set only where
    // its words differ from what it shows (a set text asks the window for a
    // layout, the label's width wrapping its words) and each of the slider's
    // setters runs only for a value that changed. THE SETTERS IN ANY ORDER:
    // the slider checks its range, step and value together only at its next
    // draw or size change (BaseSlider.validateConfigurationIfDirty, run from
    // onDraw and updateTicksCoordinates; its setters mark the configuration
    // dirty and check nothing; Material Components 1.14.0, read), which
    // comes after this returns, so a time scrub's range and a page scrub's
    // steps may replace each other in one pass.
    private void showScrub() {
        final boolean shown = scrub != null && scrub.kind != UiModels.Scrub.KIND_NONE;
        final boolean pages = shown && scrub.kind == UiModels.Scrub.KIND_PAGES;
        final boolean live = shown && scrub.live && scrub.length > 0;
        if (slider.isEnabled() != live) slider.setEnabled(live);
        if (shown) slider.setContentDescription(pages ? pagesName : timeName);
        final String words = !shown ? "" : pages ? scrub.pages : scrub.label;
        if (!words.contentEquals(label.getText())) label.setText(words);
        if (dragging || atDrop) return;
        // The range is the scrub's [0, length]; with none, or no length, a
        // range of one with the knob at its start (the slider asks for
        // valueTo above valueFrom, the layout's 0).
        final float to = shown && scrub.length > 0 ? (float) scrub.length : 1f;
        final float step = pages ? 1f : 0f;
        final float at = shown ? Math.max(0f, Math.min((float) scrub.position, to)) : 0f;
        if (slider.getValueTo() != to) slider.setValueTo(to);
        if (slider.getStepSize() != step) slider.setStepSize(step);
        if (slider.getValue() != at) slider.setValue(at);
    }
}
