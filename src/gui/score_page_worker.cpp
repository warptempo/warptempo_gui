#include "score_page_worker.h"

#include <android/bitmap.h>
#include <android/imagedecoder.h>
#include <cairo/cairo.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>

namespace {

using Clock = std::chrono::steady_clock;

double ms_between(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

// THE DECODER'S OWN REASON: a result code's name as the NDK's header spells
// it, the very string AImageDecoder_resultToString answers (AOSP's
// native/graphics/jni/imagedecoder.cpp), spelled here because that call is
// API 31 and the build's floor is 30.
const char* decoder_result_name(int result) {
    switch (result) {
    case ANDROID_IMAGE_DECODER_SUCCESS:
        return "ANDROID_IMAGE_DECODER_SUCCESS";
    case ANDROID_IMAGE_DECODER_INCOMPLETE:
        return "ANDROID_IMAGE_DECODER_INCOMPLETE";
    case ANDROID_IMAGE_DECODER_ERROR:
        return "ANDROID_IMAGE_DECODER_ERROR";
    case ANDROID_IMAGE_DECODER_INVALID_CONVERSION:
        return "ANDROID_IMAGE_DECODER_INVALID_CONVERSION";
    case ANDROID_IMAGE_DECODER_INVALID_SCALE:
        return "ANDROID_IMAGE_DECODER_INVALID_SCALE";
    case ANDROID_IMAGE_DECODER_BAD_PARAMETER:
        return "ANDROID_IMAGE_DECODER_BAD_PARAMETER";
    case ANDROID_IMAGE_DECODER_INVALID_INPUT:
        return "ANDROID_IMAGE_DECODER_INVALID_INPUT";
    case ANDROID_IMAGE_DECODER_SEEK_ERROR:
        return "ANDROID_IMAGE_DECODER_SEEK_ERROR";
    case ANDROID_IMAGE_DECODER_INTERNAL_ERROR:
        return "ANDROID_IMAGE_DECODER_INTERNAL_ERROR";
    case ANDROID_IMAGE_DECODER_UNSUPPORTED_FORMAT:
        return "ANDROID_IMAGE_DECODER_UNSUPPORTED_FORMAT";
    case ANDROID_IMAGE_DECODER_FINISHED:
        return "ANDROID_IMAGE_DECODER_FINISHED";
    case ANDROID_IMAGE_DECODER_INVALID_STATE:
        return "ANDROID_IMAGE_DECODER_INVALID_STATE";
    default:
        return "an unnamed result";
    }
}

// THE FILE'S ROAD, the head's steps; a failure prints its one line and
// answers no gray. `r` carries the work.
void decode_fit_page(const GuiScorePageJob& job, GuiScorePageResult& r) {
    const auto fail = [&](const std::string& words) {
        std::fprintf(stderr,
                     "warptempo_gui: Score page '%s' did not decode: %s\n",
                     job.file.string().c_str(), words.c_str());
    };
    const auto refused = [&](const char* step, int result) {
        fail(std::string("the platform's decoder refused its ") + step +
             " (" + decoder_result_name(result) + ")");
    };
    const Clock::time_point t0 = Clock::now();
    std::ifstream f(job.file, std::ios::binary);
    if (!f) return fail("could not open it");
    const std::string bytes{std::istreambuf_iterator<char>(f),
                            std::istreambuf_iterator<char>()};
    if (f.bad()) return fail("could not read it whole");
    // THE DECODER (the head's THE DECODE): one per job, on this thread alone
    // (an AImageDecoder is not to be shared across threads), over `bytes`,
    // which outlive it.
    AImageDecoder* raw = nullptr;
    if (const int rc =
            AImageDecoder_createFromBuffer(bytes.data(), bytes.size(), &raw);
        rc != ANDROID_IMAGE_DECODER_SUCCESS)
        return refused("header", rc);
    const std::unique_ptr<AImageDecoder, decltype(&AImageDecoder_delete)>
        decoder(raw, &AImageDecoder_delete);
    if (const int rc = AImageDecoder_setAndroidBitmapFormat(
            decoder.get(), ANDROID_BITMAP_FORMAT_A_8);
        rc != ANDROID_IMAGE_DECODER_SUCCESS)
        return refused("gray output", rc);
    const AImageDecoderHeaderInfo* info =
        AImageDecoder_getHeaderInfo(decoder.get());
    const int pw = AImageDecoderHeaderInfo_getWidth(info);
    const int ph = AImageDecoderHeaderInfo_getHeight(info);

    // THE FIT: the smaller of the two ratios, each side rounded at the
    // element.
    const GuiScorePageKey& key = job.work.key;
    const double k = std::min(static_cast<double>(key.box_w) / pw,
                              static_cast<double>(key.box_h) / ph);
    const int dw = static_cast<int>(std::nearbyint(pw * k));
    const int dh = static_cast<int>(std::nearbyint(ph * k));
    if (dw <= 0 || dh <= 0) return fail("the box has no room for it");
    auto g = std::make_shared<std::vector<uint8_t>>(
        static_cast<std::size_t>(dw) * static_cast<std::size_t>(dh));

    if (dw == pw && dh == ph) {
        // THE IDENTITY (2026-10-26): a page already at the fit size — the
        // tool's pre-sized page, tools/score_extract.py's --fit — is decoded
        // straight into the gray buffer, its rows packed (the minimum
        // stride), no scale and no gray pass.
        const std::size_t stride =
            AImageDecoder_getMinimumStride(decoder.get());
        if (const int rc = AImageDecoder_decodeImage(decoder.get(), g->data(),
                                                     stride, g->size());
            rc != ANDROID_IMAGE_DECODER_SUCCESS)
            return refused("pixels", rc);
        r.gray = GuiScoreGrayPage{key.page, key.box_w, key.box_h, dw, dh,
                                  std::move(g)};
        std::fprintf(stderr, "warptempo_gui: score page %d: decode %.1f ms\n",
                     key.page + 1, ms_between(t0, Clock::now()));
        return;
    }

    // THE SCALE: the decode into a cairo A8 surface of the page's own size
    // (its padded stride, which the decoder takes), then cairo's GOOD filter
    // onto an A8 surface of the fit size, the edge extended.
    cairo_surface_t* src = cairo_image_surface_create(CAIRO_FORMAT_A8, pw, ph);
    if (cairo_surface_status(src) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(src);
        return fail("no surface for it");
    }
    cairo_surface_flush(src);
    {
        const int src_stride = cairo_image_surface_get_stride(src);
        const int rc = AImageDecoder_decodeImage(
            decoder.get(), cairo_image_surface_get_data(src),
            static_cast<std::size_t>(src_stride),
            static_cast<std::size_t>(src_stride) * static_cast<std::size_t>(ph));
        if (rc != ANDROID_IMAGE_DECODER_SUCCESS) {
            cairo_surface_destroy(src);
            return refused("pixels", rc);
        }
    }
    cairo_surface_mark_dirty(src);
    const Clock::time_point t_decode = Clock::now();
    cairo_surface_t* out = cairo_image_surface_create(CAIRO_FORMAT_A8, dw, dh);
    if (cairo_surface_status(out) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(out);
        cairo_surface_destroy(src);
        return fail("no surface for it");
    }
    cairo_t* cr = cairo_create(out);
    cairo_scale(cr, static_cast<double>(dw) / pw, static_cast<double>(dh) / ph);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_destroy(src);
    cairo_surface_flush(out);
    const Clock::time_point t_scale = Clock::now();

    // THE GRAY (the head): the fit-size rows out of the surface's padded
    // stride into the packed buffer.
    {
        const unsigned char* data   = cairo_image_surface_get_data(out);
        const int            stride = cairo_image_surface_get_stride(out);
        for (int y = 0; y < dh; ++y)
            std::copy_n(data + static_cast<std::size_t>(y) *
                                   static_cast<std::size_t>(stride),
                        dw,
                        g->data() + static_cast<std::size_t>(y) *
                                        static_cast<std::size_t>(dw));
        r.gray = GuiScoreGrayPage{key.page, key.box_w, key.box_h, dw, dh,
                                  std::move(g)};
    }
    const Clock::time_point t_gray = Clock::now();
    cairo_surface_destroy(out);

    // THE TIMING LINE (the head), the three arms.
    std::fprintf(stderr,
                 "warptempo_gui: score page %d: decode %.1f ms, scale %.1f ms, "
                 "gray %.1f ms\n",
                 key.page + 1, ms_between(t0, t_decode),
                 ms_between(t_decode, t_scale), ms_between(t_scale, t_gray));
}

GuiScorePageResult run_job(const GuiScorePageJob& job) {
    GuiScorePageResult r;
    r.work = job.work;
    decode_fit_page(job, r);
    return r;
}

}  // namespace

GuiScorePageWorker::~GuiScorePageWorker() { shutdown(); }

void GuiScorePageWorker::request(std::vector<GuiScorePageJob> jobs) {
    {
        std::lock_guard<std::mutex> lk(mtx_);
        queue_.clear();
        for (GuiScorePageJob& j : jobs) {
            if (current_ && *current_ == j.work) continue;
            if (std::any_of(done_.begin(), done_.end(), [&](const auto& d) {
                    return d.first == generation_ && d.second.work == j.work;
                }))
                continue;
            queue_.push_back(std::move(j));
        }
        if (!thread_.joinable())
            thread_ = std::jthread([this](std::stop_token st) { run(st); });
    }
    cv_.notify_one();
}

void GuiScorePageWorker::reset() {
    std::lock_guard<std::mutex> lk(mtx_);
    ++generation_;
    queue_.clear();
}

std::vector<GuiScorePageResult> GuiScorePageWorker::drain() {
    std::vector<std::pair<uint64_t, GuiScorePageResult>> taken;
    uint64_t gen = 0;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (done_.empty()) return {};
        taken.swap(done_);
        gen = generation_;
    }
    std::vector<GuiScorePageResult> out;
    for (auto& [g, r] : taken)
        if (g == gen) out.push_back(std::move(r));
    return out;
}

void GuiScorePageWorker::shutdown() {
    if (thread_.joinable()) {
        thread_.request_stop();
        cv_.notify_one();
        thread_.join();
    }
    thread_ = std::jthread{};
    std::lock_guard<std::mutex> lk(mtx_);
    queue_.clear();
    current_.reset();
    done_.clear();
}

void GuiScorePageWorker::run(std::stop_token stop) {
    for (;;) {
        GuiScorePageJob job;
        uint64_t        gen = 0;
        {
            std::unique_lock<std::mutex> lk(mtx_);
            if (!cv_.wait(lk, stop, [&] { return !queue_.empty(); })) return;
            job = std::move(queue_.front());
            queue_.pop_front();
            current_ = job.work;
            gen      = generation_;
        }
        GuiScorePageResult r = run_job(job);
        std::lock_guard<std::mutex> lk(mtx_);
        current_.reset();
        done_.emplace_back(gen, std::move(r));
    }
}
