#pragma once
#include "playback.h"

#include <atomic>
#include <cstdint>

// THE PORTABLE HALF OF THE PLAYBACK ENGINE. playback.h is the CONTRACT and
// nothing here changes it: the device mechanics are the AAudio stream's
// (playback_aaudio.cpp), everything else is the engine here.
//
// THE SPLIT, stated once:
//   * DEVICE (playback_aaudio.cpp): opening and closing the device,
//     registering the callbacks, the callback's own entry/exit, and stop()'s
//     QUIESCENCE FENCE — the callback's mark at its entry and exit and
//     stop()'s wait while it stands, the proof stated once at
//     GuiPlayback::stop().
//   * PORTABLE (here): the engine state, the audio-thread RENDER BODY, and
//     the main-thread predictor / domain / bind logic that the public
//     methods are thin wrappers over.
// The device file therefore holds its device calls plus one-line forwards; a
// change to the ENGINE is a change to this file.
//
// THE OUTPUT RATE. `output_rate` is the rate the device asks its frames at,
// and the render body's per-output-frame source increment is
// `source_rate / output_rate` — the RATE RESCALING AND NOTHING ELSE, with the
// fractional read it drives as the resampler. It is the rate the stream was
// GRANTED (48000 on the tablet's own speaker, which is 48 k hardware — 44.1
// can never be native there), so a 44.1 k source's ratio is 44100/48000 and
// every output frame reads a fractional source position. `source_rate` is
// THE BOUND BUFFER'S (2026-10-26 night): the score's soundtrack binds at its
// own 48000, so its increment is bare 1 — the same one division, the device
// never reopened for it (GuiBoundAudio, playback.h). A rate of 0 is the
// SUSPENDED device: the render body emits silence and holds position,
// and cursor() holds at the integer cursor rather than extrapolating
// (playback.h's graph-suspension clause).
//
// THERE IS NO SPEED FACTOR (architect 2026-08-27): the architect runs 1.0
// everywhere in his one live project. The rate ratio above is not a speed: AAudio
// may hand the engine a rate the source is not recorded at, and that has to be
// rescaled.
//
// THE VOICE, THE TRIM AND THE CLIP. THE ORDER, per callback: the project
// voice — the render body's block, the files as they are — then THE TRIM,
// then the clip; the tablet's own volume sets the loudness. THE VOICE IS
// 0 dB PLUS THE TRIM (architect 2026-12-29: "Add a playback trim for the
// car ... The gain is multiplied into the project voice at playback, just
// before playback_clip_block, and applies live while playing; renders and
// the engine are untouched ... the voice is now 0 dB plus this trim.
// Purpose: car knob at 30, trimmed down by ear."): the render body writes
// every sample as it is, and the trim — the one of the Bluetooth output the
// stream stands on, `playback_trims`, 0.0 down to -3.0 dB (device_config.h),
// 0.0 on every other output (playback.h's THE OUTPUT AND ITS TRIM) — is ONE
// GAIN multiplied into the block
// that body wrote, just ahead of the clip (playback_trim_block below, where
// the gain's road between the two threads and its ramp are stated).
// EVERYTHING THAT SOUNDS TAKES IT: the project's audition, a render
// player's item and a score's soundtrack are all the one bound buffer's
// block (GuiBoundAudio, playback.h). NOTHING WRITTEN TAKES IT: a render,
// the engine and every file are as they were. At a trim of 0.0 the gain is
// exactly 1, and a block that also follows one ended at 1 is left as the
// render body wrote it (the one block that returns from a trim to 0.0 is
// ramped up to 1, as every change is). Every
// callback, on BOTH of its arms — the silence arm between plays and the
// render body's — CLIPS the block the engine just wrote: every sample
// clamped to [-1, 1] (playback_clip_block below), always. The silence arm
// owes the trim nothing.

// Sources are stereo-only (the channels != 2 load refusal), so playback runs
// exactly two output channels — the two interleaved lanes of one AAudio
// buffer.
constexpr int kPlaybackOutputChannels = 2;

// (THE LOOP TARGET'S SENTINEL, kPlaybackNoLoop, is declared in playback.h
// beside the two launch faces that pass it — it is part of the contract, and
// the lifecycle's callers name it.)

// THE SESSION WORD'S LAYOUT (the field's comment, GuiPlaybackState::session):
// bit 0 playing, the generation above it. The word is process-local — bind
// resets it and nothing serializes it — so the layout is free to change.
constexpr uint64_t kSessionPlayingBit = 1u;
constexpr uint64_t kSessionGenShift   = 1u;
constexpr bool playback_session_playing(uint64_t word) {
    return (word & kSessionPlayingBit) != 0;
}
// The generation a word carries — what the command packet's sequence word and
// the cycle stamp are tagged with (the fields below).
constexpr uint64_t playback_session_generation(uint64_t word) {
    return word >> kSessionGenShift;
}
// A new session's word: the next generation, playing.
constexpr uint64_t playback_session_next(uint64_t word) {
    return ((playback_session_generation(word) + 1) << kSessionGenShift) |
           kSessionPlayingBit;
}
// THE COMMAND PACKET'S SEQUENCE WORD for a generation: the generation shifted
// up one, the low bit the writer's busy bit (the packet's comment below). The
// audio thread accepts a packet only when the word reads exactly this value
// for the generation its gate acquired.
constexpr uint64_t playback_command_seq(uint64_t generation) {
    return generation << 1;
}

// The engine state. The device's GuiPlayback::Impl holds one of these beside
// its own device handles.
struct GuiPlaybackState {
    // The rate the DEVICE asks frames at (the head comment). 0 = suspended.
    // Written by the device at open/close; read from both threads.
    std::atomic<uint32_t> output_rate{0};

    // Borrowed source buffer, IN ONE OF TWO FORMATS (GuiBoundAudio,
    // playback.h): `samples` for float32, `samples_i16` for PCM16, exactly
    // one non-null while a buffer is bound (the render body's hoisted fork
    // reads `samples_i16` first). Interleaved at `channels`, which is 2 on
    // every binding.
    const float*   samples       = nullptr;
    const int16_t* samples_i16   = nullptr;
    int64_t        total_frames  = 0;
    int            channels      = 0;
    // THE BOUND BUFFER'S OWN RATE (2026-10-26 night): the project source's at
    // init, and whatever rate each rebind carries since — the score's
    // soundtrack binds at its own (48000 for both of his folders) without the
    // device being reopened. Read by the render body's increment and by the
    // predictor's extrapolation; written with the pointers, in the same
    // moment (below).
    int            source_rate   = 0;
    // Domain coordinate of buffer frame 0 (playback.h head comment). Stored
    // in the same moment as the sample pointers and the rate (init /
    // rebind_buffer, under the same refuse-while-playing conditions) so the
    // four can never be observed inconsistent. Main-thread only: the public
    // API translates domain <-> buffer-local at its boundary; the audio
    // callback and every other position here stay buffer-local and never
    // read this.
    int64_t      domain_offset = 0;

    // THE PUBLISHED WINDOW, THE MAIN THREAD'S MIRROR: the session's floor and
    // exclusive end as play() or play_loop() published them, buffer-local,
    // written by the publish (and zeroed by bind / rebind) and read by the
    // predictor alone — `start_sample` is its FLOOR and `end_sample` its
    // CLAMP. THE FLOOR IS THE LOWEST FRAME THE SESSION'S READ HAS STOOD ON
    // (2026-11-20): THE PUBLISH'S OWN START, on every window, until the first
    // resync that anchors on a stamp of the session standing below it — the
    // session's own wrap — then a looping window's LOOP TARGET
    // (`published_loop_begin` below, lowered by playback_resync_predictor
    // before it stores that anchor, so no anchor of the session's own stamp
    // ever stands below the floor).
    // A loop published from a start inside it (the console's seek, architect
    // 2026-11-20, GuiPlaybackLifecycle::seek_live_session_by) wraps below that
    // start, so a floor left at the start would hold the line there after
    // every wrap; a floor at the loop target from the publish would let the
    // first frame after the seek draw left of its landing. WHAT THE FLOOR
    // HOLDS: an evaluation time before the anchor — the scanner's frame time
    // (position_at) is its vsync's, which can precede the publish instant
    // (the first frame of a launch made in the same loop pass) or a resync's
    // stamp port instant — extrapolates backward on the same line, and the
    // floor keeps it at or above the frame the session's read has reached.
    // Main thread only, both, like the anchor. THE AUDIO THREAD READS NEITHER
    // (2026-09-01): the window it renders against
    // is the one it consumed from the command packet below and keeps as its
    // own `active_end`. The mirror stays a MIRROR rather than a read of that
    // private end because the observation's clamp belongs to the PUBLISHED
    // session — the one the anchor and the floor already describe — and the
    // audio thread's end lags a publish by up to one fill (an unseated
    // session), so a pre-seat observation clamped by it would clamp against
    // the previous window; and a main-thread read of a main-thread write
    // needs no ordering argued.
    std::atomic<int64_t> start_sample{0};
    std::atomic<int64_t> end_sample{0};
    // THE LOOP TARGET'S MAIN-THREAD MIRROR (2026-11-20): the published
    // window's wrap target, buffer-local, or kPlaybackNoLoop for a
    // once-through window — written by the publish, reset by bind / rebind,
    // read by the resync alone (playback_resync_predictor), which lowers the
    // floor above to it on the first stamp of the session standing below the
    // publish's start. Main thread only, a plain word:
    // the audio thread's own copy is `active_loop_begin` below, seated from
    // the packet.
    int64_t published_loop_begin = kPlaybackNoLoop;

    // Mutable playback state. `cursor` is the READ position: written once per
    // fill by the render body as the first source frame of the NEXT fill (one
    // whole buffer ahead of the block just rendered, and that block itself
    // one device output latency ahead of the loudspeaker). NOTHING SNAPSHOTS IT
    // DIRECTLY: every consumer, resting reads included, goes through the
    // PREDICTOR — the render player's two pauses call GuiPlayback::cursor()
    // like every other reader — so what this field does here is (a) get
    // clamped at its window's end by the natural-end fill, (b) answer a
    // resting read, and (c) supply the sample half of the suspended anchor.
    // It is NOT itself the running anchor: a resync anchors on the cycle
    // stamp below, which pairs this same position with the instant it enters
    // the port. ON A SUSPENDED DEVICE THE PREDICTOR EXTRAPOLATES NOTHING and
    // the held value is what a resting read gets — one fill (and one output
    // latency) AHEAD of the ear, the accepted shape of a pause the user could
    // hear nothing of anyway.
    std::atomic<int64_t> cursor{0};
    // Free-running cursor predictor anchor: (sample, the steady_clock ns at
    // which the main thread believes that sample is the play position), from
    // which the main thread extrapolates linearly in wall-clock time at the
    // source rate. THE ANCHOR IS A PORT-SIDE INSTANT, NOT A HEARD ONE
    // (architect 2026-09-03): the launch anchors at the PUBLISH instant and a
    // resync at the cycle stamp's port instant, neither carrying the device's
    // output latency, so the painted line runs ahead of the sound by that
    // latency less the display's own — the deliberate shape, chosen at his
    // rig against a compensated build (playback_common.cpp's record above
    // playback_publish_play). ONE STORE (`store_anchor`,
    // playback_common.cpp — every write of these two words lands there, so
    // they are always written together), and its WRITERS, all main thread, in
    // THREE CLASSES: (1) the SUSPENDED HOLD that `observe` derives and its
    // storing readers, playback_cursor and playback_position_at, write
    // (while output_rate reads 0: the
    // held integer cursor at `now`, so a resume extrapolates from the held
    // position); (2) the RESYNC (playback_resync_predictor: the cycle stamp's
    // pair, so a resync's step is the accumulated steady_clock-vs-interface-
    // clock DRIFT alone — the period-wide phase residual the old `now`
    // anchoring re-rolled is in the stamp); (3) the two RESETS — play()'s
    // publish, (start, the publish instant) — and the zero bind and rebind
    // write, whose `ns == 0` is what the readers' "before first anchor" guard
    // answers. Never written inside the audio callback. Drift between
    // predictor and audio is bounded by time since the last resync ×
    // steady_clock vs sample-clock skew (sub-pixel at typical zoom levels for
    // typical resync intervals).
    std::atomic<int64_t> anchor_sample{0};
    std::atomic<int64_t> anchor_ns{0};

    // THE SESSION WORD — the playing flag and the session generation in ONE
    // atomic, so that the audio thread's terminal
    // write is GENERATION-QUALIFIED by construction (2026-09-01, the
    // play()-over-the-last-fill race the terminal below closes): bit 0 is PLAYING, the bits above are
    // the generation, incremented by every publish. Layout at the constants
    // below; the readers ask playback_session_playing of a loaded word.
    //
    // THE FLAG (bit 0) is the one release/acquire synchronization point
    // between the two threads: play()'s publish
    // stores the new word — generation + 1, playing — with release as the last
    // step of its publish block, and the backend's callback loads the word
    // at its gate with seq_cst — an acquire, seq_cst for stop()'s fence
    // (GuiPlayback::stop()) — so a callback that sees the bit up sees the
    // command packet that preceded it (the packet's own comment below: what
    // the fill then CONSUMES is qualified by this same generation). stop()
    // lowers the bit in one fetch_and ahead of its quiescence fence; the
    // AAudio disconnect and the shutdown lower the flag the same way.
    //
    // THE TERMINAL (the render body's natural end) is ONE compare-exchange on
    // this word: expected = THE WORD THE GATE ACQUIRED (generation N,
    // playing — the backend's callback loads the word exactly once, gates on
    // that load, and passes the same value into playback_render_block; the
    // body re-loads nothing), desired = (generation N, not playing). It succeeds
    // only if no publish (a newer generation) and no stop (the bit already
    // down) has written the word since the gate, and a publish landing AFTER
    // a successful exchange simply overwrites it with the new generation's
    // word. So a stale fill can never lower a newer session's flag: with a
    // bare flag, a play() published between the old fill's gate and its
    // natural-end stores would let that fill store `playing = false` after
    // the new publish's `true`, stranding the new session's restart behind
    // the silence gate — the new scanner resting at its seed until the tick
    // tore it down.
    // The exchange's success order is RELEASE, pairing with every main-thread
    // acquire load of the word (is_playing, the cursor readers, the rebind
    // check): the fill's last buffer
    // reads and its stamp and cursor stores are ordered before whatever the
    // reader mutates afterwards. WHY THE GATE'S OWN WORD, and not a second
    // load inside the body: a
    // publish landing between the gate and a re-load could be read by a
    // relaxed re-load WITHOUT acquiring its release, so the body rendered
    // against range and pending stores it was not ordered after and could
    // still lower the NEW generation's flag. With the gate's word as the
    // expected value both interleavings simply fail the exchange: a stop or a
    // publish after the gate changes the word, the fill abandons its terminal
    // — having rendered one block of the session it was gated into, UNDER
    // THAT SESSION'S OWN WINDOW (the packet below: a fill consumes no packet
    // but its own generation's, and the end it renders against is its own
    // private copy, which no later publish can move) — and the next callback
    // acquires and seats the new publication. A failed exchange is the audio
    // thread's ONLY reaction; it never retries and never writes the word
    // otherwise.
    //
    // THE TERMINAL ENDS THE SESSION OUTRIGHT: the fill that read past
    // `end_sample` lowers the playing bit and that is the whole of it. The
    // scanner's life is the flag's life — the run loop's tick tears it down
    // on the first read of a lowered flag — so the drawn line stops BEFORE
    // the sound does, by the device's output latency PLUS THE ENDING FILL'S
    // OWN VALID PREFIX: this fill placed `n` frames (0 to one callback
    // period) before it met the window's end, so the last of them is heard
    // `n / output_rate` after the fill's first, while the bit comes down as
    // soon as the buffer is built. That is the near end of the lead the
    // launch carries at the far end, close in size but NOT the same quantity
    // — the launch's extra term is its pickup phase, not an ending prefix
    // (the anchor's comment above, and the record at playback_publish_play).
    //
    // THE GENERATION never wraps in practice (a publish per press) and is
    // never read as a number by anyone but the publish; it exists so two
    // words that mean "playing" from different sessions can never compare
    // equal. bind resets the whole word (no callback runs there); rebind
    // leaves it alone — only a publish makes a new generation.
    std::atomic<uint64_t> session{0};

    // THE CYCLE STAMP — (stamp_cursor, stamp_ns, stamp_generation): a source
    // position, the steady_clock ns at which that position ENTERS THE OUTPUT
    // PORT, and THE GENERATION OF THE SESSION IT BELONGS TO, published by the
    // audio thread and read by the main thread under a SEQLOCK (stamp_gen: odd
    // while a write is in progress, even between writes — the seqlock's own
    // counter, not the session's generation, which is the third data word).
    // ONE WRITE SITE, in playback_render_block on the audio thread: THE END OF
    // EVERY FILL, (cursor, fill_ns + consumed × 1e9 / output_rate, the fill's
    // generation) — the read cursor with the instant its frame enters the port
    // (the frames this fill consumed lead it in the port buffer). The launch
    // anchors at the publish instant, so nothing waits on a seat.
    // THE GENERATION IS WHOSE STAMP THIS IS: a main thread that reads a stamp
    // whose generation equals the one in the session word it loaded is reading
    // ITS session's stamp, so "is this stamp mine" is one stamp read compared
    // against one word — which is exactly what a resync asks before it anchors
    // (playback_resync_predictor, playback_common.cpp), and its only asker.
    // THE AUDIO THREAD IS ITS ONLY WRITER WHILE A CALLBACK CAN RUN, and BIND
    // is the one other (playback_bind_and_validate, playback_common.cpp), safe
    // precisely because no callback exists there — the backend binds before it
    // opens its device — so bind stores the four words plainly, `stamp_gen`
    // back to an even value. WHY BIND RESETS THEM: it also returns the session
    // generation to 0, and init() is reusable (an idempotent shutdown() at its
    // head), so a stamp left from the previous source would carry a generation
    // the next source's FIRST publish makes again, and a resync taken before
    // that session's first fill would anchor on the OLD source's position.
    // With bind resetting, NO STAMP CARRIES A GENERATION A NEW PUBLISH COULD
    // USE — within a session's life because every publish makes a generation
    // no stamp yet carries, across init()s because the stamp starts over with
    // the word — so a stale stamp is never anchored to.
    //
    // THE SEQLOCK'S ORDERING (the classic shape, all four words atomics so a
    // torn read is impossible and the lock guards only the triple's
    // CONSISTENCY). Writer: gen = odd (relaxed), a release fence, the three
    // data stores (relaxed), gen = even (release). Reader: g1 = gen (acquire)
    // — retry while odd — the three data loads (relaxed), an acquire fence,
    // g2 = gen (relaxed), accept iff g1 == g2. If g1 read the even store, its
    // acquire pairs with that store's release and the data loads see the
    // completed triple. If g1 read an older even value and a write was in
    // flight, then either no data load saw a new store — the old triple, and
    // g1 == g2 accepts it consistently — or one did, in which case that load
    // reads-from a store sequenced after the writer's release fence, the
    // reader's acquire fence synchronizes with it, the odd gen store sequenced
    // before the fence is visible to g2, and g1 != g2 rejects the mix. The
    // writer never waits (the audio thread is never blocked by a reader), the
    // reader spins only across the writer's five stores, and nothing here
    // allocates or calls into the system.
    std::atomic<uint64_t> stamp_gen{0};
    std::atomic<int64_t>  stamp_cursor{0};
    std::atomic<int64_t>  stamp_ns{0};
    std::atomic<uint64_t> stamp_generation{0};

    // THE COMMAND PACKET — (command_start, command_end, command_loop_begin)
    // under `command_seq`: the window play() or play_loop() publishes for ONE
    // generation, written by the main thread and consumed by the audio thread
    // (2026-09-01) as ONE packet: with the range and the restart as
    // independent atomics, a fill gated on generation N could consume N+1's
    // restart under N's end, or N's restart under N+1's end, rendering a
    // block that belonged to neither and declaring a natural end at a window
    // it was never published into. THE THIRD WORD IS THE LOOP TARGET
    // (2026-09-17): kPlaybackNoLoop for a once-through window — every GUI
    // launch — or the buffer-local frame the render body wraps to at the
    // window's end, which the publish has already clamped so that
    // `loop_begin < end - 1` (a loop of fewer than two frames refuses at the
    // publish, the launch body's own remainder rule, so the body can never
    // spin on a degenerate window).
    // `command_seq` IS THE PACKET'S GENERATION: playback_command_seq(N) =
    // N << 1 while N's packet stands complete, with the low bit set while a
    // write is in progress. The publish is the ONE writer: seq = (N << 1) | 1
    // (relaxed), a release fence, the THREE data stores (relaxed), seq =
    // N << 1 (release) — and THEN the session word (N, playing) with release.
    // The fill is the ONE reader, and it reads ONCE, WITHOUT RETRY, and only
    // while its `active_generation` below differs from the generation its
    // gate acquired: g1 = seq (acquire); accept only if g1 ==
    // playback_command_seq(N); the three data loads (relaxed); an acquire
    // fence; g2 = seq (relaxed); accept only if g2 == g1. On acceptance the
    // fill SEATS — `active_generation = N`, `active_end = end`,
    // `active_loop_begin = loop_begin`, `fractional_cursor = start` — and on
    // rejection it writes silence and returns without rendering.
    //
    // THE ORDERING, in three lines. (1) A fill gated on N acquired the
    // session word N's publish released AFTER its packet's even store, so it
    // finds seq == N << 1 and N's pair unless a LATER publish has begun
    // overwriting them — and every later publish first sets the busy bit and
    // then, complete, a seq that is not N's. (2) A pair accepted between two
    // equal reads of N's seq is N's: a data load that read a later publish's
    // store reads-from a store sequenced after that publish's release fence,
    // the fill's acquire fence synchronizes with it, and the busy seq stored
    // before that fence is visible to g2, which then differs from g1. (3) So
    // the fill consumes only its own generation's packet and seeds its private
    // window from it; a rejected read means a newer
    // publish is under way, which the NEXT callback's gate acquires and whose
    // packet it then finds complete — the fill never spins on the main
    // thread (which is not real-time and may be preempted mid-write), and a
    // session superseded before any fill could seat it never sounds, which
    // is what superseding means.
    std::atomic<uint64_t> command_seq{0};
    std::atomic<int64_t>  command_start{0};
    std::atomic<int64_t>  command_end{0};
    std::atomic<int64_t>  command_loop_begin{kPlaybackNoLoop};

    // THE WRAP COUNTER (2026-09-17): a monotonic count of loop wraps the
    // render body has taken, ONE WRITER — the audio thread, ONE RELEASE STORE
    // PER FILL THAT WRAPPED, of the fill's own count, AFTER THAT FILL'S
    // CYCLE STAMP (2026-11-20) — and ONE
    // READER, the main thread's playback_consume_loop_wrap, an ACQUIRE load,
    // so a consumer that sees a wrap reads that fill's stamp or a later one
    // in the resync it takes next (the store's comment, playback_render_block;
    // a count stored mid-fill, ahead of the stamp, would let a tick resync on
    // the previous fill's pre-wrap stamp and lose the wrap for a lap). The
    // reader compares it against its own private
    // `loop_wraps_seen` below. It is a COUNT DIFFERENCE, not a flag: a wrap
    // per tick and ten wraps per tick answer the same "at least one", and a
    // main-thread compare tolerates any base, which is why rebind leaves it
    // alone and only bind (no callback exists there) resets the pair. THE
    // COUNT IS QUALIFIED BY SESSION AT THE PUBLISH (2026-11-20): a publish
    // from rest levels the mirror with the counter, so a session never
    // consumes a wrap its predecessor took; a publish over a live session
    // (a seek) leaves both standing (playback_publish_play, where the proof
    // is). What
    // the wrap means to the main thread is a RESYNC EVENT (playback.h's
    // design note): the predictor sits clamped at the mirror's end until the
    // tick that consumes the wrap re-anchors it on the cycle stamp, whose
    // cursor has already wrapped — that resync first lowering the floor to
    // the loop target at the session's first wrap (playback_resync_predictor,
    // 2026-11-20).
    std::atomic<int64_t>  loop_wraps{0};
    int64_t               loop_wraps_seen = 0;   // main thread only

    // AUDIO-THREAD-PRIVATE STATE — written by the render body alone while a
    // callback can run, and by bind / rebind under their no-callback
    // conditions (bind before the device opens, rebind under stop()'s fence).
    //
    // The generation the fill has seated and the window it renders against,
    // all taken from the packet at the seat. `active_end` is what the
    // natural-end test, the wrap test and the fill-end clamp read — the
    // fill's own copy, so a publish landing mid-fill cannot move the end a
    // running block is rendered against; the main thread's `end_sample` is
    // the published session's mirror (its comment) and is read by nothing
    // here. `active_loop_begin` is the wrap target (kPlaybackNoLoop = none),
    // the packet's third word, private for the same reason.
    uint64_t active_generation = 0;
    int64_t  active_end        = 0;
    int64_t  active_loop_begin = kPlaybackNoLoop;
    // The fractional source cursor. Tracking the fractional position across
    // buffer boundaries is what prevents per-buffer floor() rounding from
    // compounding into audible drift between audio and visual playhead over
    // long playback. The integer `cursor` is snapshotted from this each
    // buffer for the main thread to read; the seat reseeds it from the
    // packet's start.
    double fractional_cursor = 0.0;
    // THE TRIM'S GAIN AS LAST APPLIED (architect 2026-12-29;
    // playback_trim_block, its one reader and its one writer while a
    // callback can run): the gain the last render-arm block ended at, which
    // the next one starts from. Bind and every open of a stream seat it at
    // the gain published then (playback_level_trim), so a stream's first
    // block is flat at that gain, and ramps only where the published gain
    // has moved since the open; rebind leaves it, the trim being no fact of the buffer, so the
    // first block of a rebound buffer starts from the gain the last block
    // before it ended at.
    float trim_applied = 1.0f;
};

// ---------------------------------------------------------------------------
// Audio thread
// ---------------------------------------------------------------------------

// Zero `frames` output frames beginning at output frame `first`, on every
// channel. THE STRIDE: AAudio hands the callback one INTERLEAVED buffer
// (channel_buffers[c] = base + c, stride = the channel count), which steps; a
// contiguous buffer per channel (stride 1) takes the contiguous memset. No allocation, no I/O, no locks —
// this runs on the audio thread.
void playback_write_silence(float* const* channel_buffers, int channel_count,
                            int64_t stride, int64_t first, int64_t frames);

// THE TRIM'S SEAT (architect 2026-12-29; the head's THE VOICE, THE TRIM AND
// THE CLIP): the sounding trim in whole tenths of a dB, 0 or under
// (device_config.h's parse_playback_trim owns the range), published to the
// audio thread as ONE LINEAR GAIN, 10^(tenths / 200), EXACTLY 1.0f AT ZERO —
// THE ONE SITE THAT DERIVES THE GAIN. THE GAIN IS THE PROCESS'S, NOT AN
// ENGINE'S (one atomic float in playback_common.cpp): the trim is the
// output's and an engine is a project's (run_project's own GuiPlayback), so
// the gain outlives every engine; it is 1 until the first open seats its
// output's. TWO CALLERS: every open of the stream, before its start
// (playback_aaudio.cpp's seat_output), and the tick at every pass
// (GuiPlayback::set_trim, main.cpp's refresh_playback_trim), a value already
// seated storing nothing. LOCK-FREE: one relaxed store here, one relaxed
// load a render-arm callback — a single word with nothing ordered behind it.
// Main thread only.
void playback_set_trim(int tenths);

// THE APPLIED GAIN LEVELED WITH THE PUBLISHED ONE (architect 2026-12-29):
// what bind does for a new engine, done again at every open of a stream
// (playback_aaudio.cpp's seat_output), so the first block sounded on a new
// output is flat at that output's gain, with no ramp from the last one's. NO
// CALLBACK MAY BE ALIVE: the caller stands between a stream's open and its
// start, the stream before it closed and its callback thread joined. Main
// thread only.
void playback_level_trim(GuiPlaybackState& state);

// THE TRIM (the head's paragraph; architect 2026-12-29): every output sample
// of the block the render body just wrote multiplied by the trim's gain —
// called on the callback's render arm alone, just ahead of the clip. THE
// GAIN IS LOADED ONCE A CALLBACK and held against the gain this thread last
// applied (GuiPlaybackState::trim_applied), two floats compared for
// equality. EQUAL: the block is multiplied
// flat, and LEFT AS IT IS where both are exactly 1. DIFFERENT: the block
// RAMPS LINEARLY
// from the applied gain to the published one across its frames, its last
// frame standing at the new gain, which the next block goes on at — so a
// gain that changes under a sounding block never steps the waveform. (The
// Settings slider is no such change: its page's open stops play, so its
// value, which a tap on the track can move 3 dB at once, reaches a silent
// engine and is the next case.) A gain published between two plays of
// one stream is met by the next play's first block, which ramps the same
// way; a new stream starts leveled (playback_level_trim). It reads no
// sample of the bound buffer (the block is the output's own), which is what
// stop()'s fence asks of everything in the callback past the render body
// (GuiPlayback::stop()). The stride is playback_write_silence's. No
// allocation, no I/O, no locks — audio thread.
void playback_trim_block(GuiPlaybackState& state,
                         float* const* channel_buffers, int64_t stride,
                         int64_t frame_count, int channel_count);

// THE CLIP (the architect's, 2026-10-28): every output sample of the block
// clamped to [-1, 1], ALWAYS — no key, no condition. The music is unchanged
// for every in-range sample, and a target over full scale clips here in the app instead
// of at the converter: in his words, the same sound. The stride is
// playback_write_silence's. No allocation, no I/O, no locks — audio thread.
void playback_clip_block(float* const* channel_buffers, int64_t stride,
                         int64_t frame_count, int channel_count);

// THE RENDER BODY. Copy `frame_count` output frames at the current output rate,
// advancing the cursor. At the fill's window end it either WRAPS — a seated
// loop target (`active_loop_begin` >= 0) subtracts the window's length from
// the fractional position and goes on filling the same block, a wrap being no
// terminal (2026-09-17) — or stops early and fills the remainder with silence
// (a once-through window). Writes the final
// source-cursor back to state.cursor before returning, with the cycle stamp
// beside it; on natural end, also lowers the session word's playing bit — the
// generation-qualified terminal (the field's comment), abandoned
// if a stop or a newer publish has written the word since the gate. Audio
// thread only; the backend's callback loads the session word ONCE (seq_cst,
// an acquire), gates on its playing bit, and passes that same value as
// `session_word` — the terminal's expected value AND the generation whose
// command packet alone this fill may consume; the body loads the word again
// nowhere. See playback_write_silence for the stride. ONE CLOCK READ per fill
// (the vDSO's steady_clock, at the fill's top), one no-retry seqlock read of
// the packet while the fill's generation is unseated, one compare-exchange at
// a natural end, the stamp seqlock's stores and, on a fill that wrapped, one
// store of the wrap count after them — no lock, no allocation, no
// syscall. Every sample written from the bound buffer is written as it is,
// unscaled (the trim is the callback's next step, playback_trim_block; the
// head's paragraph); the silence it writes stays zero.
void playback_render_block(GuiPlaybackState& state,
                           uint64_t session_word,
                           float* const* channel_buffers,
                           int64_t stride,
                           int64_t frame_count,
                           int channel_count);

// ---------------------------------------------------------------------------
// Main thread
// ---------------------------------------------------------------------------

// Drop the bound buffer. Called by the two init refusals below, by a
// backend's failed-open cleanup and by shutdown(); the backend owns
// output_rate, which is its device's fact rather than the binding's.
void playback_clear_binding(GuiPlaybackState& state);

// init()'s portable prologue: seed every engine field for a fresh device, then
// validate the source. Returns false (having logged and cleared the binding)
// for a non-stereo source or an invalid buffer — the backend then returns
// false from init() without touching its device. The backend calls this FIRST,
// before it opens anything.
bool playback_bind_and_validate(GuiPlaybackState& state, int sample_rate,
                                int channels, const float* samples,
                                int64_t total_frames, int64_t domain_offset);

// play()'s and play_loop()'s portable half: translate the domain bounds to
// buffer-local, clamp, publish the command packet (the window and its loop
// target) under a fresh generation of the session word, and anchor the
// predictor at (start, the publish instant), the start its floor on every
// window (the loop target kept beside it for the resync to lower the floor
// to). `loop_begin` is a DOMAIN
// coordinate like the other two, or kPlaybackNoLoop for a once-through
// window; a looping publish REFUSES when the loop would hold fewer than two
// frames (`loop_begin >= end - 1` after the clamps) or when `start` lies
// outside [loop_begin, end) — the caller forms the window right and this is
// the belt. Returns whether
// it published — false means the request was out of range and nothing was
// written, so the backend must not start its device. The backend checks its
// own device readiness BEFORE calling.
bool playback_publish_play(GuiPlaybackState& state, int64_t start_sample,
                           int64_t end_sample, int64_t loop_begin);

// THE WRAP'S ONE CONSUMER (contract at GuiPlayback::consume_loop_wrap): has
// the render body wrapped at least once since the last call? Main thread only.
bool   playback_consume_loop_wrap(GuiPlaybackState& state);

// THE RESYNC: the anchor taken from this session's cycle stamp, the floor
// first lowered to the loop target where that stamp stands below it (the
// body's comment). Main thread only.
void   playback_resync_predictor(GuiPlaybackState& state);
bool   playback_is_playing(const GuiPlaybackState& state);

// THE PREDICTOR'S READERS ARE ONE OBSERVATION: the two below are thin faces
// over one main-thread body (`observe`, playback_common.cpp) that loads the
// session word once, reads the clock once, and forms the predicted position
// from the standing anchor — re-anchoring only where the device is suspended
// and the line must hold at the integer cursor. BOTH ARE STORING READERS:
// each writes the anchor the observation derived (through store_anchor)
// before answering. playback_cursor evaluates the predictor at `now`;
// playback_position_at (architect 2026-11-16, the beats;
// GuiPlayback::position_at's contract, playback.h) at `at_ns`, a
// CLOCK_MONOTONIC instant in ns on the predictor's own clock, or at `now`
// for 0 — and answers the integer and the pre-truncation double of that
// one evaluation together.
int64_t playback_cursor(GuiPlaybackState& state);
GuiPlaybackPosition playback_position_at(GuiPlaybackState& state,
                                         int64_t at_ns);
int64_t playback_domain_begin(const GuiPlaybackState& state);
int64_t playback_domain_end(const GuiPlaybackState& state);

// rebind_buffer()'s whole body — no device call in it
// (playback.h's rebind contract, and the reasoning for the refuse-while-playing
// check, are at the public declaration and repeated at the definition).
void playback_rebind_buffer(GuiPlaybackState& state,
                            const GuiBoundAudio& buffer);
