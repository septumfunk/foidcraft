#ifndef FC_RENDER_H
#define FC_RENDER_H

#include "SDL3/SDL_render.h"
#include <SDL3_ttf/SDL_ttf.h>
#include "pub/world.h"
#include "log.h"
#include <sf/str.h>
#include <gamma/coord.h>
#include <SDL3/SDL_video.h>

#define FC_WINDOW_HUDSIZE_TL 2048
#define FC_WINDOW_HUDSIZE_BL 512
#define FC_MESH_CAP 4

enum {
    FC_WINDOW_NONE      = 0,
    FC_WINDOW_RESIZABLE = 1u << 0,
    FC_WINDOW_MOUSELOCK = 1u << 1,
};
typedef uint8_t fc_window_flags;

typedef struct {
    gm_vec2u resolution;
    gm_renderpass passes;
    gm_color sky_color;
    uint8_t render_distance;
    uint8_t v_render;
    float fov;
} fc_renderoptions;
typedef struct {
    sf_str title;
    fc_window_flags flags;
    uint32_t scale;
} fc_windowoptions;
typedef struct {
    sf_str title;
    size_t max_text;
    float font_size;
    gm_vec2u initial_text_size;
    float line_height;
} fc_promptoptions;

typedef struct fc_renderer {
    bool open, paused;
    struct {
        fc_renderoptions options;
        gm_renderinfo debug;
        gm_framebuffer fb;
        gm_mesh block_mesh;
        uint32_t mesh_cap;
    } raster;
    struct {
        fc_windowoptions options;
        SDL_Window *handle;
        SDL_Renderer *ren;
        SDL_Texture *fb_tex;
        TTF_Font *hud_font;

        char hud_tl[FC_WINDOW_HUDSIZE_TL];
        char hud_bl[FC_WINDOW_HUDSIZE_BL];
    } window;

    struct {
        fc_promptoptions options;

        bool open, focused;
        SDL_Window *handle;
        SDL_Renderer *ren;
        TTF_Font *code_font;

        char *text;
        size_t written;

        gm_vec2u caret;
        uint32_t scroll;
        uint32_t scroll_thresh;
        size_t max_text;

        bool hooked;
        void *load;
        void (*on_run)(struct fc_renderer *);
        void (*on_close)(struct fc_renderer *);
    } prompt;
} fc_renderer;

#define EXPECTED_NAME fc_renderer_ex
#define EXPECTED_O fc_renderer
#define EXPECTED_E fc_error
#include <sf/containers/expected.h>
fc_renderer_ex fc_renderer_new(
    fc_renderoptions r_options,
    fc_windowoptions w_options,
    fc_promptoptions p_options
);
void fc_renderer_close(fc_renderer *renderer);
void fc_renderer_resize(fc_renderer *renderer, gm_vec2u resolution);

fc_ex fc_prompt_open(fc_renderer *renderer, char *existing, size_t ex_s);
void fc_prompt_close(fc_renderer *renderer);
static inline void fc_prompt_clear(fc_renderer *renderer) {
    memset(renderer->prompt.text, 0, renderer->prompt.options.max_text);
    renderer->prompt.written = 0;
    renderer->prompt.caret = (gm_vec2u){0, 0};
}

void fc_draw_text(
    fc_renderer *ren,
    TTF_Font *font,
    const char *text,
    float x, float y
);

typedef struct {
    uint32_t fps;
} fc_hud;

void fc_renderer_update(fc_renderer *ren);
void fc_render(fc_renderer *renderer, fc_world *world, gm_camera *cam, fc_hud *hud);

#endif // FC_RENDER_H
