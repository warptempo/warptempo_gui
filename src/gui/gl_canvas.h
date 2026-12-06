#pragma once
#include <cairo/cairo.h>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

struct GuiCanvasDrawList;
struct GuiCanvasPage;

// THE GL CANVAS'S OWNER (2026-10-14; the design record is
// docs/engineering/gpu_canvas_2026_10.md): everything of the GPU canvas that
// is GLES 3.0 and neither EGL nor a window — the programs and their
// shaders, the backbuffer's texture, the canvas list's instance buffer, the
// plate's bounds texture and the score viewer's page textures, the
// offscreen frames' two targets (the stretch pass's, the slide pass's and the
// fade pass's), the upload
// walk and the frame's draw — in ONE platform-neutral object the
// platform's present drives (the one canvas road, architect 2026-10-30).
// THE PLATFORM KEEPS
// WHAT IS ITS OWN: the display, the config, the context and the window's
// surface, the make current, the swap interval, the swap and its failure
// rule (GuiPlatform's EGL members; platform_android.cpp's ensure_gl_surface
// and present). Every call here is made with the platform's context current.
//
// THIS HEADER EXPOSES NO GL TYPE AND INCLUDES NO GL HEADER TO ITS CONSUMERS:
// GL object names are spelled `unsigned int` and uniform locations `int`
// (GLuint and GLint under the NDK's GLES 3.0). The GL RENDERING calls are
// gl_canvas.cpp's alone; the platform's translation unit includes
// <GLES3/gl3.h> itself for its one driver-identity line (glGetString), never
// for a render call.

// THE LOG SEAM: the owner names no platform's log. A failure of its setup —
// a shader that fails to compile, a program that fails to link — is fatal
// (the platform's gl_fatal rule: no fallback road at run time), and `fatal`
// is handed the whole message, written as one line by the platform's own
// fatal log and never returning (the owner aborts behind it all the same).
struct GuiGlCanvasHost {
    void (*fatal)(const char* message) = nullptr;
};

// ONE DAMAGE RECT in surface px, the shape the platform's damage list holds
// (x, y, w, h), so a present passes its list in place.
struct GuiGlRect { int x, y, w, h; };

class GuiGlCanvas {
public:
    // Named once, before the first ensure_programs (the platform's first
    // context).
    void set_host(const GuiGlCanvasHost& host) { host_ = host; }

    // THE CONTEXT'S FIXED STATE, set at each make current: no dither, no
    // depth or scissor test, the blend off at rest with its function set
    // (the premultiplied source-over of the plate's fringe and the tint,
    // enabled for the canvas list's draw alone, 2026-10-30).
    void bind_fixed_state();
    // THE SIX PROGRAMS, built at the first make current (each a no-op once
    // made): the texture triangle's, the canvas list's two — the list
    // program and the core program (2026-12-03), at the plate's default grow,
    // the source being specialized per grow (build_list_program below) —
    // with their vertex array, their instance buffer and the plate's bounds
    // texture, the GPU page's (2026-10-27), the stretch pass's (architect
    // 2026-11-29), the slide pass's (architect 2026-12-03) and the fade
    // pass's (architect 2026-12-06).
    void ensure_programs();
    // THE CANVAS TEXTURE FOLLOWS THE BACKBUFFER (the definition): remade at
    // a size of w x h it does not have.
    void ensure_texture(int w, int h);
    // THE FRAME (the definition): the upload walk of `damage` out of `back`
    // into the texture, less the canvas clip; the page textures reconciled
    // with the list's request; the clear; the list's draw — or the page's,
    // while it stands — under the scissor; the texture's draw over it,
    // unblended; and ON A FRAME THE LIST MARKS STRETCHED
    // (GuiCanvasDrawList::stretch, architect 2026-11-29: a pan's stretch at a
    // wall or a zoom's give at a limit, 2026-12-03) all of that drawn
    // into the live target and shown through the stretch's mapping
    // (THE STRETCH PASS at the definition), or ON A FRAME THE LIST MARKS
    // SLIDING (GuiCanvasDrawList::slide, architect 2026-12-03) drawn into the
    // live target and shown beside the still the other target holds (THE
    // SLIDE PASS at the definition), or ON A FRAME THE LIST MARKS FADING
    // (GuiCanvasDrawList::fade, architect 2026-12-06) drawn into the live
    // target and shown over the plain grounds by the frame's incoming alpha,
    // or the still the other target holds shown over them by its outgoing
    // alpha (a whole fade-through's; THE FADE PASS at the definition).
    // `list` the GUI's canvas frame (its px the surface's, the canvas
    // column's), null before the first, its page's
    // REPORT written here (GuiCanvasPage, canvas_sink.h); `surface_w` x
    // `surface_h` the surface's size, the viewport — the platform hands its
    // BACKBUFFER'S size, which is the whole surface's (each present's comment
    // says why not EGL's own answer). FALSE, with no GL call made, when there
    // is no texture yet or the backbuffer has no data: the platform then
    // swaps nothing and keeps its damage. The platform swaps on true.
    // EVERY FRAME IS DRAWN WHOLE (architect 2026-11-16; THE
    // WHOLE DRAW at the definition): the damage narrows the upload alone.
    bool present_frame(cairo_surface_t* back, std::span<const GuiGlRect> damage,
                       GuiCanvasDrawList* list,
                       int surface_w, int surface_h);
    // Whether present_frame would draw at all (a texture, a backbuffer with
    // data): the platform asks before anything of the frame is decided, so
    // a frame that draws nothing keeps its damage.
    bool ready(cairo_surface_t* back) const;
    // THE UNDESCRIBED CHANGE (the definition): true when this frame's
    // change is not described by its damage — no walk yet on this texture,
    // the canvas clip moved, the score viewer's page stands or stood last
    // frame, the grow's program is to be rebuilt — so the frame must
    // present whatever its damage covers (GuiPlatform::present's NOTHING
    // VISIBLE CHANGED rule).
    bool change_undescribed(const GuiCanvasDrawList* list) const;
    // THE CONTEXT'S END (the platform's exit): every name forgotten, the
    // context's destruction having freed the objects themselves — no GL call
    // is made, so it is asked after the platform has released and destroyed
    // its context.
    void forget();

private:
    // THE LIST PROGRAMS AT A GROW (2026-10-31; the specialization rule at
    // kListFragmentShader's head, gl_canvas.cpp; THE TWO PROGRAMS,
    // 2026-12-03, kListCoreFragmentShader's head): the list program and the
    // core program, each linked from its source assembled with `grow` as its
    // GROW constant, its sampler bound to unit 1, its four uniforms fetched,
    // and the grow recorded as list_program_grow_. ensure_programs builds
    // them once at the default grow; present_frame rebuilds them — the old
    // programs deleted — before a draw whose list carries another grow.
    void build_list_program(int grow);
    void upload_list(const GuiCanvasDrawList& list);
    void reconcile_pages(GuiCanvasPage& page);
    static void frame_clip(const GuiCanvasDrawList* list, int clip[4]);
    // THE FRAME'S DRAW, KEPT (present_frame's THE SLIDE'S STILL, the fade's
    // still alike): what the last frame drew into its target — nothing yet
    // (a texture with no frame on it), the texture alone (no list or an
    // empty one), the list under the texture, or the score viewer's page
    // under the texture — and every parameter of that draw: the clip and the
    // viewport's size; for the list, the program (the core's or the list's)
    // and the scrim's two uniforms; FOR THE PAGE (architect 2026-12-06, the
    // score viewer's close fades through from its still), what the page's
    // draw read: the field's word, the page texture drawn (its GL name, 0
    // where the field stands alone) and its place in surface px (x, y, w,
    // h; all 0 with no texture). The list's instances and its bounds texture
    // stand beside it until the next frame's upload_list, the page textures
    // until the next reconcile_pages, the backbuffer's texture until the
    // next upload walk, so draw_list, draw_page_picture and draw_texture
    // over it are that frame's own draw.
    struct FrameDraw {
        enum class Kind : uint8_t { None, Texture, List, Page };
        Kind  kind = Kind::None;
        int   clip[4]         = {0, 0, 0, 0};
        bool  core            = false;
        int   surface_w       = 0;
        int   surface_h       = 0;
        float scrim_places[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float scrim[4]        = {0.0f, 0.0f, 0.0f, 0.0f};
        uint32_t     page_field   = 0;
        unsigned int page_texture = 0;
        int          page_place[4] = {0, 0, 0, 0};
    };
    // THE PAGE'S DRAW (the definition): the page on screen chosen from the
    // request and the held textures, kept in `d` (its field, its texture,
    // its place), drawn by draw_page_picture, and the report's session and
    // page written.
    void draw_page(GuiCanvasPage& page, FrameDraw& d);
    void draw_page_picture(const FrameDraw& d);
    void draw_list(const FrameDraw& d);
    void draw_texture();
    bool redraw_last_frame(unsigned int fbo);

    GuiGlCanvasHost host_{};
    // The texture triangle's program and its one uniform (the height,
    // kCanvasFragmentShader), and THE BACKBUFFER'S TEXTURE with its size
    // (ensure_texture).
    unsigned int program_        = 0;
    int          height_uniform_ = -1;
    unsigned int texture_        = 0;
    int          texture_w_      = 0;
    int          texture_h_      = 0;
    // THE CANVAS LIST'S OBJECTS (the draw at present_frame, the records at
    // canvas_sink.h): the list program and the core program, each with its
    // four uniforms (the size, the height, and the frame's scrim's places
    // and its color with its strength: kListFragmentShader's THE SCRIM),
    // and THE GROW BOTH WERE COMPILED
    // FOR (list_program_grow_, −1 while no program stands: the plate's grow
    // is a constant of the shader's source, never a uniform — the
    // specialization rule at kListFragmentShader's head — so a list whose
    // plate_grow differs has both rebuilt at its draw, build_list_program),
    // the frame's list drawn by one of them (GuiCanvasDrawList::plate_core),
    // its own vertex
    // array over the instance buffer (independent of the program: the
    // attribute locations are the vertex shader's layout qualifiers, so a
    // rebuild keeps it), the plate's bounds texture and its CAPACITY
    // (columns_w_ x columns_h_, which only grows: upload_list's rule,
    // architect 2026-11-14) — made with
    // the texture program, living in the context — and the instances' count
    // and the list generation they were made from.
    // THE BOUNDS TEXTURE'S KEY (2026-10-14, upload_list's rule): whether its
    // texels are an upload's at all (false while it holds the seed, after
    // forget()), and the plate revision and the plate records' spans —
    // each row's offset into the list's columns and its bar count, in
    // list order, a fade-band record's two rows two spans — that upload
    // packed, and THE LAYOUT the texture holds (columns_core_: the core
    // program's four tips a texel, else the list program's two; the seed's
    // the latter).
    unsigned int list_program_        = 0;
    int          list_size_uniform_   = -1;
    int          list_height_uniform_ = -1;
    unsigned int core_program_        = 0;
    int          core_size_uniform_   = -1;
    int          core_height_uniform_ = -1;
    int          list_scrim_places_uniform_ = -1;
    int          list_scrim_uniform_        = -1;
    int          core_scrim_places_uniform_ = -1;
    int          core_scrim_uniform_        = -1;
    int          list_program_grow_   = -1;
    unsigned int list_vao_            = 0;
    unsigned int list_vbo_            = 0;
    int          list_instances_      = 0;
    uint64_t     list_generation_     = 0;
    bool         list_uploaded_       = false;
    unsigned int columns_texture_     = 0;
    int          columns_w_           = 0;
    int          columns_h_           = 0;
    bool         columns_uploaded_    = false;
    bool         columns_core_        = false;
    uint64_t     columns_revision_    = 0;
    std::vector<std::pair<int, int>> columns_spans_;
    // THE GPU PAGE'S OBJECTS (architect 2026-10-27; the request and
    // the report at GuiCanvasPage, canvas_sink.h; the draw at present_frame):
    // the page program and its uniforms, made with the other two, and
    // THE PAGE TEXTURES — one immutable R8 texture a wanted page, on unit 2,
    // named by the store entry's serial with its size. THEIR LIFETIME IS THE
    // REQUEST'S WANTED LIST: at every present a texture whose serial the
    // list no longer names is deleted, and while the page stands the first
    // wanted page not yet held is uploaded, AT MOST kPageUploadsPerPresent a
    // present (one page, ~2.2 MB at the tablet's box), so no frame pays a
    // burst and a scrub over a resident range uploads nothing. The list is
    // the gray store's, so the textures go with the store's pages — the
    // range, the box, the score folder, the project — and survive the
    // viewer's close as the store does. A HELD TEXTURE IS THE PAGE'S ONE
    // PICTURE (architect 2026-10-27, the memory fix): the store lets its RAM
    // bytes go once the report lists the serial, and the request then
    // carries the page with no bytes, so an upload's source lives only until
    // the upload. No upload runs while the page does
    // not stand (the waveform's frames never pay one). forget() forgets the
    // names; the context's destruction frees the textures.
    struct PageTexture {
        uint64_t     serial = 0;
        unsigned int name   = 0;
        int          page   = -1;
        int          w      = 0;
        int          h      = 0;
    };
    unsigned int             page_program_        = 0;
    int                      page_height_uniform_ = -1;
    int                      page_rect_uniform_   = -1;
    int                      page_field_uniform_  = -1;
    std::vector<PageTexture> pages_;
    // THE LAST UPLOAD WALK'S CANVAS (present_frame's upload rule): its clip
    // in surface px, and whether the texture has had a walk since it was
    // made (ensure_texture clears it).
    int          upload_clip_[4]      = {0, 0, 0, 0};
    bool         upload_seeded_       = false;
    // Whether the last frame drew the score viewer's page
    // (change_undescribed: the page's leaving presents too).
    bool         page_stood_          = false;
    // THE STRETCH PASS'S OBJECTS (architect 2026-11-29; the pass at
    // present_frame's THE STRETCH PASS, the mapping stretch_mapping.h's):
    // the program and its uniforms, made with the others. THE SLIDE PASS'S
    // (architect 2026-12-03; present_frame's THE SLIDE PASS,
    // kSlideFragmentShader): its program and uniforms, made with them. THE
    // FADE PASS'S (architect 2026-12-06; present_frame's THE FADE PASS,
    // kFadeFragmentShader): its program and uniforms, made with them.
    // THE OFFSCREEN FRAMES' TWO TARGETS, each a framebuffer over one GL_RGBA8
    // texture of the backbuffer's size (ensure_frame_target), MADE AT THE
    // FIRST FRAME THAT NEEDS ONE and kept, remade when the backbuffer's size
    // moves, so a session that never meets a wall, a slide or a fade holds
    // none and no plain frame touches one: THE LIVE TARGET (live_target_),
    // into which a stretched, a sliding or a fading frame is drawn whole,
    // sampled on unit 3, and
    // the other, THE STILL'S, made at the first slide or the first whole
    // fade-through, sampled on unit 4 (a fade and a slide are never one
    // frame, so they share it and never meet). A
    // turn of a slide trades their roles (live_target_ flips). WHAT THEY
    // HOLD, by the slide's panel ids (GuiCanvasDrawList::Slide) and the
    // fade's still id (GuiCanvasDrawList::Fade): the live
    // target the live panel `live_target_id_` where the last frame drawn was
    // a sliding one (0 otherwise), the still's target the panel or the
    // fade's still `still_id_` (0 where none), `still_ok_` whether its
    // capture drew anything.
    // forget() forgets the names; the context's destruction frees the
    // objects.
    struct FrameTarget {
        unsigned int fbo     = 0;
        unsigned int texture = 0;
        int          w       = 0;
        int          h       = 0;
    };
    void ensure_frame_target(int which);
    unsigned int stretch_program_      = 0;
    int          stretch_rect_uniform_ = -1;
    int          stretch_overscroll_uniform_ = -1;
    int          stretch_affected_uniform_   = -1;
    int          stretch_distance_uniform_   = -1;
    int          stretch_inverse_uniform_    = -1;
    int          stretch_diff_uniform_       = -1;
    int          stretch_viewport_uniform_   = -1;
    int          stretch_give_uniform_       = -1;
    int          stretch_pivot_uniform_      = -1;
    int          stretch_height_uniform_     = -1;
    int          stretch_lane_end_uniform_   = -1;
    int          stretch_lane_uniform_       = -1;
    int          stretch_ground_uniform_     = -1;
    unsigned int slide_program_          = 0;
    int          slide_rect_uniform_     = -1;
    int          slide_axis_uniform_     = -1;
    int          slide_offsets_uniform_  = -1;
    int          slide_height_uniform_   = -1;
    int          slide_lane_end_uniform_ = -1;
    int          slide_lane_uniform_     = -1;
    int          slide_ground_uniform_   = -1;
    unsigned int fade_program_          = 0;
    int          fade_rect_uniform_     = -1;
    int          fade_alpha_uniform_    = -1;
    int          fade_still_alpha_uniform_ = -1;
    int          fade_height_uniform_   = -1;
    int          fade_lane_end_uniform_ = -1;
    int          fade_lane_uniform_     = -1;
    int          fade_ground_uniform_   = -1;
    FrameTarget  targets_[2];
    int          live_target_    = 0;
    uint64_t     live_target_id_ = 0;
    uint64_t     still_id_       = 0;
    bool         still_ok_       = false;
    FrameDraw    last_draw_;
};
