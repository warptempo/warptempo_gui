#include "playback.h"

#include "device_config.h"     // playback_output_key_of_address, the key's owner
#include "playback_common.h"

#include <aaudio/AAudio.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <utility>

// THE AAUDIO DEVICE HALF of playback.h's contract — THE DEVICE HALF, the one
// implementation (architect 2026-10-30, the tablet the one platform). The
// ENGINE is playback_common.{h,cpp}, so what lives here is one AAudio output
// stream: opening it, its two callbacks, stop()'s quiescence fence (its proof
// at GuiPlayback::stop()), and the disconnect rule.
//
// THE RATE. The stream is opened at AAUDIO_UNSPECIFIED and the GRANTED rate
// becomes the engine's `output_rate`, so the render body's one increment
// (`source_rate / output_rate`, the head of playback_common.h) does the
// 44100 -> whatever-the-device-wants rescaling through the fractional read the
// body already performs.
// The tablet's own speaker grants 48000 and its hardware IS 48 k — 44.1 can
// never be native there — so this ratio is live on every play, and the
// architect's standing ruling is that the audition resample is preview-
// inaudible (nothing vendor-dependent, no second resampler). The ratio is
// recomputed at every open, which is what makes a reopen onto a DIFFERENT
// device (a DAC plugged in after a disconnect) correct without any other edit.
//
// THE OUTPUT (architect 2026-12-29; the rule is playback.h's THE OUTPUT AND
// ITS TRIM): every open asks the platform what output the granted stream
// stands on, seats that output's trim before the stream is started, and says
// all of it in one log line (seat_output); the dead-stream reopen and a
// RELEASE's end run the same open and ask anew. The key read at the open
// (Impl::output_key) is kept for the stream's life, and THAT A STREAM STANDS
// ON ONE OUTPUT FOR ITS WHOLE LIFE IS THE PLATFORM'S CONTRACT, not this
// file's doing: AAudio disconnects a stream whose device is no longer the one
// it was opened onto, the error callback's latch is how this file learns it,
// and what follows is a new open. Nothing here asks a running stream where it
// stands; what holds without that contract is said at the rule.
//
// THE STREAM'S LIFECYCLE: STARTED AT EVERY SUCCESSFUL OPEN, NEVER STOPPED
// BETWEEN PLAYS (architect 2026-11-26: "the car has a stutter ... when connecting to
// Bluetooth, and the Keep Alive prevents that"). Over the car's Bluetooth link
// every play on a stopped-and-restarted stream stutters throughout, while a
// stream that is started once and kept running is clean. The backend starts the
// stream ONCE, at open (init, and the reopen after a disconnect or a
// release), and stops it
// only where the stream is about to be CLOSED: shutdown, the dead-stream
// reopen and RELEASE (below). All live in close_stream, which holds the
// file's ONE requestStop
// call. `start_stream` is idempotent on `started`, so the
// three sites that call it — init's own, the launch gate's
// (ensure_device_available_for_play, where a reopened stream's start is what
// the gate's answer rests on — the launch gates', the car's Play, the
// callers at its declaration) and play()'s retry for
// the roads that reach it ungated — are
// one road and an ordinary play neither starts nor stops the stream (it still
// queries the underrun count, AAudioStream_getXRunCount).
//
// THE EVIDENCE (2026-09-12, on the architect's car): a fresh continuous stream
// is clean for hours, while every play on a stopped-and-restarted stream
// crackles throughout — the beginning, the middle and the end of a 30-40 s
// stretch, never twice at the same spot, so it is the restart itself and not
// the settling of its first seconds. THE RULING HAS NO NARROWING: the render
// player's rest does not stop the stream either. What the head unit makes of a
// stream that runs while the session says paused (a running stream the
// Bluetooth link reads as an active player) is therefore the PUBLISH side's business
// (GuiRenderPlayer::publish_media_state), and no TRANSPORT road touches the
// device between plays: play and stop leave it as it is. (The one other act
// on it at rest is the RELEASE lamp's, below: its press closes the stream and
// its three ends reopen it, architect 2026-11-26.) THE STREAM STARTED PER PLAY ON THE ORDINARY PATH
// (the mixer's own start and stop, as a media player's) IS RULED OUT
// (2026-11-26, on his test in the car: "I just tried YouTube, and after about
// 10 seconds that crackling would come back ... it's not a viable option").
//
// So the stream is started once per successful open (at launch, with no
// audition under it, and again at a reopen after a disconnect: a launch press,
// the render player's Play through reopen_stream_if_dead, the settings page's
// open through reopen_dropped_stream, 2026-12-29), and
// an ordinary play() or stop() requests neither a start nor a stop. BETWEEN
// PLAYS THE STREAM RUNS AND THE PROJECT VOICE WRITES SILENCE — its gate on the
// session word's playing bit
// takes the silence arm and the render body is never reached, so the idle
// project voice reads no project samples and the stream carries silence.
// The running stream costs the tablet a few mW of an
// already screen-on device, which is the price the architect accepted for the
// car's clean stream.
// THE KEEP-ALIVE HOLDS THE STREAM RUNNING BETWEEN PLAYS BUT WHILE RELEASE IS
// LIT (architect 2026-11-26: "the silent stream is there hiding, and we're
// actually disabling the hidden"; "Okay to build the keep alive
// suppression"). In the car the Bluetooth codec is switched once a drive
// (Developer options, HD audio off), and he makes that switch with this
// stream off the link, which, kept running, it is always on. The car does
// not refuse a switch on a streaming link: it sometimes misses one
// (Android's Bluetooth stack gives the car up after 15 s, the link drops and
// comes back), and whether an idle link spares the miss is unproven (the
// tablet's log of the car test: docs/engineering/android_notes.md §11.4a).
// The RELEASE lamp (RedesignButton::IconRelease, a key of the chrome)
// closes the stream ON PURPOSE: the act (GuiPlayback::release_device) is the
// dead-stream state below entered by choice — the latch, the rate 0, the
// playing bit down, no stream — plus the one fact `suppressed`, the lamp.
// THE FIRST OF THREE ENDS IT, and that reopen restarts the keep-alive with
// the stream: the app's return from another screen (the activity resumed
// after a pause seen while lit, never a mere change of window focus:
// GuiPlaybackLifecycle::note_window_activation), a play — any road that
// reopens a dead stream:
// the launch gates, the car's Play, the render player's and the score
// viewer's play — and a second press on the lit lamp. No timer.
// The fact is cleared in the one body every reopen runs
// (reopen_stream_if_dead), a refused reopen included. NOT A STANDING MODE
// AND NOT A POWER CONTROL: between the release and its end the device is
// simply absent, and once it ends the stream runs between plays as ruled.
//
// THE TABLET'S IDLE DRAIN IS THIS RUNNING STREAM, KNOWN (architect 2026-09-29,
// closing the power exploration): he closes the app when he is done, and no
// Car Mode lamp, idle timer or power cap is built or re-proposed (RELEASE
// above is none of the three: it idles the car's link for one switch, and the
// stream per play stays ruled out). (A
// step-shaped click at the START of a play, from the render body beginning
// mid-waveform at whatever sample value sits there with no ramp, belongs to the
// render body and not to the device stream, and is untouched here.)
//
// THREADING, above playback.h's own thread model. Three threads touch this
// file:
//   * MAIN owns the stream handle outright — every AAudio call in this file
//     (open, requestStart, getXRunCount, requestStop, close) is made from
//     init/ensure_device_available_for_play/play/stop/shutdown, from
//     reopen_dropped_stream (the settings page's open) and from
//     release_device (requestStop and close) and end_device_release (open
//     and start: the second press and the window's return) and from
//     nowhere else. There is no mutex and none is needed: no other thread
//     reads `stream`.
//   * The DATA CALLBACK thread runs the engine's render body, the trim and
//     the clip, and raises and lowers its own mark (Impl::in_callback,
//     stop()'s fence) — no allocation, no I/O, no locks, no AAudio call.
//   * The ERROR CALLBACK thread writes four atomics — the error, the rate,
//     the latch and the session word's playing bit, a seq_cst fence between
//     the latch and the bit — and logs. It calls NO
//     AAudio stream function, which is Google's own rule and the reason the
//     spike used a detached thread to do its closing; this backend needs no
//     detached thread because it does not close there at all — the next
//     launch press (ensure_device_available_for_play), play() or the
//     settings page's open (reopen_dropped_stream), whichever comes first,
//     closes the dead stream on the main thread and reopens.
//   * THE RELEASE (release_device) is MAIN's alone too: it closes the stream
//     through close_stream after stop()'s fence, and writes the latch and
//     `suppressed` only once AAudioStream_close has joined the callback
//     thread, so no other thread is alive to race those writes.

namespace {

const char* perf_mode_name(int32_t m) {
    switch (m) {
        case AAUDIO_PERFORMANCE_MODE_NONE:         return "NONE";
        case AAUDIO_PERFORMANCE_MODE_POWER_SAVING: return "POWER_SAVING";
        case AAUDIO_PERFORMANCE_MODE_LOW_LATENCY:  return "LOW_LATENCY";
        default:                                   return "?";
    }
}

const char* sharing_mode_name(int32_t m) {
    switch (m) {
        case AAUDIO_SHARING_MODE_EXCLUSIVE: return "EXCLUSIVE";
        case AAUDIO_SHARING_MODE_SHARED:    return "SHARED";
        default:                            return "?";
    }
}

}  // namespace

struct GuiPlayback::Impl {
    // The portable engine (playback_common.h). Everything else in this struct
    // is AAudio's own.
    //
    // THIS BACKEND REPORTS NO LATENCY FIGURE, and after 2026-09-03 there is
    // nothing on the other side of that to record: nothing compensates, the
    // raw predictor runs, and the line leads the sound by the route's own
    // latency (the ruling and its
    // arithmetic are at playback_common.cpp's record above
    // playback_publish_play). What stays worth saying is WHY no figure would
    // be published here even if one were wanted: in the car the tablet plays
    // over Bluetooth, whose link delay is large and variable, and the figures
    // the framework offers (AAudioStream_getTimestamp, its own latency
    // estimate) do not carry it — they are REPORTED AND UNTRUSTWORTHY on that
    // route rather than absent, so any figure would be a guess that is wrong
    // most of the time. On the tablet's own SPEAKER the latency is by contrast
    // stable and reportable (the 10–25 ms class), so a figure exists for one
    // route and not the other, and an answer that depends on where the sound
    // happens to be going is worse than no answer.
    //
    // WHAT THE EYE GETS ON THIS PLATFORM is smaller than the audio lead,
    // because the display lag runs the other way: the painted position is
    // ahead by L_audio and the pixel arrives L_display late, so the error at
    // light is L_audio − L_display — 10–25 ms against SurfaceFlinger's
    // 22–33 ms, roughly −23…+3 ms net. And IN THE CAR IT COSTS NOTHING AT ALL
    // (recorded 2026-09-02): there
    // the render player stands, and under it the waveform scanner is not
    // sampled or painted (main.cpp's pre-paint hook returns above it) — the
    // only moving picture is the player's scrub and its time label (the SCRUB
    // section), neither registered against a waveform.
    GuiPlaybackState state;

    // MAIN THREAD ONLY (the head comment's threading block). `started` is
    // true from the stream's one successful requestStart until the stream is
    // CLOSED, not a per-play bit (the lifecycle block at the head).
    AAudioStream* stream       = nullptr;
    bool          started      = false;
    // init() bound a source AND opened a device — or came up RELEASED (the
    // seated lamp, init's own arm), the stream then reopened at the first
    // press as after a drop. play()/stop() gate on it.
    bool          device_ready = false;
    // THE KEEP-ALIVE SUPPRESSED (architect 2026-11-26; the lifecycle block's
    // RELEASE paragraph): true from release_device until the first reopen
    // attempt (reopen_stream_if_dead, its one clearer, which logs the ender).
    // MAIN THREAD ONLY: one writer of the set (release_device), one of the
    // clear; read by device_released, the lamp's live fact. IT OUTLIVES
    // shutdown() because init() begins with shutdown() and the open's seat
    // runs before init, so the seat's fact must reach init's released arm;
    // across a project switch it is carried by the device key `lit_lamps`
    // (the lamp is the device's), this engine being per project
    // (run_project's own GuiPlayback) and the next one seated afresh.
    bool          suppressed   = false;
    // THE KEY OF THE TRIMMED OUTPUT THIS STREAM STANDS ON (playback.h's THE
    // OUTPUT AND ITS TRIM), empty for any other output. Written at the open
    // (seat_output), cleared at the close; MAIN THREAD ONLY. Read through
    // GuiPlayback::output_key, which answers empty over a dead stream too.
    std::string   output_key;

    // Written by the error callback, read by the main thread. `dead` is the
    // disconnect latch: the stream is finished and only a close-and-reopen can
    // produce sound again.
    std::atomic<bool>    stream_dead{false};
    std::atomic<int32_t> stream_error{0};

    // A DATA CALLBACK IS INSIDE (architect 2026-11-26): stored true, seq_cst,
    // as the callback's first act past its null test, and cleared, seq_cst,
    // at every exit (InCallbackGuard), the whole callback under it — both
    // arms and the clip. Written by the callback thread alone,
    // read by stop()'s wait alone: the quiescence fence, whose proof is
    // stated once at GuiPlayback::stop().
    std::atomic<bool> in_callback{false};

    // THE SESSION'S UNDERRUN FLOOR, main thread only. The stream's own counter
    // is cumulative and monotonic for the stream's life, so what a session is
    // worth is a DIFFERENCE — and the subtrahend has to be the count AT THE
    // LAUNCH, not at the previous stop: the stream stays STARTED between plays
    // and keeps issuing silent callbacks (the lifecycle block at the head of
    // this file), so an underrun in an idle interval — the whole stretch
    // before the first play included — belongs to no session at all and must
    // not be charged to the audio the user just heard.
    //
    // -1 IS NO SESSION STANDING, which is the state between a stop and the
    // next launch and the state a fresh stream opens in. THREE WRITERS: play()
    // stamps the launch's count at its tail, report_xrun_count (stop()'s tail)
    // says the difference and voids it back to -1, and close_stream voids it
    // with the stream the counter belongs to. Diagnostic only: no card, no
    // state, no behaviour reads it.
    int32_t xrun_at_launch = -1;
};

namespace {

// THE CALLBACK'S EXIT MARK (Impl::in_callback; the proof at
// GuiPlayback::stop()): clears the mark, seq_cst, at every exit of
// playback_data_callback past its first act.
struct InCallbackGuard {
    std::atomic<bool>& flag;
    ~InCallbackGuard() { flag.store(false, std::memory_order_seq_cst); }
};

aaudio_data_callback_result_t playback_data_callback(AAudioStream* /*stream*/,
                                                     void* user,
                                                     void* audio_data,
                                                     int32_t num_frames) {
    auto* impl = static_cast<GuiPlayback::Impl*>(user);
    if (!impl) return AAUDIO_CALLBACK_RESULT_STOP;
    // THE MARK, FIRST (stop()'s fence, its proof at GuiPlayback::stop()):
    // stored true before the gate's load below, both seq_cst, and cleared at
    // every exit by the guard.
    impl->in_callback.store(true, std::memory_order_seq_cst);
    const InCallbackGuard guard{impl->in_callback};

    // ONE INTERLEAVED BUFFER, so the two channels are the same base pointer one
    // float apart and the stride is the channel count
    // (playback_write_silence's contract). init refuses a stream that was not
    // granted exactly two channels, so this pair is always the whole buffer.
    float* out = static_cast<float*>(audio_data);
    float* channel_buffers[kPlaybackOutputChannels] = { out, out + 1 };
    const int     channel_count = impl->state.channels;
    const int64_t frames        = static_cast<int64_t>(num_frames);

    // THE GATE is ONE load of the session word (playback_common.h), seq_cst
    // and after the mark's store above — the order stop()'s fence rests on
    // (GuiPlayback::stop()) — and an acquire, as every seq_cst load is:
    // the callback gates on its playing bit and
    // hands that same word to the render body as its terminal's expected
    // value and as the one generation whose command packet the fill may
    // consume — loaded here and nowhere later in the burst, so a stop or a
    // publish after this load changes the word and fails the fill's
    // terminal, the fill renders under its own generation's window
    // regardless, and the next callback acquires and seats the new
    // publication.
    const uint64_t session_word =
        impl->state.session.load(std::memory_order_seq_cst);
    if (!playback_session_playing(session_word)) {
        playback_write_silence(channel_buffers, channel_count,
                               kPlaybackOutputChannels, 0, frames);
        // CONTINUE, never STOP: this arm is what the stream spends most of its
        // life in (the lifecycle block at the head — the stream stays
        // started between plays), and a stopped-by-the-callback stream would
        // both leave the main thread's `started` flag lying about the device
        // and put a restart into the next play. NO SAMPLE OF THE BOUND
        // BUFFER IS READ HERE, which is what a callback that reads the bit
        // down owes stop()'s fence (GuiPlayback::stop()) and what makes an
        // idle stream harmless to a buffer the main thread is about to
        // replace.
    } else {
        playback_render_block(impl->state, session_word, channel_buffers,
                              kPlaybackOutputChannels, frames, channel_count);
        // THE TRIM, ON THE RENDER ARM ALONE (architect 2026-12-29;
        // playback_common.h's head and playback_trim_block): the block the
        // render body just wrote multiplied by the output's playback trim,
        // ahead of the clip. Its body is the portable half's; the silence
        // arm owes it nothing.
        playback_trim_block(impl->state, channel_buffers,
                            kPlaybackOutputChannels, frames, channel_count);
    }
    // THE CLIP, ON BOTH ARMS (playback_common.h's head): every sample of
    // what the arm wrote (the render arm's block the project voice at 0 dB
    // plus the trim) clamped.
    playback_clip_block(channel_buffers, kPlaybackOutputChannels, frames,
                        channel_count);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void playback_error_callback(AAudioStream* /*stream*/, void* user,
                             aaudio_result_t error) {
    auto* impl = static_cast<GuiPlayback::Impl*>(user);
    if (!impl) return;

    // THE DISCONNECT (a headphone or USB DAC pulled, a route change the
    // framework cannot follow). The error code is deliberately NOT switched
    // on: a documented Android bug reports TIMEOUT where DISCONNECTED is
    // meant, so ANY error means the stream is finished.
    //
    // Four atomic writes, one fence and a log line; NO AAudio call, per the
    // head comment's threading rule. Clearing `output_rate` puts the engine
    // in its SUSPENDED state, which is exactly the behaviour playback.h's
    // graph-suspension clause asks for: the render body would emit silence and
    // hold, and cursor() holds at the last audio position instead of
    // extrapolating. Lowering the session word's playing bit makes
    // is_playing() false, so the run loop's next tick reads this as a natural
    // end and tears the scanner down through the product's one stop body. A
    // fill in flight that reaches its natural end after this finds the word
    // changed under its gate's value and abandons its terminal (the word's
    // comment, playback_common.h), so the lowering this arm performs is the
    // one that stands; and the next reopen (the launch press's, play()'s
    // own head or the settings page's open) closes this stream, and play()
    // publishes a fresh generation,
    // so no session is left stranded behind the lowered flag.
    //
    // THE LATCH IS PUBLISHED BEFORE THE BIT IS LOWERED, WITH A seq_cst FENCE
    // BETWEEN (2026-09-01, the disconnect outranking a concurrent publish):
    // play() publishes a fresh playing generation and then re-checks the
    // latch behind its own seq_cst fence, and the two-case argument at that
    // site rests on this order — a publish store here could otherwise land
    // between play()'s dead check and its publish and be OVERWRITTEN by the
    // fresh generation, leaving `stream_dead` true, `output_rate` 0 and the
    // playing bit up forever (the source view's tick has no device fork to
    // notice). With the latch first, whichever thread's fence is earlier in
    // the fences' total order, the other sees its write: play() either sees
    // the latch and lowers the bit it just published, or its publish is
    // ordered before this fetch_and, which lowers it.
    //
    // NOTHING RECOVERS BY ITSELF: no auto-resume, no reconnect timer, no
    // retry. The next LAUNCH PRESS, or the settings page's open before it
    // (reopen_dropped_stream), closes this stream and opens a new one at
    // the new device's own granted rate — the main window's three launch
    // gates through ensure_device_available_for_play, the render player's
    // road through play()'s own head (reopen_stream_if_dead, one body for
    // both). The user presses play again — the same answer the product gives
    // every other rare, loud fault.
    impl->stream_error.store(static_cast<int32_t>(error), std::memory_order_relaxed);
    impl->state.output_rate.store(0, std::memory_order_relaxed);
    impl->stream_dead.store(true, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    impl->state.session.fetch_and(~kSessionPlayingBit, std::memory_order_release);

    std::fprintf(stderr,
        "warptempo_gui: AAudio stream error %d (%s); stream is dead, playback "
        "stopped. Play or Settings reopens the device.\n",
        static_cast<int>(error), AAudio_convertResultToText(error));
}

// START THE STREAM, once per open (the lifecycle block at the head). Idempotent
// on `started`, so the init path's start and play()'s own are one road: a start
// refused at init is logged there and RETRIED at the next play, which owns the
// failure arm (it closes the stream, and the next press's reopen brings a
// fresh one).
bool start_stream(GuiPlayback::Impl& impl) {
    if (impl.started) return true;
    if (!impl.stream) return false;
    // No stream this function can meet is STOPPING: the file's one requestStop
    // is close_stream's, on a stream it is about to close, and the reopen that
    // follows opens a new one — so the state is never waited out here.
    const aaudio_result_t r = AAudioStream_requestStart(impl.stream);
    if (r != AAUDIO_OK) {
        std::fprintf(stderr,
            "warptempo_gui: AAudio requestStart failed (%s); playback "
            "stopped.\n", AAudio_convertResultToText(r));
        return false;
    }
    impl.started = true;
    return true;
}

void close_stream(GuiPlayback::Impl& impl) {
    AAudioStream* s = impl.stream;
    impl.stream = nullptr;
    impl.started = false;
    impl.output_key.clear();
    // Suspended for the engine the moment the device leaves (the error
    // callback's own clause), so a cursor read across the close holds.
    impl.state.output_rate.store(0, std::memory_order_relaxed);
    // THE LATCH IS CLEARED WITH NO STREAM TOO: the released state is the
    // latch over no stream (release_device), and its reopen's close here is
    // what leaves a refused reopen the ordinary dead state — no stream, no
    // latch — as it leaves a drop's.
    impl.stream_dead.store(false, std::memory_order_relaxed);
    impl.stream_error.store(0, std::memory_order_relaxed);
    // The underrun counter belongs to the STREAM: the next one opens at zero
    // and has had no session on it, so the floor goes with this one (the
    // writers' inventory is at the field). Every stream is opened onto a
    // closed or never-opened Impl — init() shuts down first and the
    // dead-stream reopen closes ahead of its open — so this is the whole seed
    // a fresh stream needs.
    impl.xrun_at_launch = -1;
    if (!s) return;
    // THE FILE'S ONE requestStop call, and it is here because the stream is
    // being CLOSED (shutdown, the dead-stream reopen, or RELEASE,
    // release_device) — never between plays. The
    // close is the stronger fence anyway: it blocks until the callback thread
    // is gone, which is what makes it safe on a stream this function may be
    // stopping while a callback is mid-flight.
    AAudioStream_requestStop(s);
    AAudioStream_close(s);  // blocks until the callback thread is gone
}

// THE PROCESS'S TWO ASKS (GuiPlayback::set_output_asks, their one writer;
// main thread only).
GuiPlayback::OutputAsks g_output_asks;

// THE OUTPUT ASKED AND ITS TRIM SEATED (playback.h's THE OUTPUT AND ITS
// TRIM), at every open, between the open and the start: no callback of this
// stream has run and the last one's thread is joined, so the applied gain is
// leveled with the one seated and the stream's first block is flat at it.
// AN ID THE PLATFORM DOES NOT LIST AT THE OPEN IS AN UNTRIMMED STREAM FOR ITS
// LIFE: the ask is the open's alone, so an output listed later is met at the
// next open.
//
// THE ONE LINE IT SAYS IS THE OPEN'S PERMANENT DIAGNOSTIC (architect
// 2026-12-29): what the platform handed the app of this output — its type by
// name, its address exactly as given, quoted — the key derived or why there
// is none, and the trim seated. It is what shows whether a system masks the
// address the way the key's owner expects (device_config.h's THE OUTPUT'S
// KEY).
void seat_output(GuiPlayback::Impl& impl, int32_t device_id) {
    const GuiAudioOutput output = g_output_asks.output
                                      ? g_output_asks.output(device_id)
                                      : GuiAudioOutput{};
    impl.output_key = output.bluetooth
                          ? playback_output_key_of_address(output.address)
                          : std::string{};
    const int tenths = !impl.output_key.empty() && g_output_asks.trim
                           ? g_output_asks.trim(impl.output_key)
                           : 0;
    playback_set_trim(tenths);
    playback_level_trim(impl.state);

    const char* key = !impl.output_key.empty() ? impl.output_key.c_str()
                      : !output.listed ? "none (the platform lists no such output)"
                      : !output.bluetooth ? "none (no Bluetooth output)"
                                          : "none (no address of the known form)";
    std::fprintf(stderr,
        "warptempo_gui: Audio output: deviceId=%d, type=%s, address='%s', "
        "key=%s, trim=%s dB\n",
        static_cast<int>(device_id),
        output.listed ? output.type.c_str() : "unknown",
        output.address.c_str(), key, format_playback_trim(tenths).c_str());
}

// Open one output stream and publish its GRANTED rate as the engine's output
// rate. EVERY SETTER IS A REQUEST: the rate, the performance mode and the
// sharing mode are all asked for and read back, and only the format and the
// channel count are load-bearing enough to refuse over — the render body
// writes interleaved stereo floats and has no other shape.
bool open_stream(GuiPlayback::Impl& impl) {
    AAudioStreamBuilder* builder = nullptr;
    aaudio_result_t r = AAudio_createStreamBuilder(&builder);
    if (r != AAUDIO_OK || builder == nullptr) {
        std::fprintf(stderr,
            "warptempo_gui: AAudio stream builder failed (%s); "
            "playback disabled.\n", AAudio_convertResultToText(r));
        return false;
    }

    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    // SHARED, not EXCLUSIVE: exclusive mode is refused outright on the USB
    // path and invites extra disconnects everywhere, and it buys nothing the
    // engine can use.
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    // LOW_LATENCY is a REQUEST and the granted mode is logged below. It costs
    // nothing when refused (the framework falls back to NONE) and shortens the
    // gap between a play() and its first sound when granted, which is the
    // whole feel of auditioning an edit.
    AAudioStreamBuilder_setPerformanceMode(builder,
                                           AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(builder, kPlaybackOutputChannels);
    // UNSPECIFIED, and the granted rate becomes output_rate: asking for 44100
    // on 48 k hardware only moves the resample into the framework, where it is
    // neither ours to reason about nor better than the render body's own.
    AAudioStreamBuilder_setSampleRate(builder, AAUDIO_UNSPECIFIED);
    AAudioStreamBuilder_setDeviceId(builder, AAUDIO_UNSPECIFIED);
    AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_MEDIA);
    AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_MUSIC);
    AAudioStreamBuilder_setDataCallback(builder, playback_data_callback, &impl);
    AAudioStreamBuilder_setErrorCallback(builder, playback_error_callback, &impl);

    AAudioStream* stream = nullptr;
    r = AAudioStreamBuilder_openStream(builder, &stream);
    AAudioStreamBuilder_delete(builder);
    if (r != AAUDIO_OK || stream == nullptr) {
        std::fprintf(stderr,
            "warptempo_gui: AAudio openStream failed (%s); playback disabled.\n",
            AAudio_convertResultToText(r));
        return false;
    }

    const int32_t        rate     = AAudioStream_getSampleRate(stream);
    const int32_t        chans    = AAudioStream_getChannelCount(stream);
    const aaudio_format_t format  = AAudioStream_getFormat(stream);
    if (rate <= 0 || chans != kPlaybackOutputChannels ||
        format != AAUDIO_FORMAT_PCM_FLOAT) {
        std::fprintf(stderr,
            "warptempo_gui: AAudio granted an unusable stream "
            "(rate=%d, channels=%d, format=%d; wanted PCM_FLOAT stereo at any "
            "rate); playback disabled.\n",
            static_cast<int>(rate), static_cast<int>(chans),
            static_cast<int>(format));
        AAudioStream_close(stream);
        return false;
    }

    // Two bursts of buffering. One burst underruns on any scheduling hiccup;
    // more than two buys latency the audition does not want.
    const int32_t burst = AAudioStream_getFramesPerBurst(stream);
    if (burst > 0) AAudioStream_setBufferSizeInFrames(stream, burst * 2);

    impl.stream  = stream;
    impl.started = false;
    impl.stream_dead.store(false, std::memory_order_relaxed);
    impl.stream_error.store(0, std::memory_order_relaxed);
    impl.state.output_rate.store(static_cast<uint32_t>(rate),
                                 std::memory_order_relaxed);

    // getHardwareSampleRate is API 34 and minSdk here is 30, so it is a WEAK
    // reference behind __builtin_available (the build passes
    // -D__ANDROID_UNAVAILABLE_SYMBOLS_ARE_WEAK__, without which a newer symbol
    // is a hard build error no guard can open). Its delta from the granted
    // rate is exactly how much framework resampling is happening UNDER the
    // render body's own — worth knowing in the log, worth nothing if absent.
    int32_t hardware_rate = -1;
    if (__builtin_available(android 34, *)) {
        hardware_rate = AAudioStream_getHardwareSampleRate(stream);
    }

    std::fprintf(stderr,
        "warptempo_gui: Audio backend: AAudio, output_sample_rate=%d, "
        "source_sample_rate=%d, channels=%d\n",
        static_cast<int>(rate), impl.state.source_rate,
        static_cast<int>(chans));
    std::fprintf(stderr,
        "warptempo_gui: AAudio granted: burst=%d, buffer=%d, perf=%s, "
        "sharing=%s, deviceId=%d, hwRate=%d\n",
        static_cast<int>(burst),
        static_cast<int>(AAudioStream_getBufferSizeInFrames(stream)),
        perf_mode_name(AAudioStream_getPerformanceMode(stream)),
        sharing_mode_name(AAudioStream_getSharingMode(stream)),
        static_cast<int>(AAudioStream_getDeviceId(stream)),
        static_cast<int>(hardware_rate));
    seat_output(impl, AAudioStream_getDeviceId(stream));
    return true;
}

// THE DEAD-STREAM REOPEN, ONE BODY FOR TWO CALLERS (the disconnect rule at the
// error callback): a dead stream is closed and a dead or null one reopened
// HERE, on the main thread, at the new device's own granted rate. Answers
// whether a stream stands after it. Called at the head of the one launch road
// (launch_window, which play() and play_loop() both forward to) — the
// render player's road, which reaches play() with no gate ahead of it — and
// by ensure_device_started, the body of ensure_device_available_for_play, the
// reopen at the press (architect 2026-09-02), whose callers are inventoried
// once at its declaration (playback.h: the launch gates and the car's Play),
// of reopen_dropped_stream, the settings page's open (architect 2026-12-29),
// and of end_device_release, the release's own ends: before
// it the gates READ the latch ahead of play() and so never let play() reopen,
// leaving the tablet mute behind the card after every route drop. A failed
// reopen leaves playback disabled until the next press — no retry, no timer —
// and, with `device_ready` still true, is exactly the "no stream standing"
// shape device_unavailable reads.
// IT ENDS A RELEASE (architect 2026-11-26; the lifecycle block's RELEASE
// paragraph): the one body every reopen runs — the play's (launch_window's
// head), the press's (ensure_device_started: the launch gates, the car's
// Play) and the release's own two ends (the return and the
// second press, GuiPlayback::end_device_release) — so `suppressed` is
// cleared HERE, at the attempt, and the lamp cannot outlive it: a refused
// open ends the suppression too (the user ended it) and leaves the ordinary
// dead state. `ender` names the road in the one logcat line said at that
// clear (the car test's evidence). The released state is the latch over no
// stream (release_device), so the dead arm below takes it as a drop's: the
// close (a no-op on the null stream but for the latch it clears), the open.
bool reopen_stream_if_dead(GuiPlayback::Impl& impl, const char* ender) {
    if (impl.suppressed) {
        impl.suppressed = false;
        std::fprintf(stderr,
            "warptempo_gui: Sound device release ended by %s; reopening the "
            "stream, the keep-alive with it.\n", ender);
    }
    if (impl.stream_dead.load(std::memory_order_acquire)) {
        close_stream(impl);
    }
    if (!impl.stream && !open_stream(impl)) return false;
    return true;
}

// THE PLAY'S ENDER WORD (reopen_stream_if_dead's `ender`): every reopen at a
// launch or a car's Play.
constexpr const char* kReleaseEndedByPlay = "a play";
// THE SETTINGS PAGE'S WORD, never said: its reopen runs over no release
// (GuiPlayback::reopen_dropped_stream).
constexpr const char* kReopenedByPage = "the settings page";

// THE PRESS'S REOPEN AND ITS START, ONE BODY (the contract at
// ensure_device_available_for_play, whose body this is): the press's road,
// the settings page's (reopen_dropped_stream) and the release's two ends
// (end_device_release) share it, differing in the ender word alone.
bool ensure_device_started(GuiPlayback::Impl& impl, const char* ender) {
    if (!impl.device_ready) return false;
    reopen_stream_if_dead(impl, ender);
    // A null stream (the reopen just failed) takes this arm too: start_stream
    // answers false on it and close_stream closes nothing there.
    if (!start_stream(impl)) {
        close_stream(impl);
        return false;
    }
    return !(impl.stream_dead.load(std::memory_order_acquire) ||
             impl.stream == nullptr);
}

// THE UNDERRUN COUNT, SAID ONCE PER SESSION THAT HAD ONE (architect
// 2026-09-02). AAudio's own counter is the only
// evidence this backend has that its buffer — burst × 2, one burst of slack —
// lost a callback to a scheduling hiccup, and until now nothing read it: an
// underrun on this platform was simply an audible tick nobody could account
// for afterwards. So stop() reads it at the tail of its fence, once the
// callback has quiesced and the figure has stopped moving, and prints ONE
// stderr line — which on this backend IS a logcat line, every diagnostic
// going down the redirected fd the log pump drains (platform_android.cpp's
// logcat sink) — WHEN THE SESSION LOST SOMETHING, so a clean session says
// nothing at all.
//
// THE SESSION IS THE INTERVAL FROM THE LAUNCH TO THIS STOP, and that is what
// the launch floor buys (xrun_at_launch, the field's own contract): the stream
// runs and callbacks silence between plays, so subtracting the PREVIOUS STOP's
// figure instead would charge every idle underrun — and the whole interval
// before the first play — to the audio the user just heard. The
// stream-lifetime figure rides in the same line, unsubtracted, because it is
// the one number that says whether this device drops frames at all.
//
// A DIAGNOSTIC AND NOTHING MORE: no notification card, no line on screen, no
// engine behaviour. An underrun is already audible, and the product cannot
// grow the buffer without giving up the LOW_LATENCY mode the car's transport
// wants — so the honest answer is to be able to name what happened, not to
// react to it. A negative return (the call unimplemented on a path, an
// invalid stream) is not a count and is dropped.
//
// THE LINE IS SAID because this stream is inside a tablet the app is the only
// window onto: nothing else reports its xruns.
void report_xrun_count(GuiPlayback::Impl& impl) {
    if (!impl.stream) return;
    // NO SESSION STANDING — a stop with no launch since the last one, or since
    // the stream opened. There is nothing to charge, and the idle stream's own
    // underruns are exactly what must not be said here.
    if (impl.xrun_at_launch < 0) return;
    const int32_t count   = AAudioStream_getXRunCount(impl.stream);
    const int32_t session = count - impl.xrun_at_launch;
    // THE SESSION ENDS HERE whatever the figure, so the floor is voided before
    // the report: a second stop with no play between it and this one says
    // nothing, rather than re-saying this session under a stale floor.
    impl.xrun_at_launch = -1;
    // The counter only ever RISES for a live stream and the floor is never
    // negative (play()'s own clamp), so one test covers the clean session and
    // the non-count alike: a difference at or below zero is either no news or
    // a negative return — the call unimplemented on a path, an invalid stream.
    if (session <= 0) return;
    std::fprintf(stderr,
        "warptempo_gui: AAudio underruns: %d this session, %d since the "
        "stream opened\n",
        static_cast<int>(session), static_cast<int>(count));
}

}  // namespace

GuiPlayback::GuiPlayback() : impl_(std::make_unique<Impl>()) {}
GuiPlayback::~GuiPlayback() { shutdown(); }

bool GuiPlayback::init(int sample_rate, int channels, const float* samples,
                       int64_t total_frames, int64_t domain_offset) {
    shutdown(); // idempotent

    if (!playback_bind_and_validate(impl_->state, sample_rate, channels,
                                    samples, total_frames, domain_offset)) {
        return false;
    }
    // THE OPEN WITH RELEASE SEATED LIT (architect 2026-11-26: the sticky
    // lamp, seated before this init by GuiInputHandler::seat_lit_lamps,
    // which reaches release_device while no device stands): the engine
    // comes up IN THE RELEASED STATE — bound, `device_ready`, NO STREAM
    // OPENED, the latch up over no stream exactly as release_device leaves
    // it — so nothing streams until the first of
    // the release's three ends reopens through reopen_stream_if_dead, and
    // every launch gate meets the state as it meets a drop. shutdown()
    // above leaves `suppressed` standing; nothing runs, so this thread
    // writes the latch alone.
    if (impl_->suppressed) {
        impl_->device_ready = true;
        impl_->stream_dead.store(true, std::memory_order_release);
        std::fprintf(stderr,
            "warptempo_gui: Sound device released at the open: no stream "
            "opened until a play, the app's return or a second press.\n");
        return true;
    }
    if (!open_stream(*impl_)) {
        playback_clear_binding(impl_->state);
        return false;
    }
    impl_->device_ready = true;
    // STARTED AT OPEN, so the stream's one start happens here — at launch,
    // under no audition — instead of at the first play (the lifecycle block at
    // the head of this file). The result is deliberately not read: a refused
    // start has already logged, playback is not disabled by it, and play()'s
    // own start arm retries and owns the failure road.
    start_stream(*impl_);
    return true;
}

void GuiPlayback::play(int64_t start_sample, int64_t end_sample) {
    launch_window(start_sample, end_sample, kPlaybackNoLoop);
}

void GuiPlayback::play_loop(int64_t start_sample, int64_t end_sample,
                            int64_t loop_begin) {
    launch_window(start_sample, end_sample, loop_begin);
}

bool GuiPlayback::consume_loop_wrap() {
    if (!impl_) return false;
    return playback_consume_loop_wrap(impl_->state);
}

// The one launch road behind both faces (the contract at playback.h): the
// head check, the publish and the post-publish race check below are written
// once here, and the two faces differ in the packet's third word alone.
void GuiPlayback::launch_window(int64_t start_sample, int64_t end_sample,
                                int64_t loop_begin) {
    if (!impl_->device_ready) return;

    // THE HEAD CHECK: a dead stream closed and reopened (reopen_stream_if_dead,
    // the one body the launch press's ensure_device_available_for_play also
    // calls). It stays here even though the main window's gates have already
    // run it at the press — the render player's and the score viewer's play
    // roads have no gate ahead of this call, and the two-case argument below
    // rests on this check standing at the head. A failed reopen returns
    // silently: the main window's gates have carded, and each player reads
    // device_unavailable right after this call returns, in the launching
    // call itself, resting the launch paused under its card
    // (GuiRenderPlayer::rest_if_launch_refused,
    // GuiScoreViewer::rest_at_refused_launch; architect 2026-11-26).
    if (!reopen_stream_if_dead(*impl_, kReleaseEndedByPlay)) return;

    // Publish FIRST, start SECOND: the command packet and the session word
    // that releases it are what the callback's acquire gate is waiting to
    // see, and a refused range must not spin the device up at all. The main
    // thread's window mirror, its cursor and the launch anchor — the publish
    // instant, nothing waiting on a seat — are predictor state the callback
    // never reads; a fill consumes only the packet its own generation
    // qualifies.
    if (!playback_publish_play(impl_->state, start_sample, end_sample,
                               loop_begin))
        return;

    // THE DISCONNECT OUTRANKS THE PUBLISH (2026-09-01). The dead check at the
    // head of this call and the publish just above are two steps, and the
    // error callback can run between them: its lowering of the playing bit
    // would then be OVERWRITTEN by the fresh generation the publish stored,
    // leaving the latch true, the rate 0 and the bit up on a stream that
    // will never call back — the scanner live forever at the held cursor.
    // So the latch is asked AGAIN here, behind a seq_cst fence, and the
    // error callback stores the latch BEFORE its fetch_and behind a fence of
    // its own. TWO CASES, by the fences' total order: (1) this fence precedes
    // the callback's — then the publish store, sequenced before this fence,
    // is what the callback's fetch_and (sequenced after its fence) modifies,
    // and it lowers the bit this publish set; (2) the callback's fence
    // precedes this one — then the latch store, sequenced before the
    // callback's fence, is visible to this load, and the bit is lowered
    // here. Either way the published bit comes down, and the road taken is
    // the failed start's own: lower the bit, close the dead stream, and the
    // next press reopens. THE THIRD LEG, which the fences do not cover: the
    // callback stores the latch, fences, and is preempted BEFORE its
    // fetch_and while this call sees the latch at its head, closes, reopens
    // and publishes the fresh generation — the late fetch_and would then
    // lower the NEW session's bit. What excludes it is close_stream's
    // AAudioStream_close, which returns only after the callback thread has
    // left (the error callback runs on that thread — the header's own rule
    // that it may call neither requestStop nor close is the self-join it
    // would be), so the delayed fetch_and has landed before the close
    // returns, and so before the reopen and the publish.
    std::atomic_thread_fence(std::memory_order_seq_cst);
    if (impl_->stream_dead.load(std::memory_order_acquire)) {
        impl_->state.session.fetch_and(~kSessionPlayingBit,
                                       std::memory_order_release);
        close_stream(*impl_);
        return;
    }

    // ORDINARILY A NO-OP, and that is the point of the lifecycle: the
    // stream was started at open and has been running ever since, so an
    // ordinary play requests no start. Two paths still arrive here
    // with a stopped stream and are started by this call — the reopen just
    // above (the head's, or the launch press's a moment earlier) and an init
    // whose own start was refused — and a refusal here disables the device
    // until the next press reopens it.
    if (!start_stream(*impl_)) {
        impl_->state.session.fetch_and(~kSessionPlayingBit,
                                       std::memory_order_release);
        close_stream(*impl_);
        return;
    }

    // THE SESSION'S UNDERRUN FLOOR, stamped at the publish's own tail because
    // a launch's session begins here: the stream has been running and
    // callbacking since the last stop, and the underruns of that idle
    // interval are not the audio about to be heard (report_xrun_count, above,
    // is the one reader). EVERY PUBLISH RE-STAMPS IT, a republish over a live
    // session included — the console's seek (GuiPlaybackLifecycle::
    // seek_live_session_by, architect 2026-11-20) and the render player's
    // live reseek — so the stop's underrun line counts from the LAST publish,
    // not from the play's launch. The stream stands here — start_stream
    // answered true — and a negative return is not a count, so the floor
    // takes zero and the report's own compare drops the pair.
    const int32_t at_launch = AAudioStream_getXRunCount(impl_->stream);
    impl_->xrun_at_launch = at_launch > 0 ? at_launch : 0;
}

void GuiPlayback::resync_predictor() {
    if (!impl_) return;
    playback_resync_predictor(impl_->state);
}

// THE OUTPUT'S ASKS, ITS KEY AND THE PAGE'S REOPEN (the contracts at
// playback.h).
void GuiPlayback::set_output_asks(OutputAsks asks) {
    g_output_asks = std::move(asks);
}

std::string GuiPlayback::output_key() const {
    return device_unavailable() ? std::string{} : impl_->output_key;
}

void GuiPlayback::reopen_dropped_stream() {
    if (!impl_ || impl_->suppressed) return;
    if (!device_unavailable()) return;
    (void)ensure_device_started(*impl_, kReopenedByPage);
}

// THE TRIM'S SEAT (the contract at playback.h): the portable half's, whole.
void GuiPlayback::set_trim(int tenths) { playback_set_trim(tenths); }

void GuiPlayback::stop() {
    if (!impl_->device_ready) return;
    // THE DEVICE IS NOT TOUCHED HERE: the stream keeps running and the
    // project voice keeps writing silence, which is the whole of the
    // lifecycle at the head of this file.
    // Lower the playing bit, keeping the generation (the session word's
    // comment, playback_common.h: a fill in flight can commit no terminal
    // once this has landed — its exchange expects exactly the word its gate
    // acquired, playing bit up, and this fetch_and changed that word) — then
    // THE QUIESCENCE FENCE below. Then, with no callback in the render arm,
    // the session's UNDERRUN COUNT is said if the session lost anything since
    // play() stamped its floor (report_xrun_count, above — a logcat line and
    // nothing else).
    //
    // THE QUIESCENCE FENCE WAITS ONLY ON OUR OWN CODE (architect 2026-11-26:
    // "stop() waits only while our own callback is inside, never for the
    // device to call again"). The data callback marks itself inside
    // (Impl::in_callback): stored true, seq_cst, as its first act, and
    // cleared, seq_cst, at every exit (InCallbackGuard); its gate's one load
    // of the session word is seq_cst and follows that store. Here the
    // lowering is seq_cst and the mark is loaded, seq_cst, after it, the wait
    // yielding while it reads true. THE PROOF, stated here once (every other
    // site cites this one):
    //  (a) NO CALLBACK IS IN THE RENDER ARM WHEN stop() RETURNS, AND NONE
    //      ENTERS IT UNTIL THE NEXT PUBLISH. Four seq_cst operations stand
    //      in one total order: the callback's mark store, then its word load;
    //      this lowering, then the mark load below. Either the callback's
    //      word load follows the lowering — it reads the bit down (the only
    //      writes that raise the bit are this thread's own publishes, each
    //      sequenced before this stop or after it), takes the silence arm and
    //      reads no sample of the bound buffer — or it precedes the lowering,
    //      so its mark store precedes the mark load, which reads that store
    //      or a later write of the mark — that callback's own clear or a
    //      later callback's write — so by the time the load reads false that
    //      callback has left. A session the terminal ended is the second
    //      case: its callback read the bit up, so its load precedes this
    //      fetch_and, which writes the word whatever bit it finds.
    //  (b) WHAT A FILL DID IS ORDERED BEFORE WHAT THE CALLER DOES NEXT. The
    //      exit's clear is seq_cst, so the false the mark load reads is the
    //      clear of the last callback whose mark store preceded that load
    //      (or the mark's first false, no callback ever inside), and the load
    //      synchronizes with it: every read and store that fill and every
    //      fill before it made — the samples, the cursor, the cycle stamp,
    //      the wrap count, a terminal, the audio-thread-private window —
    //      happens before stop() returns, so before anything the caller
    //      mutates after it. THIS IS WHAT rebind_buffer, THE BUFFER'S FREE AND
    //      THE WRAP COUNT'S LEVEL REST ON (playback_rebind_buffer;
    //      playback_publish_play's THE WRAP COUNT A SESSION STARTS FROM).
    //  (c) THE WAIT IS MADE ONLY OF OUR OWN CALLBACKS' RUNTIMES. The
    //      callback makes no blocking call — no lock, no allocation, no I/O,
    //      no AAudio call (the head's THREADING block) — so each raising of
    //      the mark lasts one callback's own runtime. The wait ends at the
    //      first load that finds no callback inside; a load can find the
    //      NEXT callback inside (it entered after the lowering, reads the
    //      bit down and touches no sample, but its mark is up), so
    //      back-to-back callbacks can each add their own runtime — ordinarily
    //      the wait is one callback's or none. NO FUTURE CALLBACK IS NEEDED
    //      TO END THE FENCE, AND NO STATE OF THE DEVICE CAN EXTEND IT: a
    //      stream that stops calling leaves the mark down and the fence ends
    //      at once, as it does over a dead stream or none. THE CLAIM IS THE
    //      FENCE'S ALONE: after it stop() reads the session's underrun count
    //      (report_xrun_count, AAudioStream_getXRunCount on the stream
    //      handle), a device call, which on the Legacy path takes
    //      AudioTrack's own lock and so can wait in a stall — accepted with
    //      the device worker's removal (android_notes.md §11.4b; architect
    //      2026-11-26). The evidence: the car's
    //      stalls of 2026-11-26, the stream STARTED and its data callback
    //      uncalled until Android's Bluetooth stack gave the car up, 15 s
    //      after its unanswered request; the old fence waited 10 s inside
    //      one and froze the screen, and inside another the stop request and
    //      the close answered in 2 ms (the tablet's logs of that day,
    //      android_notes.md §11.4; architect 2026-11-26).
    //  (d) THE MARK IS ONE BOOL BECAUSE AT MOST ONE STREAM'S DATA CALLBACK
    //      THREAD EXISTS AT A TIME: every reopen closes before it opens
    //      (init's shutdown; reopen_stream_if_dead opens only over no
    //      stream, its dead arm closing first), and AAudioStream_close
    //      returns only once the callback thread has left, its last clear
    //      landed. The ERROR callback's thread touches no sample and is not
    //      marked.
    impl_->state.session.fetch_and(~kSessionPlayingBit,
                                   std::memory_order_seq_cst);
    while (impl_->in_callback.load(std::memory_order_seq_cst))
        std::this_thread::yield();
    report_xrun_count(*impl_);
}

bool GuiPlayback::is_playing() const {
    return playback_is_playing(impl_->state);
}

// THE THREE WAYS THIS DEVICE CANNOT SOUND (contract at the declaration), and
// they are one answer because they are one fact to the consumer:
//  - `device_ready` false — init() never opened a stream at all, or shutdown()
//    has closed it; play() is its documented silent no-op;
//  - the error callback's `stream_dead` latch — a device that went away under
//    a running stream (a headphone pulled, a Bluetooth route dropped), or the
//    latch RELEASE raises over the stream it closed (release_device);
//  - no stream standing with `device_ready` still true — what a REFUSED REOPEN
//    leaves behind: the reopen (reopen_stream_if_dead, at a launch press,
//    at play()'s head or at the settings page's open) closes a dead stream
//    (clearing the latch) and returns
//    when nothing can be opened. That is the same lost device one step later.
// Answering false on any of them would let the render player's tick read the
// silence as a natural end and walk the folder with nothing to play it on.
// A READ ONLY (contract at the declaration): the reopen is the press's, below.
bool GuiPlayback::device_unavailable() const {
    if (!impl_ || !impl_->device_ready) return true;
    return impl_->stream_dead.load(std::memory_order_acquire) ||
           impl_->stream == nullptr;
}

// THE PRESS'S REOPEN AND ITS START (contract at the declaration; architect
// 2026-09-02): the head of play(), hoisted to the launch gates so a dead
// stream is reopened where the main window asks its device question instead
// of read and carded.
// THE QUESTION IS STARTABILITY, NOT EXISTENCE: a stream OBJECT standing is
// not a device that will sound. A freshly reopened stream has `started`
// false, and an init whose own start was refused leaves a non-null unstarted
// one — neither of which device_unavailable can see, since it reads the latch,
// `device_ready` and the null stream alone. If this member answered on the
// object alone, play() would take the start attempt AFTER its publish, and a
// refused start there lowers the playing bit and closes the stream while
// launch_playback_window has already seeded and damaged the scanner and
// returned true: no card, and the next tick reads the lowered bit as a
// natural end and tears the scanner down — a silent false launch, repeatable.
// So the transition happens HERE, before the gate answers: start_stream is
// idempotent on `started`, so a stream already running (the ordinary play)
// takes no start request, and only the two stopped paths — this reopen
// and init's refused start — actually request one. A refusal closes the
// stream and answers false, which is the card's own condition.
// The reopened stream's start (the lifecycle block at the head of this file)
// happens at the launch press, microseconds ahead of play()'s; a render
// player's Play, which has no gate, reaches the same reopen and start in
// play() itself.
// The answer is device_unavailable's terms tested AFTER the reopen, directly
// (ensure_device_started) — the
// latch cleared by close_stream, the stream standing or not — so the gates
// card exactly when nothing can be opened. A device that never came up
// (`device_ready` false) is not opened by a press: init's failure logged its
// line, play() is the documented silent no-op, and this answers false at once
// as the read does. The error callback may still fire between this reopen and
// play()'s publish; play()'s own head check and its post-publish fence answer
// that, unchanged.
// The body is ensure_device_started's (above), shared with the settings
// page's open and the release's two ends; this road's ender word is the play's.
bool GuiPlayback::ensure_device_available_for_play() {
    if (!impl_) return false;
    return ensure_device_started(*impl_, kReleaseEndedByPlay);
}

// RELEASE (contract at the declaration; the lifecycle block's RELEASE
// paragraph at the head of this file). THE SEQUENCE, ALL ON MAIN:
//   1. stop() — the playing bit lowered and THE FENCE (its proof at
//      GuiPlayback::stop()), so no callback is inside the bound buffer when
//      it returns, however the device stands; the session's underrun line
//      said as at any stop;
//   2. close_stream — the file's one requestStop and AAudioStream_close,
//      which returns only once the callback thread has left (the same close
//      shutdown() and the dead-stream reopen use): the handle is freed with
//      no callback alive, the error callback's included;
//   3. the latch raised over no stream — the drop's state for every reader:
//      device_unavailable true, stream_dead true, `output_rate` 0
//      (close_stream's), the playing bit down (stop's) — and `suppressed`.
// Over a stream already dead or absent (a drop, a refused reopen) the same
// three run, the close closing what stands. With no device standing yet
// (the open's seat, ahead of init: GuiInputHandler::seat_lit_lamps calls this
// directly, a seat and no toggle) only the fact is set, and init comes up
// released. ALREADY RELEASED, it does nothing — the seat's no-op and the
// reason the seat can call it unconditionally on a lit word.
void GuiPlayback::release_device() {
    if (!impl_ || impl_->suppressed) return;
    if (impl_->device_ready) {
        stop();
        close_stream(*impl_);
        impl_->stream_dead.store(true, std::memory_order_release);
        std::fprintf(stderr,
            "warptempo_gui: Sound device released: stream closed, the "
            "keep-alive suppressed until a play, the app's return or a "
            "second press.\n");
    }
    impl_->suppressed = true;
}

// THE RELEASE'S OWN TWO ENDS (contract at the declaration): the press's
// reopen and start with the end's word, no play.
bool GuiPlayback::end_device_release(GuiDeviceReleaseEnd why) {
    if (!impl_ || !impl_->suppressed) return false;
    return ensure_device_started(
        *impl_, why == GuiDeviceReleaseEnd::Return ? "the app's return"
                                                   : "a second press");
}

// The lamp's live fact (contract at the declaration).
bool GuiPlayback::device_released() const {
    return impl_ && impl_->suppressed;
}

// THE FACE'S READ (contract at the declaration): the first of
// device_unavailable's three ways alone — init never opened a stream, or
// shutdown() closed it. The latch and the null stream are what a launch press
// reopens, so a face that counted them would grey a button whose press plays.
bool GuiPlayback::device_absent() const {
    return !impl_ || !impl_->device_ready;
}

int64_t GuiPlayback::cursor() const {
    if (!impl_) return 0;
    return playback_cursor(impl_->state);
}

GuiPlaybackPosition GuiPlayback::position_at(int64_t at_ns) const {
    if (!impl_) return GuiPlaybackPosition{};
    return playback_position_at(impl_->state, at_ns);
}

int64_t GuiPlayback::domain_begin() const {
    if (!impl_) return 0;
    return playback_domain_begin(impl_->state);
}

int64_t GuiPlayback::domain_end() const {
    if (!impl_) return 0;
    return playback_domain_end(impl_->state);
}

void GuiPlayback::rebind_buffer(const GuiBoundAudio& buffer) {
    if (!impl_) return;
    playback_rebind_buffer(impl_->state, buffer);
}

void GuiPlayback::shutdown() {
    if (!impl_) return;
    impl_->state.session.fetch_and(~kSessionPlayingBit,
                                   std::memory_order_relaxed);
    close_stream(*impl_);  // stops and joins the callback thread
    impl_->device_ready = false;
    playback_clear_binding(impl_->state);
}
