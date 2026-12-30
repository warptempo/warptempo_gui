package com.warptempo.gui;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * THE SNAPSHOT'S MODELS AND THEIR DECODER (architect 2026-11-29, the port to
 * real Material 3 components): one plain immutable object per section of the
 * snapshot the native side publishes, and the one function that makes each
 * from its bytes. THE BYTE LAYOUTS ARE NOT STATED HERE: each is stated once,
 * at its writer in src/gui/ui_snapshot.cpp (write_roster, write_keys,
 * write_bar, write_overlay, write_modal, write_editor, write_notices,
 * write_scrub, write_timestamp, write_score_page), and each decoder below reads its writer field for field, in
 * order. A FIELD ADDED TO A SECTION IS ADDED AT THE END OF ITS WRITER AND OF
 * ITS DECODER IN ONE ACT (nothing compiles this file against the native
 * side). The section numbers are src/gui/ui_snapshot.h's kUiSection*, the
 * same list.
 *
 * <p>A surface never decodes: it takes these objects from the hub (UiHub,
 * whose class comment is the surfaces' contract) and reads their fields.
 * Every object is immutable and its lists unmodifiable, so a surface may keep
 * the one it was handed. A block that does not decode is a program bug and
 * fails as one (the exception's stack in logcat): both sides are this build's
 * own.
 */
final class UiModels {

    private UiModels() {
    }

    static final int SECTION_ROSTER  = 0;
    static final int SECTION_KEYS    = 1;
    static final int SECTION_BAR     = 2;
    static final int SECTION_OVERLAY = 3;
    static final int SECTION_MODAL   = 4;
    static final int SECTION_EDITOR  = 5;
    static final int SECTION_NOTICES = 6;
    static final int SECTION_SCRUB   = 7;
    static final int SECTION_TIMESTAMP = 8;
    static final int SECTION_SCORE_PAGE = 9;
    static final int SECTION_COUNT   = 10;

    /** Each section's model class, by section number. */
    private static final Class<?>[] MODEL_CLASSES = {
        Roster.class, Keys.class, Bar.class, Overlay.class, Modal.class,
        Editor.class, Notices.class, Scrub.class, Timestamp.class,
        ScorePage.class,
    };

    /** The section a model class is decoded from. */
    static int sectionOf(Class<?> model) {
        for (int s = 0; s < SECTION_COUNT; ++s) {
            if (MODEL_CLASSES[s] == model) return s;
        }
        throw new IllegalArgumentException(model + " is no snapshot model");
    }

    /** One section's bytes into its model. */
    static Object decode(int section, byte[] data) {
        final ByteBuffer b = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
        switch (section) {
            case SECTION_ROSTER:  return new Roster(b);
            case SECTION_KEYS:    return new Keys(b);
            case SECTION_BAR:     return new Bar(b);
            case SECTION_OVERLAY: return new Overlay(b);
            case SECTION_MODAL:   return new Modal(b);
            case SECTION_EDITOR:  return new Editor(b);
            case SECTION_NOTICES: return new Notices(b);
            case SECTION_SCRUB:   return new Scrub(b);
            case SECTION_TIMESTAMP: return new Timestamp(b);
            case SECTION_SCORE_PAGE: return new ScorePage(b);
            default:
                throw new IllegalArgumentException("snapshot section " + section);
        }
    }

    // THE DECODERS' THREE READERS (ui_snapshot.cpp's encoders): a byte as a
    // flag, a string as its UTF-8 bytes after their count in a u32, and that
    // string's raw bytes where a byte offset into it must be turned into a
    // Java index.
    private static boolean flag(ByteBuffer b) {
        return b.get() != 0;
    }

    private static byte[] bytes(ByteBuffer b) {
        final byte[] utf8 = new byte[b.getInt()];
        b.get(utf8);
        return utf8;
    }

    private static String string(ByteBuffer b) {
        return new String(bytes(b), StandardCharsets.UTF_8);
    }

    /**
     * SECTION 0, ROSTER (write_roster): every roster key's NAME by its index.
     * A surface finds a key by name (UiKeys.bind for a button,
     * MainPageSurface's Family.tap for a menu's row) and never writes an
     * index.
     */
    static final class Roster {
        /** The keys' names, the index a key's place: "Save", "IconRestrict". */
        final List<String> names;

        Roster(ByteBuffer b) {
            final int count = b.getInt();
            final List<String> list = new ArrayList<>(count);
            for (int i = 0; i < count; ++i) list.add(string(b));
            names = Collections.unmodifiableList(list);
        }

        /** The index of the key named `name`, -1 where the roster has none. */
        int indexOf(String name) {
            return names.indexOf(name);
        }
    }

    /** One roster key's face (SECTION 1's per-key fields). */
    static final class Key {
        /**
         * The key stands on the page now: the seat's bit, `seated`'s twin
         * (write_keys), read for the tap (live()).
         */
        final boolean present;
        /** Its press acts. */
        final boolean enabled;
        /** It is lit: a lamp, a pair's standing member, an overlay's opener. */
        final boolean lit;
        /** The glyph index it wears; a key tap carries it back. */
        final int glyph;
        /**
         * It has a hold of its own: a bound key's long click is sent held
         * (UiKeys). A menu's row reads nothing of this bit, the row that is a
         * key's hold being live by tooltipHold (MainPageSurface's THE TWO
         * MENUS).
         */
        final boolean admitsHold;
        /**
         * It repeats its tap while held (the four arrows; never with
         * admitsHold): its long click starts a run (UiKeys.Repeat).
         */
        final boolean repeats;
        /**
         * The drawing it wears now, by name: "MediaPlaybackStart". A menu's
         * row wears its own instead.
         */
        final String icon;
        /**
         * Its name as its tooltip words it now: "Play", "Stop", "Close". A
         * menu's row reads the chrome's own string instead.
         */
        final String tooltip;
        /**
         * What its hold does; empty where it has none or none that differs. A
         * menu's row that is a key's hold is live by it (MainPageSurface's
         * THE TWO MENUS: Paste State).
         */
        final String tooltipHold;
        /** It wears the one dirty dot (Save alone; write_keys says which). */
        final boolean badge;
        /**
         * It stands on its row in the view that stands (main or history):
         * the seat's bit, `present`'s twin, read for the key's place on its
         * row (MainPageSurface.onKeys).
         */
        final boolean seated;

        Key(ByteBuffer b) {
            present     = flag(b);
            enabled     = flag(b);
            lit         = flag(b);
            glyph       = b.get() & 0xFF;
            admitsHold  = flag(b);
            repeats     = flag(b);
            icon        = string(b);
            tooltip     = string(b);
            tooltipHold = string(b);
            badge       = flag(b);
            seated      = flag(b);
        }

        /** A KEY TAKES A TAP ONLY WHERE IT IS PRESENT AND ENABLED. */
        boolean live() {
            return present && enabled;
        }
    }

    /** SECTION 1, KEYS (write_keys): every roster key's face, by index. */
    static final class Keys {
        final List<Key> keys;

        Keys(ByteBuffer b) {
            final int count = b.getInt();
            final List<Key> list = new ArrayList<>(count);
            for (int i = 0; i < count; ++i) list.add(new Key(b));
            keys = Collections.unmodifiableList(list);
        }
    }

    /**
     * SECTION 2, BAR (write_bar): the page and whether the target updates.
     */
    static final class Bar {
        static final int PAGE_MAIN    = 0;
        static final int PAGE_HISTORY = 1;

        /** PAGE_MAIN or PAGE_HISTORY (the history view). */
        final int page;
        /** True while the target's preview updates in target view. */
        final boolean updating;

        Bar(ByteBuffer b) {
            page     = b.get() & 0xFF;
            updating = flag(b);
        }
    }

    /** One row of an overlay's listing. */
    static final class Row {
        static final int KIND_FOLDER   = 0;
        static final int KIND_WAV      = 1;
        static final int KIND_PLAIN    = 2;
        /** A disabled row takes no tap. */
        static final int KIND_DISABLED = 3;
        /** A slider row takes no tap: its slider alone acts. */
        static final int KIND_SLIDER   = 4;

        final int kind;
        /** The row's words (a settings page row its key's name). */
        final String name;
        /**
         * A value list's row: the value its tap commits; a settings page
         * row: its key's value as shown, on a slider row the value under
         * the handle while it is held; empty elsewhere.
         */
        final String value;
        /**
         * A settings page row of a key read at the launch: "Takes effect at
         * the next start"; empty on every other row.
         */
        final String note;
        /**
         * A slider row: its slider acts; false and the row is disabled, its
         * slider taking no touch (`value` and `stop` are then what sounds,
         * 0.0 dB). False on every other row, whose kind says it.
         */
        final boolean live;
        /**
         * A slider row: the handle is under the pen, `value` and `stop`
         * the handle's own, in force and not yet written; false from its
         * lift on, and on every other row.
         */
        final boolean held;
        /**
         * A slider row: the stop the handle stands on, an index into
         * `stops`, 0 the track's start (UiCommands.rowSlideMove's and
         * rowSlideEnd's `stop`); 0 on every other row.
         */
        final int stop;
        /**
         * A slider row: every stop's value as shown, in the slider's order
         * ("-3.0 dB" ... "0.0 dB"), the words of `value` when the handle
         * stands on it; empty on every other row.
         */
        final List<String> stops;

        Row(ByteBuffer b) {
            kind  = b.get() & 0xFF;
            name  = string(b);
            value = string(b);
            note  = string(b);
            if (kind == KIND_SLIDER) {
                live = flag(b);
                held = flag(b);
                stop = b.getInt();
                final int count = b.getInt();
                final List<String> list = new ArrayList<>(count);
                for (int i = 0; i < count; ++i) list.add(string(b));
                stops = Collections.unmodifiableList(list);
            } else {
                live  = false;
                held  = false;
                stop  = 0;
                stops = Collections.emptyList();
            }
        }

        /**
         * A SLIDER ROW'S STOP IN WORDS (the slider's floating value label):
         * the stop's shown value; empty for a stop off the list.
         */
        String stopWords(int at) {
            return at >= 0 && at < stops.size() ? stops.get(at) : "";
        }
    }

    /** One button of an overlay's row of controls. */
    static final class Button {
        /** The act's code: UiCommands.overlayAct's `act`. Opaque. */
        final int act;
        /** The act's name, unique in its overlay: "PlayPause", "Leave". */
        final String name;
        /** The button's word as it stands now: "Pause", "Save As", "Close". */
        final String word;
        /** What its hold does; empty where it has none (send no held act). */
        final String hold;
        final boolean enabled;
        final boolean lit;
        /**
         * It repeats its plain act while held (the highlight pairs, the
         * score's Prev / Next Page; its hold empty): its long click starts a
         * run (UiKeys.Repeat).
         */
        final boolean repeats;

        Button(ByteBuffer b) {
            act     = b.getInt();
            name    = string(b);
            word    = string(b);
            hold    = string(b);
            enabled = flag(b);
            lit     = flag(b);
            repeats = flag(b);
        }
    }

    /**
     * SECTION 3, OVERLAY (write_overlay): the overlay that stands, OWNER_NONE
     * with none. Its buttons' names by owner (the acts' own enumerators):
     * the render player SkipBack, PlayPause, SkipForward, RepeatOne,
     * HighlightDown, HighlightUp, Up, LoadInPlace, Delete, Share, Archive
     * (LoadInPlace in the batch lists, Share in the archive's); the score viewer
     * PrevPage, NextPage, SkipBack, PlayPause, SkipForward, SetStart, SetEnd,
     * ClearRange; the trim presets HighlightDown, HighlightUp, Save, SaveAs,
     * Rename, Delete, Render, Close; the BPM form Cancel, Render; the project
     * picker HighlightDown, HighlightUp, Rename, Delete and Leave; the
     * settings page, a value list and the add score list the one
     * button Leave (its word Cancel or Close). The owner codes are
     * write_overlay's, one list.
     */
    static final class Overlay {
        static final int OWNER_NONE           = 0;
        static final int OWNER_PLAYER         = 1;
        static final int OWNER_PROJECT_PICKER = 2;
        static final int OWNER_SETTINGS_PAGE  = 3;
        static final int OWNER_VALUE_LIST     = 4;
        static final int OWNER_TRIM_PRESETS   = 5;
        static final int OWNER_BPM_FORM       = 6;
        static final int OWNER_SCORE          = 7;
        static final int OWNER_ADD_SCORE      = 8;

        /** The render player's list (write_overlay's `place`, one list). */
        static final int PLACE_NONE    = 0;
        static final int PLACE_ROOT    = 1;
        static final int PLACE_BATCH   = 2;
        static final int PLACE_ARCHIVE = 3;

        final int owner;
        /** The overlay's session: UiCommands.overlayAct's. */
        final long session;
        /** The listing's id: UiCommands.rowTap's. New with every new listing. */
        final long listing;
        /** A question or the progress page stands in the overlay's place. */
        final boolean covered;
        /** The lit row, -1 for none. */
        final int highlight;
        /**
         * Which list the render player's listing is, PLACE_NONE under every
         * other owner: the root, a batch folder or the archive.
         */
        final int place;
        final List<Row> rows;
        final List<Button> buttons;

        Overlay(ByteBuffer b) {
            owner     = b.get() & 0xFF;
            session   = b.getLong();
            listing   = b.getLong();
            covered   = flag(b);
            highlight = b.getInt();
            place     = b.get() & 0xFF;
            final int rowCount = b.getInt();
            final List<Row> rowList = new ArrayList<>(rowCount);
            for (int i = 0; i < rowCount; ++i) rowList.add(new Row(b));
            rows = Collections.unmodifiableList(rowList);
            final int buttonCount = b.getInt();
            final List<Button> buttonList = new ArrayList<>(buttonCount);
            for (int i = 0; i < buttonCount; ++i) buttonList.add(new Button(b));
            buttons = Collections.unmodifiableList(buttonList);
        }

        /** The button named `name`, null where the row has none now. */
        Button button(String name) {
            for (Button button : buttons) {
                if (button.name.equals(name)) return button;
            }
            return null;
        }
    }

    /** One answer of a question. */
    static final class Answer {
        /** The answer's key: UiCommands.answer's `key`. KEY_CANCEL is Cancel's. */
        static final int KEY_CANCEL = 27;

        final int key;
        /** Its word, the act's own verb: "Save", "Delete", "Cancel". */
        final String word;

        Answer(ByteBuffer b) {
            key  = b.getInt();
            word = string(b);
        }
    }

    /**
     * SECTION 4, MODAL (write_modal): the question or the progress page that
     * stands, KIND_NONE with neither. A question's answers stand in their
     * table's order, the dialog's buttons left to right: two, the
     * affirmative LAST.
     */
    static final class Modal {
        static final int KIND_NONE     = 0;
        static final int KIND_QUESTION = 1;
        static final int KIND_PROGRESS = 2;

        final int kind;
        /** The page's session: UiCommands.answer's and progressCancel's. */
        final long session;
        /** A question: its one line. A progress page: its sentence. */
        final String text;
        /** A question's answers; empty otherwise. */
        final List<Answer> answers;
        /** A progress page's count, a render's entries, "3 of 11" or "1 of 1", or a copy's "12 of 48 MB"; empty otherwise. */
        final String count;
        /** A progress page's done fraction, 0 to 1: the running render's own percent, or a copy's bytes; 0 otherwise. */
        final double done;
        /** A progress page's bar is indeterminate (nothing to count: a copy with no size alone; BatchProgress::indeterminate); false otherwise. */
        final boolean indeterminate;
        /** A progress page's one button's word, "Cancel"; empty otherwise. */
        final String cancelWord;

        Modal(ByteBuffer b) {
            kind    = b.get() & 0xFF;
            session = b.getLong();
            final List<Answer> list = new ArrayList<>();
            if (kind == KIND_QUESTION) {
                text = string(b);
                final int n = b.getInt();
                for (int i = 0; i < n; ++i) list.add(new Answer(b));
                count = "";
                done  = 0.0;
                indeterminate = false;
                cancelWord = "";
            } else if (kind == KIND_PROGRESS) {
                text  = string(b);
                count = string(b);
                done  = b.getDouble();
                indeterminate = b.get() != 0;
                cancelWord = string(b);
            } else {
                text  = "";
                count = "";
                done  = 0.0;
                indeterminate = false;
                cancelWord = "";
            }
            answers = Collections.unmodifiableList(list);
        }
    }

    /**
     * SECTION 5, EDITOR (write_editor): the editor that stands. The native
     * side counts the selection in UTF-8 bytes; `anchor` and `caret` here are
     * JAVA INDICES into `text`, converted once, so a field takes them as they
     * are.
     */
    static final class Editor {
        static final int WHICH_FLAG          = 0;
        static final int WHICH_BOUND         = 1;
        static final int WHICH_SETTING_VALUE = 2;
        static final int WHICH_PRESET_NAME   = 3;
        static final int WHICH_BPM_FIELD     = 4;
        static final int WHICH_PROJECT_NAME  = 5;
        /** A project's new name, the projects page's Rename: the page stands under it. */
        static final int WHICH_PROJECT_RENAME = 6;

        /** An editor stands; every other field is its zero when false. */
        final boolean active;
        /** The editor's session: the editor commands'. */
        final long session;
        final int which;
        final String text;
        /** The selection's fixed end; equal to `caret` with none. */
        final int anchor;
        /** The caret, the selection's moving end. */
        final int caret;
        /**
         * THE TEXT REVISION: it moves when the native side's text or
         * selection has moved (a commit's text taken in, a new editor). A
         * field takes `text`, `anchor` and `caret` when this has changed
         * since it last did, and keeps its own typing otherwise.
         */
        final int revision;
        /**
         * THE TEXT'S CAP IN UTF-8 BYTES (text_editor::pending_cap): the
         * commit refuses a longer text. EditorSurface limits the field's
         * typing by it where the kind's grammar is ASCII.
         */
        final int cap;
        /**
         * THE FIELD'S LABEL (editor_label, ui_snapshot.cpp): EditorSurface
         * sets it as the text field's label, Material's floating hint.
         */
        final String label;
        /**
         * THE FIELD'S ERROR LINE (text_editor::State::refusal): the editor's
         * last refused commit's sentence, empty with none.
         */
        final String refusal;
        /** The count of those refusals in this session: a moved count is a new refusal. */
        final int refusals;

        Editor(ByteBuffer b) {
            active = flag(b);
            if (!active) {
                session = 0;
                which = WHICH_FLAG;
                text = "";
                anchor = caret = revision = 0;
                cap = 0;
                label = "";
                refusal = "";
                refusals = 0;
                return;
            }
            session = b.getLong();
            which   = b.get() & 0xFF;
            final byte[] utf8 = bytes(b);
            text    = new String(utf8, StandardCharsets.UTF_8);
            anchor  = javaIndex(utf8, b.getInt());
            caret   = javaIndex(utf8, b.getInt());
            revision    = b.getInt();
            cap         = b.getInt();
            label       = string(b);
            refusal     = string(b);
            refusals    = b.getInt();
        }

        /** A byte offset into the text's UTF-8 as a Java index into it. */
        private static int javaIndex(byte[] utf8, int byteOffset) {
            final int n = Math.max(0, Math.min(byteOffset, utf8.length));
            return new String(utf8, 0, n, StandardCharsets.UTF_8).length();
        }
    }

    /** One card. */
    static final class Card {
        /** With the notices' epoch, the card's name: UiCommands.cardDismiss's. */
        final long id;
        /** A critical card: shown in the dialog, it stands until acknowledged. */
        final boolean critical;
        final String text;

        Card(ByteBuffer b) {
            id       = b.getLong();
            critical = flag(b);
            text     = string(b);
        }
    }

    /**
     * SECTION 6, NOTICES (write_notices): every card, NEWEST FIRST. Inside
     * one epoch a later card's id is greater and a re-worded card keeps its
     * id; a new project is a new epoch, its ids from 1 again. A CARD IS NEW
     * ONLY WHERE ITS ID IS GREATER THAN EVERY ID SEEN IN ITS EPOCH: a
     * dismissal leaves older cards standing, and those were shown already.
     */
    static final class Notices {
        final long epoch;
        final List<Card> cards;

        Notices(ByteBuffer b) {
            epoch = b.getLong();
            final int count = b.getInt();
            final List<Card> list = new ArrayList<>(count);
            for (int i = 0; i < count; ++i) list.add(new Card(b));
            cards = Collections.unmodifiableList(list);
        }
    }

    /**
     * SECTION 7, SCRUB (write_scrub): the standing overlay's scrub, KIND_NONE
     * where none stands. `position` stands in [0, length]: frames from the
     * scrub's start on a time scrub (seconds are position / rate), a page's
     * index in the range on a page scrub. While the transport sounds the
     * position arrives at most once a frame beat of the canvas, and while a
     * drag holds the knob the position and the label are the knob's own
     * (the drop's), so the time beside the slider follows it.
     */
    static final class Scrub {
        static final int KIND_NONE  = 0;
        static final int KIND_TIME  = 1;
        static final int KIND_PAGES = 2;

        final int kind;
        /** The scrub's session: the scrub commands'. */
        final long session;
        /** The scrub takes a press. */
        final boolean live;
        /** The transport sounds. */
        final boolean playing;
        final long position;
        final long length;
        /** Frames per second on a time scrub, 0 on a page scrub. */
        final int rate;
        /**
         * A time scrub's time label, "01:05 / 03:12" (time_label_text's
         * words); empty on a page scrub.
         */
        final String label;
        /**
         * A page scrub's page cell, "3 / 12" (write_scrub's words); empty
         * on a time scrub.
         */
        final String pages;

        Scrub(ByteBuffer b) {
            kind     = b.get() & 0xFF;
            session  = b.getLong();
            live     = flag(b);
            playing  = flag(b);
            position = b.getLong();
            length   = b.getLong();
            rate     = b.getInt();
            label    = string(b);
            pages    = string(b);
        }

        /**
         * A POSITION OF THIS SCRUB IN THE WORDS ITS LABEL GIVES ONE (the
         * slider's floating value label, the place a held knob's drop goes
         * to): on a time scrub one side of `label`, mm:ss of whole seconds
         * floored, two minute digits, 59:59 at most, 00:00 with no rate
         * (whole_seconds_mmss, src/gui/app_state.h, the spelling's owner);
         * on a page scrub the page's number as `pages` counts it, the index
         * plus one (write_scrub's page cell).
         */
        String positionWords(long at) {
            if (kind == KIND_PAGES) return Long.toString(at + 1);
            long s = rate > 0 && at > 0 ? at / rate : 0;
            if (s > 3599) s = 3599;
            return String.format(java.util.Locale.ROOT, "%02d:%02d", s / 60, s % 60);
        }
    }

    /**
     * SECTION 8, TIMESTAMP (write_timestamp): the main page's timestamp,
     * a section of its own because its words move with every tick of a play.
     */
    static final class Timestamp {
        /** "01:23.456"; empty with no piece open. */
        final String text;

        Timestamp(ByteBuffer b) {
            text = string(b);
        }
    }

    /**
     * SECTION 9, SCORE PAGE (write_score_page): the score viewer's page to
     * show and the pages to hold ready, by their files; empty unless the
     * viewer stands with a score loaded. The native side decides which page:
     * the score page shows `shown` and decodes `ready` ahead.
     */
    static final class ScorePage {
        /** The viewer's session; 0 with none. */
        final long session;
        /** The shown page's file, a path to open; empty with none. */
        final String shown;
        /** The pages to hold ready, most likely first, `shown` not among them. */
        final List<String> ready;

        ScorePage(ByteBuffer b) {
            session = b.getLong();
            shown   = string(b);
            final int count = b.getInt();
            final List<String> list = new ArrayList<>(count);
            for (int i = 0; i < count; ++i) list.add(string(b));
            ready = Collections.unmodifiableList(list);
        }
    }
}
