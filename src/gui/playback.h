#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

// Audio playback engine. Owns ONE audio device and drives itself from that
// device's callback thread. The device half is an AAudio output stream
// (playback_aaudio.cpp, the one implementation), while the render body, the cursor predictor and
// every main-thread helper below live in playback_common.{h,cpp}. THIS
// HEADER IS THE CONTRACT; the device's proofs are at its definitions.
// The sample buffer is borrowed, not owned: the caller must keep the
// pointer passed to init() valid until shutdown() returns, and must call
// stop()+shutdown() before tearing down the source.
//
// THE DEVICE CARRIES ONE VOICE, the engine's own, AT 0 dB PLUS THE PLAYBACK
// TRIM OF THE BLUETOOTH OUTPUT IT SOUNDS THROUGH (architect 2026-12-29: one
// gain, 0.0 down to -6.0 dB, multiplied into each block the engine sounds;
// THE OUTPUT AND ITS TRIM, at GuiPlayback::OutputAsks below), clipped to
// [-1, 1] on every callback, playing or silent (playback_common.h's head).
//
// One bind API, and the domain offset travels with the buffer: init() and
// rebind_buffer() take the bound buffer's domain offset — the displayed-domain
// coordinate that buffer frame 0 represents (0 for source.wav, and the
// trim-mapped full-target-frame anchor for the target buffer) — and
// store it in the same moment as the buffer pointer, under the same
// refuse-while-playing conditions, so the pair can never be observed
// inconsistent. Every public position surface (play()'s bounds, cursor(),
// domain_begin()/domain_end()) speaks the bound buffer's displayed-domain
// coordinates; no call site hand-translates, so position reporting can never
// skew across a rebind — a reader racing a rebind sees the currently-bound
// buffer's own domain, never a cursor from one binding combined with an
// offset from another. Internal audio-callback math stays buffer-local; the
// translation happens only at this public API boundary.
//
// Thread model:
//   - Audio thread (the device's callback thread, AAudio's data callback):
//     reads and writes the cursor via relaxed
//     atomics, lowers the session word's playing bit at a natural end by a
//     generation-qualified compare-exchange (playback_common.h). No
//     allocation, no I/O, no locks.
//   - Main thread: calls init/play/stop/shutdown; takes is_playing() per tick
//     and position_at() per paint (the scanner's advance; cursor() the same
//     observation at `now` for every other reader — the design note's one
//     observation, below).
//
// PLAYBACK PLAYS THE BOUND BUFFER AT ITS OWN RATE (the source's, or the score
// soundtrack's, 2026-10-26 night, GuiBoundAudio). The read is fractional —
// the device may ask for frames at a rate the buffer is not recorded at, and
// the render body's one increment rescales for exactly that (playback_common.h)
// — but there is no SPEED factor on top of it (architect 2026-08-27, the
// architect running 1.0 everywhere in his one live project): a speed factor
// is naive sample-rate rescaling, shifting pitch along with tempo.
//
// Predictor design note
// ---------------------
// The cursor predictor is a free-running linear extrapolator anchored at
// (anchor_sample, anchor_ns) and re-anchored only at events of acceptable
// visible discontinuity, never inside the audio callback. The set of
// resync events: playhead jumps via move_playhead_to, discrete zooms via the shared
// apply_zoom_change helper, the resize zoom-out reclamp and the
// follow toggle's lit edge (the follow scroll's own placements,
// Viewport::follow_scanner, are pan frames and resync nothing) — AND THE LOOP WRAP (2026-09-17). (The C key's recenter, center_viewport_on_playhead, and
// the launch's centering, Viewport::center_off_screen_launch, share
// the discrete move's resync but meet no live session: `c` stops playback
// before it centres, and the launch centers before its play starts.) THE CONSOLE'S SEEK (architect 2026-11-20,
// GuiPlaybackLifecycle::seek_live_session_by) is a jump of the read position
// too, and it takes no resync: it is a NEW PUBLISH over the live session,
// whose launch anchor (the target, the publish instant) is the re-anchor.
// Every GUI launch still runs [start, end) once and stops at the natural end
// (architect 2026-07-30, all audition looping removed), so on those sessions
// the read position only ever advances between publishes and the predictor
// has no backward jump to miss. THE ONE LOOPING SESSION IS THE CAR'S — play_loop below, the
// head unit's play of the trim with the render player closed (architect
// 2026-09-17) — and its wrap IS a backward jump: the render body moves the
// read position back by the window's length on the audio thread, and the
// main thread learns of it through consume_loop_wrap on the run loop's tick,
// which resyncs at once. Between the wrap and that tick the predictor sits
// clamped at the mirror's end — up to one tick, accepted, the same class as
// the launch lead below — and the resync then lands the line at the loop's
// start plus the drift, the cycle stamp carrying the wrapped cursor.
//
// THE LINE IS THE RAW PREDICTOR AND IT LEADS THE SOUND (architect 2026-09-03,
// after a blind comparison at his own rig against a fully compensated build).
// play() anchors at the PUBLISH INSTANT, the position is read at the bare
// `now` — or, by the scanner's per-frame advance, at ITS FRAME'S OWN VSYNC
// TIME, a few ms before `now` and the same every frame (position_at below,
// architect 2026-11-16: the time is the frame's, not a latency figure; the
// lead is less by that constant and nothing compensates it) —
// and no latency figure of either device enters either term — so the
// painted line lights at `press + D` (the compositor's paint-to-light delay)
// while the sound starts at `press + phase + L_audio` (the audio thread's
// pickup phase, 0 to one period, then the device's output latency), and the
// two part by `L_audio − D + phase`, differently on every launch. His words
// for it: "two continuous streams that we sort of happen to pick up here and
// there — sometimes they match, sometimes they don't, and that's exactly what
// they are." NO COMPENSATION: no anchor on the audio thread's first fill, no
// output latency added at an anchor, no display lead added to the position
// read, no natural-end hold keeping the line alive until the last queued
// frame is heard; nothing in this tree reads a latency figure. The RESYNC'S
// ANCHOR (below) takes a stamp rather than the main thread's `now`, which is
// accuracy about the same raw line, not compensation. The whole ruling —
// why there is no compensated line, every correction that stands and on
// what ground, and that it is not re-proposed — is the record above
// playback_publish_play (playback_common.cpp), its one owner.
//
// THE RESYNC IS EVENT-DRIVEN, AND THE REASON IS THE TOOL'S PLAY LENGTHS
// (architect 2026-09-02; no periodic cadence). Every resync is an EVENT —
// call sites in classes: the zooms
// (apply_zoom_change, apply_strip_drag_zoom's final frame,
// apply_zoom_to_start), the discrete viewport move's shared tail
// (finish_discrete_viewport_move: the centring jump, the landings), the
// on-edge of the follow toggle, the playhead re-land (reseat_playhead), the
// resize, the touch navigation's end (end_touch_nav), a fling's end
// (end_canvas_fling), the key's camera in flight at its end (its landing at
// the frame step, at once or with no visible change; its catch by a contact,
// stop_camera_flight; its being overtaken by another camera writer,
// camera_flight_overtaken), and — the one class
// whose event is the AUDIO THREAD'S rather than the user's — THE LOOP WRAP
// (main.cpp's tick, on consume_loop_wrap; 2026-09-17). The console's seek is
// a jump with no resync call (its re-anchor is its publish's launch anchor,
// above). Grep `resync_predictor` and re-count; never inherit this number.
// EVERY RESYNC ANCHORS ON THE AUDIO THREAD'S CYCLE STAMP — (the read cursor,
// the instant that cursor's frame enters the output port) — and not on the
// main thread's `now`, which sits anywhere inside the period before that
// fill and would re-roll that whole phase into the line at every pan end or
// page turn. So a resync's step is the accumulated DRIFT alone.
// A session that is launched and left alone — the architect's own `c`,
// Space, no pan — runs the
// whole play on steady_clock against the DAC's crystal with no re-anchor at
// all. THAT IS AFFORDABLE BECAUSE THE DRIFT BETWEEN EVENTS IS BELOW THE
// FRAME GRID AT THIS TOOL'S PLAY LENGTHS: the clocks part at 10–100 ppm, so
// 0.6–6 ms per minute, and this is a spot-check instrument for segments of
// up to ~30 s (the trim/render design, the memory-vs-disk preview cutoff),
// where that is 0.6–3 ms — up to about three pixels at the tablet's working
// zoom (`c` is one working column per pixel, 46 frames or about 1.04 ms
// there), and well inside the ±10 ms band in which a
// picture/sound offset is invisible. THE BAND IS WHAT CARRIES THE RULING,
// not the pixel count: the drift is imperceptible because the ear and the
// eye do not resolve it, and a couple of pixels of line at a spot-check
// zoom is simply the same statement in the other unit. The gain from a
// cadence exists only on the multi-minute plays the tool is not for, while
// its cost is a per-play risk of exactly the "imperceptible" class plus
// machinery. The event resync is kept because it is FREE, not because a play
// without one would be wrong: its step is the drift alone and it lands in the
// same frame as the reflow that masks it (the criterion below).
//
// NO PERIODIC RE-ANCHOR, AND NOT ON PERCEPTUAL GROUNDS: a continuous
// audio-thread timestamp publish with main-thread extrapolation against the
// latest publish would step, against a `now` anchor, by the period-wide phase
// residual — a periodic high-frequency signal; against the stamp its step is
// the drift alone — about one source frame, 0.02 px at the working zoom,
// fifty re-anchors under a single pixel — so a periodic re-anchor would not
// be VISIBLE. It is not built because it is not NEEDED. (The cycle stamp
// above is that publish's DATA without its cadence: the main thread reads it
// only at the resync events, never per frame, so motion between resyncs
// stays the smooth wall-clock line.) A device-clock predictor stays set
// aside: the ±10 ms band above is the whole ruling.
//
// The masking criterion for the chosen design is single-frame: each
// resync's discontinuity — the accumulated drift since the last anchor —
// must land in the same monitor frame as the viewport reflow it is
// co-located with. Future predictor work must preserve this constraint
// or argue explicitly to overturn it. The masking criterion holds across
// all zoom levels because drift visibility scales inversely with
// viewport-event frequency, keeping per-event accumulated drift sub-pixel
// at every zoom and the snap masked by the user
// motion at the resync site.

// THE LOOP TARGET'S SENTINEL: a launch whose loop target is this plays its
// window ONCE and takes the natural end (every GUI launch — play() forwards
// it); any value >= 0 is the DOMAIN frame the render body wraps to when the
// read position reaches the window's end (play_loop below: the car's loop of
// the trim, architect 2026-09-17 — NOTHING LOOPS' second sanctioned exception
// beside the render player's own loop, which replays and advances through
// fresh launches and never sets this word). The engine keeps it in the command
// packet's third word (playback_common.h).
constexpr int64_t kPlaybackNoLoop = -1;

// THE BOUND BUFFER'S RECORD (architect 2026-10-26 night, the score's
// soundtrack: "not every source file will be 44.1k; detect it from the source
// audio" — NOTHING CONVERTS): what rebind_buffer binds, interleaved STEREO at
// its own rate in one of TWO FORMATS, exactly one pointer non-null —
//   `f32`  float32, the in-tree WAV reader's own decode: the project source
//          and the target preview at the source's rate, and a render player
//          item at its own (GuiRenderPlayer::play_wav);
//   `i16`  PCM16 held as it lies in the file, the score's soundtrack
//          (score_audio.h), at whatever rate its file carries.
// The render body reads the sample through the format and the buffer at
// `source_rate / output_rate` per output frame (playback_common.h's head), so
// a buffer of any rate plays at its own speed on the device as it was opened,
// which is never reopened for it. `domain_offset` is the domain coordinate of
// the buffer's frame 0 (the head comment). Built by its two named faces.
struct GuiBoundAudio {
    const float*   f32           = nullptr;
    const int16_t* i16           = nullptr;
    int64_t        total_frames  = 0;
    int            source_rate   = 0;
    int64_t        domain_offset = 0;

    static GuiBoundAudio float32(const float* samples, int64_t total_frames,
                                 int source_rate, int64_t domain_offset) {
        GuiBoundAudio b;
        b.f32           = samples;
        b.total_frames  = total_frames;
        b.source_rate   = source_rate;
        b.domain_offset = domain_offset;
        return b;
    }
    static GuiBoundAudio pcm16(const int16_t* samples, int64_t total_frames,
                               int source_rate) {
        GuiBoundAudio b;
        b.i16          = samples;
        b.total_frames = total_frames;
        b.source_rate  = source_rate;
        return b;
    }
};

// THE RELEASE'S OWN TWO ENDS (architect 2026-11-26; GuiPlayback::
// end_device_release): the app's return from another screen and a second
// press on the lit lamp. The third end, a play, is every reopen's own and
// takes no word here.
enum class GuiDeviceReleaseEnd { Return, SecondPress };

// WHAT THE PLATFORM SAYS OF ONE AUDIO OUTPUT (architect 2026-12-29; its one
// maker GuiPlatform::audio_output, its one reader the stream's open): whether
// the platform lists an output of that id at all, whether its type is one of
// Android's Bluetooth output types (AudioOutputs.java owns that table), the
// type by name, and its address EXACTLY AS HANDED OVER — masked for an app
// with no Bluetooth permission, which this one is, and empty for an output
// that has none (the tablet's own speaker).
struct GuiAudioOutput {
    bool        listed    = false;
    bool        bluetooth = false;
    std::string type      = {};
    std::string address   = {};
};

// A PLAY POSITION IN BOTH FORMS, of one observation (GuiPlayback::
// position_at, where the contract is): the integer domain cursor and the
// pre-truncation double it is the floor of.
struct GuiPlaybackPosition {
    int64_t cursor  = 0;
    double  precise = 0.0;
};

class GuiPlayback {
public:
    GuiPlayback();
    ~GuiPlayback();

    GuiPlayback(const GuiPlayback&)            = delete;
    GuiPlayback& operator=(const GuiPlayback&) = delete;

    // Bring up the audio device at the given source sample rate and channel
    // count and bind it to `samples` / `total_frames`, whose frame 0
    // represents displayed-domain coordinate `domain_offset` (see the head
    // comment). Returns true on success. On failure, logs to stderr and
    // leaves the object in an un-initialised state where play() is a silent
    // no-op. WITH RELEASE SEATED LIT (release_device below, called before
    // this init) a success binds the source and opens NO stream: the engine
    // comes up released, `device_ready` with the latch up, and the stream
    // opens at the first of the release's three ends (architect 2026-11-26).
    bool init(int sample_rate, int channels, const float* samples,
              int64_t total_frames, int64_t domain_offset);

    // Begin playback at `start_sample`, stopping when the cursor reaches or
    // passes `end_sample` (exclusive). PLAYS THE WINDOW ONCE AND STOPS — no
    // GUI launch loops (architect 2026-07-30), so reaching the end is always
    // the natural-end teardown; this face forwards kPlaybackNoLoop and the
    // looping face is play_loop below.
    // Both are DOMAIN coordinates of the bound buffer; the domain offset
    // is subtracted here, before the internal buffer-local clamps and
    // early-return checks. Safe to call while already playing, and safe
    // against the previous run's own natural end: the publish writes the
    // window as a COMMAND PACKET tagged with a new generation of the session
    // word, a fill consumes only the packet of the generation its gate
    // acquired and renders against its own private copy of that window, and
    // the old run's terminal is a compare-exchange expecting exactly the word
    // its callback's gate acquired, which this publish changes — so a fill in
    // flight when the publish lands finishes its block of the old run under
    // the old run's window, its terminal fails, and the next callback
    // acquires this publication and seats it (playback_common.h, the session
    // word and the packet). No teardown happens here: the callback keeps
    // running and the new packet simply supersedes the old run's.
    void play(int64_t start_sample, int64_t end_sample);

    // THE LOOPING LAUNCH (architect 2026-09-17, the car's play of the trim
    // with the render player closed — NOTHING LOOPS' second sanctioned
    // exception, beside the render player's own loop): plays [start_sample,
    // end_sample) and then WRAPS TO `loop_begin` FOREVER, until stop() or a
    // newer publish supersedes it. Every clause of play()'s contract holds —
    // the same packet, the same generation, the same supersession — with one
    // more word in the packet, the wrap target; the wrap itself is
    // SAMPLE-ACCURATE ON THE AUDIO THREAD (the render body subtracts the
    // window's length from the fractional read position and goes on filling
    // the same block, so no sample is dropped or doubled and the increment's
    // phase carries across the seam). All three are DOMAIN coordinates.
    // REFUSED, with nothing written, where the loop would hold fewer than two
    // frames or `start_sample` lies outside [loop_begin, end_sample) — the
    // caller forms the window right and the publish is the belt. TWO
    // CALLERS, both GuiPlaybackLifecycle's: the car's play of the trim
    // (car_toggle_playback, from the loop's begin) and THE CONSOLE'S SEEK
    // over a live loop (seek_live_session_by, architect 2026-11-20: the same
    // window and target, a new start inside them — so the sought loop is the
    // loop still; the predictor's floor is that start until a resync anchors
    // on the session's wrapped stamp, the loop target from then on). The wrap is a
    // RESYNC EVENT to the main thread, through consume_loop_wrap below; a
    // seek is not a wrap and moves no count.
    void play_loop(int64_t start_sample, int64_t end_sample,
                   int64_t loop_begin);

    // HAS THE LOOP WRAPPED SINCE THE LAST CALL — main thread only, ONE
    // CALLER: the run loop's tick (main.cpp's ma_playing branch), which
    // answers a true with resync_predictor and full waveform damage
    // (the rare-discrete-event shape). A COUNT DIFFERENCE
    // against a main-thread-private mirror of the audio thread's wrap
    // counter, so a wrap per tick and ten per tick answer alike, and the
    // mirror catches up whole at each call. A true is answered only once the
    // wrapping fill's cycle stamp is published (the count is stored after
    // it, 2026-11-20), so the resync that follows anchors on a wrapped
    // cursor. ALWAYS FALSE ON A ONCE-THROUGH SESSION: every once-through
    // window is published from rest or over a live once-through session (a
    // live reseek), never over a loop, and a publish from rest levels the
    // mirror with the counter after the old session's last fill has landed
    // (playback_publish_play, 2026-11-20), so no wrap of a previous loop
    // reaches it — and its own window never wraps.
    bool consume_loop_wrap();

    // Stop playback and return only once no audio callback is inside the
    // bound buffer: the session word's playing bit is lowered, and the wait
    // runs only while our own data callback is inside — made only of our
    // own callbacks' runtimes, ordinarily one or none (a callback entering
    // after the lowering can add its own) — never for the device to call
    // again: no future callback is needed to end THE FENCE, so a device that
    // stops calling, a dead stream or none (released, release_device below)
    // cannot hold it (the proof at playback_aaudio.cpp's GuiPlayback::stop(),
    // architect 2026-11-26). The claim is the fence's alone: after it the
    // session's underrun count is read off the stream handle, a device call
    // that can wait in a stall on the Legacy path (the proof's (c)). Once
    // it returns no callback is in the render arm until the next publish,
    // and everything a fill did is ordered before what the caller does next
    // (and a fill that was in flight at the lowering can commit no terminal:
    // its exchange expects the word its gate acquired, which the lowering
    // changed). THE DEVICE IS NOT STOPPED HERE: the stream keeps running
    // between plays, the project voice writing silence through it. Safe to
    // call when not playing;
    // it still fences. Main thread only. The cursor retains its last value,
    // which is what the predictor's last observation rests on, so a
    // main-thread read after the stop still answers where playback stopped —
    // through cursor(), never off the atomic itself.
    void stop();

    // Re-anchor the free-running cursor predictor on the audio thread's cycle
    // stamp: the read cursor at the instant its frame enters the output port
    // (the design note). Call from the main thread at events where a small
    // visible discontinuity is acceptable (jumps, viewport reflows) so the
    // predictor remains a smooth linear function of wall-clock between
    // resyncs; the step is the drift since the last anchor. Safe to call when
    // not playing — the next play() will overwrite the anchor — and a no-op on
    // a session whose first fill has not run (the stamp still carries the
    // previous session's generation, and the launch anchor is already right).
    // On a loop whose stamp stands below the predictor's floor (the
    // session's read wrapped below its published start) it first lowers the
    // floor to the loop target (playback_resync_predictor, 2026-11-20).
    void resync_predictor();

    // THE OUTPUT AND ITS TRIM (architect 2026-12-29: "So this is a per
    // device key. I'm only interested in Bluetooth devices") — the rule's one
    // statement. EVERY OPEN OF THE STREAM ASKS, on the main thread that
    // opens it, WHAT OUTPUT IT OPENED ONTO: the granted stream's own device
    // id (AAudioStream_getDeviceId), handed to `output`, answers its type
    // and address. A BLUETOOTH OUTPUT WHOSE ADDRESS GIVES A KEY
    // (playback_output_key_of_address, device_config.h) IS A TRIMMED ONE:
    // its key is kept for the stream's life (output_key below) and `trim`
    // answers its trim in whole tenths of a dB, seated before the stream is
    // started. EVERY OTHER OUTPUT — the tablet's speaker, a wired one, a
    // Bluetooth one whose address gives no key — SOUNDS AT 0.0 dB.
    // THE GAIN IS RIGHT FROM THE FIRST BLOCK OF THE FIRST PLAY ON A NEW
    // OUTPUT, on two legs. THIS CODE'S: there is ONE OPEN — init's, the
    // dead-stream reopen's at a press, RELEASE's three ends', all the same
    // open_stream — and it seats the key and the gain between the open and
    // the start, with no callback alive to have rendered under the old ones.
    // THE PLATFORM'S CONTRACT: a new output is a new stream. AAudio
    // disconnects a stream whose device is no longer the one it was opened
    // onto, and the error callback's latch (playback_aaudio.cpp) is how this
    // code learns it; nothing here asks a running stream where it stands. On
    // this tablet the car's connect was recorded as that disconnect
    // (car_transport.h, the table's Play arm). WHERE THE CONTRACT WOULD NOT
    // HOLD, a stream carried to another output with no error, the key and
    // the gain stay the opened output's until the next open; every open's
    // log line says which output that is (seat_output). The two asks are
    // seated once, by gui_main
    // before any engine exists (the platform's errand and the live device
    // config), and are the process's, as the gain is; unseated, no output is
    // known and nothing is trimmed.
    struct OutputAsks {
        std::function<GuiAudioOutput(int32_t device_id)> output;
        std::function<int(std::string_view key)>         trim;
    };
    static void set_output_asks(OutputAsks asks);

    // THE KEY OF THE TRIMMED OUTPUT THE STREAM STANDS ON (the rule above),
    // four hex digits, or EMPTY where there is none: no stream standing, a
    // dead one (the latch, a drop's and RELEASE's alike), an output that is
    // no Bluetooth one, or one whose address gives no key. IT IS THE KEY
    // READ AT THE OPEN: between a route change and the error callback's
    // latch it still answers the old output's, so a slider lifted in that
    // interval writes the entry of the output whose handle was dragged,
    // which is the right entry. Main thread only;
    // a pure read. Its readers: the sounding trim
    // (sounding_playback_trim_tenths, settings_editor.h) and the settings
    // page's slider row, at its build and as it follows the output
    // (GuiInputHandler::build_settings_page_rows, follow_trim_output).
    std::string output_key() const;

    // A DROPPED STREAM BROUGHT BACK FOR THE SETTINGS PAGE'S OPEN (architect
    // 2026-12-29: the page's slider row is the connected output's, so a
    // route changed since the last play is met at the page's open): where a
    // stream was opened once and is now dead, or absent after a refused
    // reopen, it is reopened and started by the launch
    // press's own body, nothing published, silence running; a stream that
    // stands is left alone, AND A RELEASED ONE STAYS CLOSED (the page's open
    // is none of the release's three ends). WHERE THE DEVICE NEVER CAME UP
    // (init's own open refused) IT REOPENS NOTHING, as no press does (the
    // never-came-up half of device_unavailable below), and the row stays
    // greyed. THE PAGE'S OPEN IS A PRESS,
    // which is what lets it reopen a drop at all (ensure_device_available_
    // for_play's rule); its one caller, GuiInputHandler::open_settings_page,
    // and no tick. A refused reopen leaves the ordinary dead state, said by
    // no card: nothing was asked to sound, and the greyed row is the answer.
    // Main thread only.
    void    reopen_dropped_stream();

    // THE PLAYBACK TRIM'S SEAT WHILE A STREAM STANDS (architect 2026-12-29:
    // "applies live while playing; renders and the engine are untouched"):
    // the sounding trim in whole tenths of a dB, 0 or under
    // (device_config.h), handed to the audio thread as one gain that every
    // block the engine sounds is multiplied by, the change ramped across one
    // block (playback_common.h's playback_set_trim and playback_trim_block,
    // the contract's two halves). STATIC: THE GAIN IS THE PROCESS'S AND
    // OUTLIVES EVERY ENGINE, each project having its own. Its one caller is
    // the tick's comparator at every pass (main.cpp's
    // refresh_playback_trim), which a value already seated costs one
    // compare; the open seats the opened output's own (above). Main thread
    // only.
    static void set_trim(int tenths);

    // Snapshot accessors. Safe from the main thread. During a graph
    // suspension, cursor() holds at the last audio position rather than
    // extrapolating, and after a natural end or any stop it answers the read
    // cursor at rest. cursor() reports the DOMAIN position: the internal
    // buffer-local cursor plus the bound buffer's domain offset. IT IS THE
    // ONE POSITION LINE — painting and resting reads take the same raw line
    // (architect 2026-09-03), this face at
    // `now`, the scanner's advance at its frame's time (position_at below).
    bool    is_playing() const;
    int64_t cursor()     const;

    // THERE IS NO DEVICE TO PLAY ON (2026-08-28, the render player's rule):
    // true whenever this engine cannot produce sound, WHICHEVER WAY it cannot
    // — the device that went away under a live stream (the AAudio disconnect
    // latch, a headphone pulled or a Bluetooth route dropped, and the reopen
    // that was refused after it; RELEASE's closed stream reads as that
    // latch, release_device below) AND the device that never came up at all (an
    // init that failed — no AAudio stream — after which
    // play() is the documented silent no-op). The two are ONE ANSWER because
    // they are one fact to every consumer: nothing will sound.
    // IT IS NOT A NATURAL END, and that is what it exists to separate: a
    // silent engine leaves the session word's playing bit down exactly as a
    // window that reached its end does, and a consumer reading is_playing()
    // alone would take the
    // one for the other — the render player's tick forks on this BEFORE its
    // natural-end test and PAUSES instead of advancing (GuiRenderPlayer::tick),
    // where otherwise it would walk a folder at tick rate with nothing to play
    // it on. Main thread only, like is_playing(). THIS IS THE READ AND
    // NOTHING ELSE: it reopens nothing, so a dead stream stays dead
    // to it until a LAUNCH PRESS reopens through
    // ensure_device_available_for_play below (or the render player's own play
    // road reaches play(), which reopens at its head, or the settings page's
    // open does, reopen_dropped_stream): a dead stream waits for
    // a press, the car's Play among them. THREE TICK READERS: the
    // render player's (a
    // dead stream mid-play must PAUSE, not advance), the A/B audition's,
    // GuiAbAudition::fire_if_due, which ends the whole act
    // through the one stop body and cards
    // kPlaybackDeviceUnavailableCard, and the score viewer's
    // (GuiScoreViewer::tick, Live transport), which pauses the held cursor
    // and cards the same sentence for a dropped soundtrack. THE OTHERS: the
    // two players' read of their own launch's refusal right after play()
    // (GuiRenderPlayer::rest_if_launch_refused,
    // GuiScoreViewer::play_live_from), output_key and reopen_dropped_stream
    // above, and the Play key's log line (n2_play_key_dispatch,
    // input_pointer.cpp). A launch press's GATE does
    // not read it: the press reopens, and its answer after the reopen tests
    // the latch and the stream directly (ensure_device_started,
    // playback_aaudio.cpp). A tap or a hold of Play does read it once, for
    // that log line, before it dispatches the chord.
    // The launch FACES do not read it — they read device_absent below, the
    // never-came-up half alone, because the press reopens what this latches.
    bool    device_unavailable() const;

    // WHAT A FACE READS (architect 2026-09-02, the truthful-buttons rule over
    // the reopen at the press): THE NEVER-CAME-UP HALF ALONE. The press
    // reopens a dead stream, so only a device that never came up greys a
    // launch button — a face that read the latch would grey Play on the
    // tablet after every route drop while Space, the same act, reopened and
    // played (the twin rule: a button greys only when every admitted variant
    // would change nothing): `!impl_ || !impl_->device_ready` — the
    // `stream_dead` latch and
    // the null stream are NOT terms, being exactly what the press reopens.
    // FIVE READERS: the two PLAY-face predicates
    // space_launch_would_play and ab_audition_preflight_ok, the render
    // player's modal
    // Play/Pause face, whose arm in render_player_button_enabled takes this
    // as its LEADING term (the player's own road reaches play(), which
    // reopens, so the latch is exactly what a press repairs there too), and
    // the score viewer's Play face, the PlayPause arm of
    // score_viewer_button_enabled (score_viewer.h), which greys the key when
    // the soundtrack is not ready or this answers true, and the RELEASE
    // key's enabled arm in redesign_button_enabled (app_state.h), which
    // greys it when this answers true: no stream to release and no end
    // could reopen one (architect 2026-11-26).
    // Main thread only; a pure read.
    bool    device_absent() const;

    // THE REOPEN AT THE PRESS (architect 2026-09-02). Asked at a LAUNCH press
    // by the three launch gates — toggle_playback's target pre-sum gate,
    // GuiAbAudition::start's preflight and the launch body's belt
    // (playback_lifecycle.cpp, ab_audition.cpp) — which card
    // kPlaybackDeviceUnavailableCard only when this answers FALSE; by the
    // car's Play (car_toggle_playback's play arm, which cards alike, and the two media
    // Play arms, GuiCarTransport::on_media_command and the render player's,
    // which ignore the answer). NO ROAD
    // REOPENS A ROUTE DROP WITHOUT A PRESS (the settings page's open is one
    // too, reopen_dropped_stream above); the one reopen that runs with no
    // press is a RELEASE's end at the app's return (end_device_release,
    // architect 2026-11-26), which reopens only what the lamp closed. It
    // closes a dead stream and reopens a dead or null
    // one at the head — play()'s own
    // first two lines, hoisted here so a route that dropped (a headphone
    // pulled, a Bluetooth route gone) comes back at the NEXT PRESS
    // instead of leaving every main-window launch road carding forever
    // behind a read that never reopened — AND THEN STARTS IT, because the
    // question a launch gate asks is whether this device will SOUND, not
    // whether a stream object stands: a
    // reopened stream is stopped, and an init whose start was refused leaves a
    // non-null stopped one, neither of which device_unavailable can see. Left
    // to play()'s own start — which runs AFTER the publish — a refused start
    // lowers the playing bit and closes the stream while the launch body has
    // already seeded the scanner and returned true, so the next tick reads
    // that bit as a natural end: a silent false launch with no card. The start
    // is idempotent, so an ordinary play makes no device call here; a refused
    // one closes the stream and answers false, which is the card. It does not
    // replace play()'s own reopen and start or its post-publish race check:
    // the player's road reaches play() with no gate ahead of it, and the
    // ordering argument at play()'s second latch read rests on the head
    // check standing there. Main thread only; non-const because it may open
    // and start a device. IT ENDS A RELEASE (device_released below): its
    // reopen is the one body every reopen runs, which clears the fact.
    bool    ensure_device_available_for_play();

    // RELEASE — THE KEEP-ALIVE SUPPRESSED (architect 2026-11-26; the rule,
    // his reason and its three ends at playback_aaudio.cpp's lifecycle
    // block). ONE MAIN-THREAD ACT: whatever plays is stopped through stop()
    // and its fence, then the stream is CLOSED (the device's one close,
    // which joins the callback thread) and the engine is left exactly as a
    // drop leaves it for every reader — device_unavailable true, the stream's
    // latch up, the playing bit down, no stream — plus the fact
    // device_released answers. The GUI's own teardown (the scanner, a
    // transport's state) is its caller's, who runs the one stop body first
    // (GuiPlaybackLifecycle::toggle_device_release). A no-op while already
    // released — which is what makes it THE SEAT as well as the key's act:
    // the open's seat of the sticky lamp (GuiInputHandler::seat_lit_lamps)
    // calls it directly, asking for the released state, never toggling.
    // CALLED BEFORE init() (that seat) it closes nothing and init comes up
    // released, opening no stream. THE THREE ENDS: any reopen
    // (ensure_device_available_for_play above, play()'s head) and
    // end_device_release below.
    void    release_device();

    // THE RELEASE ENDED BY THE APP'S RETURN OR THE LIT LAMP'S SECOND PRESS:
    // ensure_device_available_for_play's own reopen and start, nothing
    // published — the stream reopened and started, silence running, the
    // keep-alive restored — its answer the same. A no-op
    // answering false when nothing is released. Main thread only.
    bool    end_device_release(GuiDeviceReleaseEnd why);

    // IS THE KEEP-ALIVE SUPPRESSED — the RELEASE lamp's live fact: true from
    // release_device until the first reopen attempt, a refused one included.
    // Its readers: the tick's lamp settle (GuiInputHandler::
    // settle_device_release_lamp, the face's mirror AppState::
    // device_released) and the sticky lamps' writer (main.cpp's
    // refresh_lit_lamps), and the return's watch (GuiPlaybackLifecycle::
    // note_window_activation). Main thread only; a pure read.
    bool    device_released() const;

    // THE POSITION AT A GIVEN TIME, BOTH FORMS FROM ONE OBSERVATION
    // (architect 2026-11-16, the beats: the scanner's position at its
    // frame's own time): cursor()'s observation with the predictor
    // evaluated at `at_ns` — a CLOCK_MONOTONIC instant in ns, the
    // predictor's own clock (playback_common.cpp's steady_now_ns) — or at
    // `now` when `at_ns` is 0. `cursor` is cursor()'s integer (the domain /
    // change-detection anchor), `precise` its pre-truncation double in the
    // SAME domain (the bound buffer's domain offset added once): cursor ==
    // floor(precise), the two agreeing exactly at the clamped window end,
    // BOTH OF THE ONE EVALUATION, so the gate that asks the integer and the
    // place drawn from the double cannot disagree. The scanner's DRAWN
    // place is derived from `precise` so a per-frame viewport rescale (a
    // strip-drag zoom) slides it smoothly instead of stepping on integer
    // frames. The storing reader, as cursor() is (the graph-suspended
    // re-anchor, taken at the real `now` whatever `at_ns` says). ONE
    // CALLER: main.cpp's pre-paint scanner advance, which hands the frame
    // time of the vsync whose frame is being painted
    // (GuiPlatform::painting_vsync_frame_ns), so in a steady play the
    // line's step from one frame to the next is the speed times the
    // spacing of their two vsyncs exactly. AN `at_ns` BEFORE THE ANCHOR
    // (the first frame of a launch made in the same loop pass, a resync's
    // stamp taken after the vsync) extrapolates backward on the same line
    // and is floored at the session's floor, as any position is: the
    // publish's own start until a resync anchors on the session's wrapped
    // stamp, the loop target from then on (GuiPlaybackState::start_sample's
    // comment).
    GuiPlaybackPosition position_at(int64_t at_ns) const;

    // The bound buffer's domain extent, for call-site range policy:
    // domain_begin() is the domain offset (the domain coordinate of buffer
    // frame 0), domain_end() is offset plus the bound total frames (the
    // exclusive end). Main thread only, like cursor().
    int64_t domain_begin() const;
    int64_t domain_end()   const;

    // Swap the borrowed sample buffer without tearing down the device.
    // Caller must call stop() first; stop() returns only after the audio
    // callback has quiesced, so the swap cannot race the callback. THE NEW
    // BUFFER IS STEREO, AT ITS OWN RATE AND IN ITS OWN FORMAT (GuiBoundAudio,
    // above; architect 2026-10-26 night): the channel count is the one thing
    // that must match what the device was init()'d with — the pointer, the
    // format, the frame count, the rate and the domain offset all change, in
    // the same moment, and the device is not reopened. The cursor is reset to
    // 0; the end_sample is reset to 0 so the next play() supplies a fresh
    // range. Used by the target render to rebind playback to the
    // freshly-rendered target_buffer and to swap back to source.wav when
    // leaving target view, by the render player for its item and by the score
    // viewer for the score's soundtrack (each binding back to the view's
    // buffer at its close).
    void rebind_buffer(const GuiBoundAudio& buffer);

    // Tear down the device. Blocks until the audio callback has drained.
    // Call before the sample buffer dies (at shutdown).
    void shutdown();

    // Opaque to consumers, but public so the audio callback
    // (playback_aaudio.cpp, a free function outside the class) can reach it.
    struct Impl;

private:
    // THE ONE LAUNCH ROAD BEHIND BOTH PUBLIC FACES (2026-09-17): play() and
    // play_loop() differ in the packet's third word alone, so the device
    // keeps its head-check, its publish and its post-publish race
    // check in this one body and the two faces forward to it —
    // kPlaybackNoLoop from play(), the caller's target from play_loop().
    void launch_window(int64_t start_sample, int64_t end_sample,
                       int64_t loop_begin);

    std::unique_ptr<Impl> impl_;
};
