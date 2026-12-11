package com.warptempo.gui;

import android.graphics.Bitmap;
import android.graphics.ImageDecoder;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.util.Size;
import android.widget.ImageView;
import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * THE SCORE AS A PAGE (architect 2026-12-06: "I don't need GPU painting for
 * the score. I mean, it's basically a slideshow. And I'm willing to give up
 * height on it"; "it should also take the same type of header that the
 * presets and the player take"): a full-screen page over the app while the
 * OVERLAY section says the score viewer stands (Overlay.owner OWNER_SCORE),
 * taken down when it says otherwise, whoever closed the viewer. Every rule of
 * the viewer (what a key or the scrub does, which page shows, which pages are
 * likely next, what is greyed or worded) is src/gui/score_viewer.h's and
 * arrives in the models; this class shows them and sends the commands, and
 * decides nothing.
 *
 * <p>THE PAGE, A PAGE AS EVERY PAGE IS (PageShell's class comment states
 * what every page shares: its window, its top bar, Back, its foot row):
 * <ul>
 * <li>THE TOP BAR titled "Score" (values/score_surface_strings.xml). THE WAY
 *   OUT, the bar's back arrow and the system's Back alike, taps the SCORE
 *   key, the lit opener (roster "IconScore"), the one way out of an overlay
 *   with a scrub (the viewer has no leave button of its own;
 *   PageShell.tapOpener, the render player's road). The arrow's name is the
 *   opener's own tooltip, the leave word.
 * <li>THE CONTENT, THE PAGE'S PICTURE (PageShell.PICTURE, a stock ImageView
 *   under the bar): the shown page SCALED TO FIT BY THE SMALLER OF THE TWO
 *   RATIOS AND CENTERED (score_viewer.h's head), the page's own ground round
 *   it. THE BRAIN DECIDES WHICH PAGE: the SCORE PAGE section names the shown
 *   page's file and the pages to hold ready (write_score_page), the page
 *   under a held scrub's knob among the shown page's roads.
 * <li>THE FOOT ROW, the scrub's, the render player's row item for item (its
 *   one owner ScrubFoot, whose class comment states every rule of it): the
 *   viewer's buttons as keys, Set as Start, Set as End and Clear Range
 *   leading (the model's order; Clear Range's questions are the questions'
 *   surface, ModalSurface, over the page), the
 *   transport trailing (the media player's Skip Back, Play and Skip Forward,
 *   or the page road's Previous and Next Page; score_viewer.h's TWO FACES),
 *   the skips held for their 10 s, Clear Range held for the score's delete
 *   (architect 2026-12-10); THE SCRUB a time scrub over the
 *   soundtrack's range or a page scrub over the range's pages, its label the
 *   clock or the page cell.
 * </ul>
 *
 * <p>THE PICTURE'S ROAD (architect 2026-12-06, the score a page; 2026-10-26,
 * the page turn never late):
 * <ul>
 * <li>DECODED OFF THE UI THREAD BY THE PLATFORM'S OWN DECODER, ImageDecoder,
 *   one page at a time on one thread of this surface's, AT THE SIZE IT IS
 *   SHOWN: in the header's callback the page's fit size is taken (the
 *   page scaled uniformly by the smaller of the content box's two ratios,
 *   each side rounded to the nearest pixel, at least one), and
 *   where it differs from the file's size
 *   the decoder is asked for it (ImageDecoder.setTargetSize), so the view
 *   draws the bitmap one to one (layout/page_shell.xml's picture: scaleType
 *   center) and no view filter thins a staff line. A page pre-sized to the
 *   box by the extraction tool is decoded as it is. THE DECODER'S FACTS
 *   (AOSP android-15.0.0_r1, read): the gray JPEG decodes to RGBA_8888
 *   (ImageDecoder_nDecodeBitmap asks SkAndroidCodec.computeOutputColorType
 *   for kN32, which keeps gray only where gray is asked; no Bitmap.Config
 *   shows gray), 4 bytes a pixel, into a HARDWARE bitmap (the default
 *   allocator: decoded on the heap, then copied into a graphics buffer, so
 *   the draw uploads nothing); a resized decode takes the codec's own
 *   sampling down to the nearest size not under the target
 *   (SkAndroidCodec.computeSampleSize) and then a bilinear scale
 *   (hwui ImageDecoder::decode, SkFilterMode::kLinear), the file's own
 *   density none, so the drawable draws it at its pixel size
 *   (Bitmap.scaleFromDensity).
 * <li>THE PAGE ON SCREEN STAYS UNTIL THE NEXT IS READY (architect
 *   2026-10-26: "a little flash to black ... is not helpful"): a shown page
 *   not yet decoded leaves the picture that stands.
 * <li>THE MODEL'S READY LIST IS DECODED AHEAD, the shown page first, then the
 *   list in its order, into a cache that holds the listed pages alone: a
 *   page the newest model no longer lists is let go to the garbage
 *   collector (Bitmap.recycle's own advice: the normal collection frees
 *   it), and a decode that lands for a page no longer shown is kept only if
 *   still listed. AT ITS FULLEST the cache holds seven pages (the
 *   near reach, score_viewer_near_pages), with the picture still on screen
 *   an eighth, each 4 bytes a pixel of the box's fit size.
 * <li>A PAGE WHOSE DECODE FAILS shows the ground and is one log line (tag
 *   warptempo), and is not asked for again while the page stands at that
 *   box.
 * <li>THE BOX'S LINE: when the content is laid out at a size the process
 *   has not logged, one log line (tag warptempo, info), `score page box WxH`
 *   in device px, the pair the extraction tool's --fit takes
 *   (tools/score_extract.py's head), once a geometry; a change of the box
 *   lets every held page go.
 * </ul>
 *
 * <p>A QUESTION OVER THE PAGE (Clear Range's two, its press's and its hold's) is the questions' surface: it stands
 * over this page, and while it does the native side drops this page's
 * commands (Overlay.covered).
 */
final class ScoreSurface implements UiSurface {

    private static final String TAG = "warptempo";

    /** The roster key that opens the viewer and, lit, leaves it. */
    private static final String OPENER = "IconScore";

    private UiHub hub;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final ExecutorService decoder = Executors.newSingleThreadExecutor();

    // The page while it stands; null otherwise.
    private PageShell page;
    private ImageView picture;
    private ScrubFoot foot;

    // The newest SCORE PAGE model.
    private UiModels.ScorePage model;

    // THE PICTURE'S ROAD (the class comment): the content's box in device
    // px (0 until it is laid out), the pages held at that box by file, the
    // files that failed there, the bitmap on screen (null for the ground),
    // whether a decode is in flight, and the generation a decode's result
    // must still match (moved at a box change and at the close, so an older
    // result is let go). The box last logged is the process's: the line
    // stands once per geometry.
    private int boxW;
    private int boxH;
    private final Map<String, Bitmap> held = new HashMap<>();
    private final Set<String> failed = new HashSet<>();
    private Bitmap onScreen;
    private boolean decoding;
    private int generation;
    private int loggedW;
    private int loggedH;

    @Override
    public void attach(UiHub hub) {
        this.hub = hub;
        hub.subscribe(UiModels.Overlay.class, this::onOverlay);
        hub.subscribe(UiModels.Scrub.class, scrub -> {
            if (foot != null) foot.onScrub(scrub);
        });
        hub.subscribe(UiModels.Keys.class, faces -> {
            if (page != null) page.nameArrowByOpener(OPENER);
        });
        hub.subscribe(UiModels.ScorePage.class, this::onPage);
    }

    // ---------------------------------------------------------------------
    // The models
    // ---------------------------------------------------------------------

    private void onOverlay(UiModels.Overlay overlay) {
        if (overlay.owner != UiModels.Overlay.OWNER_SCORE) {
            close();
            return;
        }
        open();
        foot.showKeys(overlay);
    }

    private void onPage(UiModels.ScorePage newest) {
        model = newest;
        showPicture();
    }

    // ---------------------------------------------------------------------
    // The page's window
    // ---------------------------------------------------------------------

    private void open() {
        if (page != null) return;
        page = new PageShell(hub, R.string.score_surface_title, PageShell.PICTURE,
                R.layout.scrub_foot, () -> PageShell.tapOpener(hub, OPENER));
        picture = page.picture();
        picture.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) ->
                takeBox(r - l, b - t));
        foot = new ScrubFoot(page, "score", Set.of(), ScoreSurface::drawing,
                hub.latest(UiModels.Scrub.class));
        page.nameArrowByOpener(OPENER);
        page.show();
    }

    private void close() {
        if (page == null) return;
        page.close();
        page = null;
        picture = null;
        foot = null;
        boxW = 0;
        boxH = 0;
        letGo();
    }

    // Every held page let go and any decode in flight disowned.
    private void letGo() {
        ++generation;
        decoding = false;
        held.clear();
        failed.clear();
        onScreen = null;
    }

    // THE BOX: the content's size as laid out; a change lets every held
    // page go (each was decoded to the old box's fit) and logs the pair.
    private void takeBox(int w, int h) {
        if (w == boxW && h == boxH) return;
        boxW = w;
        boxH = h;
        final Bitmap standing = onScreen;
        letGo();
        onScreen = standing;
        if (w > 0 && h > 0 && (w != loggedW || h != loggedH)) {
            loggedW = w;
            loggedH = h;
            Log.i(TAG, "score page box " + w + "x" + h);
        }
        showPicture();
    }

    // ---------------------------------------------------------------------
    // The picture (the class comment's road)
    // ---------------------------------------------------------------------

    // The pages the newest model wants held: the shown page first, then the
    // ready list in its order.
    private List<String> wanted() {
        final List<String> files = new ArrayList<>(1 + model.ready.size());
        if (!model.shown.isEmpty()) files.add(model.shown);
        files.addAll(model.ready);
        return files;
    }

    // THE NEWEST MODEL ONTO THE PICTURE: the pages it no longer lists let
    // go, the shown page put up where it is held (the ground where it
    // failed; the standing picture otherwise, until it is ready), then the
    // next decode asked.
    private void showPicture() {
        if (page == null || model == null || boxW <= 0 || boxH <= 0) return;
        held.keySet().retainAll(wanted());
        final Bitmap shown = held.get(model.shown);
        if (shown != null) {
            put(shown);
        } else if (failed.contains(model.shown)) {
            put(null);
        }
        pump();
    }

    // A bitmap onto the picture, or the ground (null).
    private void put(Bitmap bitmap) {
        if (onScreen == bitmap) return;
        onScreen = bitmap;
        if (bitmap == null) {
            picture.setImageDrawable(null);
        } else {
            picture.setImageBitmap(bitmap);
        }
    }

    // ONE DECODE AT A TIME, the most wanted page neither held nor failed.
    private void pump() {
        if (decoding || page == null || model == null || boxW <= 0 || boxH <= 0) return;
        for (String file : wanted()) {
            if (held.containsKey(file) || failed.contains(file)) continue;
            decode(file);
            return;
        }
    }

    private void decode(String file) {
        decoding = true;
        final int gen = generation;
        final int w = boxW;
        final int h = boxH;
        decoder.execute(() -> {
            Bitmap bitmap = null;
            String why = null;
            try {
                bitmap = ImageDecoder.decodeBitmap(ImageDecoder.createSource(new File(file)),
                        (d, info, source) -> {
                            final Size size = info.getSize();
                            final double k = Math.min((double) w / size.getWidth(),
                                                      (double) h / size.getHeight());
                            final int fw = Math.max(1, (int) Math.round(size.getWidth() * k));
                            final int fh = Math.max(1, (int) Math.round(size.getHeight() * k));
                            if (fw != size.getWidth() || fh != size.getHeight()) {
                                d.setTargetSize(fw, fh);
                            }
                        });
            } catch (IOException e) {
                why = String.valueOf(e.getMessage());
            }
            final Bitmap result = bitmap;
            final String reason = why;
            ui.post(() -> decoded(gen, file, result, reason));
        });
    }

    // A decode's result, on the UI thread: let go if the page or its box
    // has gone since it was asked, held if the newest model still wants it.
    private void decoded(int gen, String file, Bitmap bitmap, String reason) {
        if (gen != generation) return;
        decoding = false;
        if (bitmap == null) {
            failed.add(file);
            Log.w(TAG, "score page " + file + " not decoded: " + reason);
        } else if (wanted().contains(file)) {
            held.put(file, bitmap);
        }
        showPicture();
    }

    // ---------------------------------------------------------------------
    // The keys' drawings
    // ---------------------------------------------------------------------

    // THE DRAWINGS: the Material Symbols the viewer's keys wear
    // (tools/icons/material_symbols.txt, "Score viewer", Clear Range's
    // `delete` among them, the render player's Delete's glyph), by the button's
    // name, and Play's by its word, the face its press runs
    // (score_viewer_play_face: Play or Pause); every key its filled face
    // alone (MainPageSurface's THE DRAWINGS states the rule).
    private static int drawing(UiModels.Button b) {
        switch (b.name) {
            case "PrevPage":    return R.drawable.ic_navigate_before_filled;
            case "NextPage":    return R.drawable.ic_navigate_next_filled;
            case "SkipBack":    return R.drawable.ic_fast_rewind_filled;
            case "SkipForward": return R.drawable.ic_fast_forward_filled;
            case "SetStart":    return R.drawable.ic_bookmark_add_filled;
            case "SetEnd":      return R.drawable.ic_bookmark_remove_filled;
            case "ClearRange":  return R.drawable.ic_delete_filled;
            case "PlayPause":
                return "Pause".equals(b.word) ? R.drawable.ic_pause_filled
                                              : R.drawable.ic_play_arrow_filled;
            default:
                return 0;
        }
    }
}
