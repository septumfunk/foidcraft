#include "render.h"
#include "SDL3/SDL_events.h"
#include "SDL3/SDL_keyboard.h"
#include "SDL3/SDL_keycode.h"
#include "SDL3/SDL_render.h"
#include "SDL3/SDL_video.h"
#include "gamma/coord.h"
#include "gamma/render.h"
#include "log.h"
#include "pub/shaders.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#define PROMPT_PADDING 8
#define PROMPT_BORDER 8
#define PROMPT_TOPPAD 16
#define PROMPT_LINE_PADDING 64

static inline SDL_Texture *fc_fb_tex(fc_renderer *ren) {
    SDL_Texture *tex = SDL_CreateTexture(
        ren->window.ren,
        SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STREAMING,
        (int)ren->raster.options.resolution.x,
        (int)ren->raster.options.resolution.y
    );
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);

    return tex;
}
static inline void fc_tex_copy(fc_renderer *ren) {
    SDL_UpdateTexture(
        ren->window.fb_tex,
        NULL,
        ren->raster.fb.pixels,
        (int)(ren->raster.options.resolution.x * sizeof(gm_pcolor))
    );

    SDL_RenderClear(ren->window.ren);
    SDL_RenderTexture(ren->window.ren, ren->window.fb_tex, NULL, NULL);
}

static inline SDL_WindowFlags fc_tosdl(fc_window_flags flags) {
    SDL_WindowFlags f = 0;
    if (flags & FC_WINDOW_RESIZABLE)
        f |= SDL_WINDOW_RESIZABLE;
    return f;
}

static gm_tri3 FC_BLOCK_MODEL[] = {
    // Top (+Y)
    {.a = {0, .5, .5}, .b = {.5, .5, .5}, .c = {.5, .5, 0}, .ac = {255, 255, 255, 255}},
    {.a = {0, .5, .5}, .b = {.5, .5, 0}, .c = {0, .5, 0}, .ac = {255, 255, 255, 255}},

    // Bottom (-Y)
    {.a = {0, 0, 0}, .b = {.5, 0, 0}, .c = {.5, 0, .5}, .ac = {255, 255, 255, 255}},
    {.a = {0, 0, 0}, .b = {.5, 0, .5}, .c = {0, 0, .5}, .ac = {255, 255, 255, 255}},

    // Front (+Z)
    {.a = {0, 0, .5}, .b = {.5, 0, .5}, .c = {.5, .5, .5}, .ac = {255, 255, 255, 255}},
    {.a = {0, 0, .5}, .b = {.5, .5, .5}, .c = {0, .5, .5}, .ac = {255, 255, 255, 255}},

    // Back (-Z)
    {.a = {.5, 0, 0}, .b = {0, 0, 0}, .c = {0, .5, 0}, .ac = {255, 255, 255, 255}},
    {.a = {.5, 0, 0}, .b = {0, .5, 0}, .c = {.5, .5, 0}, .ac = {255, 255, 255, 255}},

    // Right (+X)
    {.a = {.5, 0, .5}, .b = {.5, 0, 0}, .c = {.5, .5, 0}, .ac = {255, 255, 255, 255}},
    {.a = {.5, 0, .5}, .b = {.5, .5, 0}, .c = {.5, .5, .5}, .ac = {255, 255, 255, 255}},

    // Left (-X)
    {.a = {0, 0, 0}, .b = {0, 0, .5}, .c = {0, .5, .5}, .ac = {255, 255, 255, 255}},
    {.a = {0, 0, 0}, .b = {0, .5, .5}, .c = {0, .5, 0}, .ac = {255, 255, 255, 255}},
};
static gm_vec2 FC_BLOCK_UVS[] = {
    // Top (+Y)
    {0, 0}, {1, 0}, {1, 1},
    {0, 0}, {1, 1}, {0, 1},

    // Bottom (-Y)
    {0, 0}, {1, 0}, {1, 1},
    {0, 0}, {1, 1}, {0, 1},

    // Front (+Z)
    {0, 0}, {1, 0}, {1, 1},
    {0, 0}, {1, 1}, {0, 1},

    // Back (-Z)
    {0, 0}, {1, 0}, {1, 1},
    {0, 0}, {1, 1}, {0, 1},

    // Right (+X)
    {0, 0}, {1, 0}, {1, 1},
    {0, 0}, {1, 1}, {0, 1},

    // Left (-X)
    {0, 0}, {1, 0}, {1, 1},
    {0, 0}, {1, 1}, {0, 1},
};

static void sdl_log_silent(
    void *userdata,
    int category,
    SDL_LogPriority priority,
    const char *message
) {
    (void)userdata;
    (void)category;
    (void)priority;
    (void)message;
}
static bool sdl_is_init = false;
fc_renderer_ex fc_renderer_new(
    fc_renderoptions r_options,
    fc_windowoptions w_options,
    fc_promptoptions p_options
) {
    if (!sdl_is_init && (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) || !TTF_Init()))
        return fc_renderer_ex_err(fc_err(FC_SDL_INIT_FAIL, sf_own(SDL_GetError())));
    SDL_SetLogOutputFunction(
        sdl_log_silent,
        NULL
    );

    fc_renderer ren = {
        .open = true,
        .raster = {
            .options = r_options,
            .debug = {0},
            .fb = gm_framebuffer_alloc(r_options.resolution, r_options.sky_color),
            .block_mesh = gm_mesh_new(sizeof(FC_BLOCK_MODEL) / sizeof(*FC_BLOCK_MODEL), FC_BLOCK_MODEL),
        },
        .window = {
            .options = w_options,
        },
        .prompt = {
            .options = p_options,
        }
    };

    gm_mesh_uvs(&ren.raster.block_mesh, FC_BLOCK_UVS);

    ren.window.hud_font = TTF_OpenFont("assets/font.ttf", 16.0f);
    ren.prompt.code_font = TTF_OpenFont("assets/font.ttf", p_options.font_size);
    sdl_is_init = true;

    // Window
    gm_vec2i w_size = {
        (int)(r_options.resolution.x * w_options.scale),
        (int)(r_options.resolution.y * w_options.scale),
    };
    if (!(ren.window.handle = SDL_CreateWindow(
        w_options.title.c_str,
        w_size.x,
        w_size.y,
        fc_tosdl(w_options.flags))
    )) return fc_renderer_ex_err(fc_err(FC_SDL_WINDOW_FAIL, sf_own(SDL_GetError())));

    if (w_options.flags & FC_WINDOW_MOUSELOCK)
        SDL_SetWindowRelativeMouseMode(ren.window.handle, true);

    ren.window.ren = SDL_CreateRenderer(ren.window.handle, "opengl");
    if (ren.window.ren == NULL) {
        SDL_DestroyWindow(ren.window.handle);
        return fc_renderer_ex_err(fc_err(FC_SDL_REN_FAIL, sf_own(SDL_GetError())));
    }
    ren.window.fb_tex = fc_fb_tex(&ren);

    return fc_renderer_ex_ok(ren);
}

void fc_renderer_close(fc_renderer *ren) {
    SDL_DestroyWindow(ren->window.handle);
    SDL_DestroyRenderer(ren->window.ren);
    SDL_DestroyTexture(ren->window.fb_tex);
    sf_str_free(ren->window.options.title);
    ren->open = false;
}

void fc_renderer_resize(fc_renderer *renderer, gm_vec2u resolution) {
    gm_framebuffer_free(&renderer->raster.fb);
    renderer->raster.fb = gm_framebuffer_alloc(resolution, renderer->raster.options.sky_color);
}

fc_ex fc_prompt_open(fc_renderer *ren, char *existing, size_t ex_s) {
    fc_promptoptions p_options = ren->prompt.options;

    int line_height = TTF_GetFontLineSkip(ren->prompt.code_font);
    int char_width, char_height;
    TTF_GetStringSize(
        ren->prompt.code_font,
        "M",
        0,
        &char_width,
        &char_height
    );

    gm_vec2i p_size = {
        (int)(p_options.initial_text_size.x * (uint32_t)char_width)
            + PROMPT_PADDING * 2 + PROMPT_BORDER * 2,

        (int)(p_options.initial_text_size.y * (uint32_t)line_height)
            + PROMPT_PADDING * 2 + PROMPT_BORDER * 2
            + line_height + PROMPT_PADDING
    };
    if (!(ren->prompt.handle = SDL_CreateWindow(
        p_options.title.c_str,
        p_size.x,
        p_size.y,
        fc_tosdl(FC_WINDOW_RESIZABLE)
    ))) return fc_ex_err(fc_err(FC_SDL_WINDOW_FAIL, sf_own(SDL_GetError())));

    ren->prompt.ren = SDL_CreateRenderer(ren->prompt.handle, NULL);
    if (ren->prompt.ren == NULL) {
        SDL_DestroyWindow(ren->prompt.handle);
        return fc_ex_err(fc_err(FC_SDL_REN_FAIL, sf_own(SDL_GetError())));
    }

    ren->prompt.open = true;
    ren->prompt.focused = true;
    ren->prompt.hooked = existing != NULL;
    if (!existing) {
        ren->prompt.text = calloc(ren->prompt.options.max_text + 1, sizeof(char));
        ren->prompt.max_text = ren->prompt.options.max_text;
    } else {
        ren->prompt.text = existing;
        ren->prompt.max_text = ex_s - 1;
        ren->prompt.written = strlen(existing);
    }
    SDL_SetWindowRelativeMouseMode(ren->window.handle, false);

    SDL_StartTextInput(ren->prompt.handle);
    return fc_ex_ok();
}

void fc_prompt_close(fc_renderer *ren) {
    if (ren->prompt.focused)
        SDL_StopTextInput(ren->prompt.handle);
    SDL_DestroyRenderer(ren->prompt.ren);
    SDL_DestroyWindow(ren->prompt.handle);

    ren->prompt.open = false;
    ren->prompt.written = 0;
    ren->prompt.caret = GM_VEC2U_NULL;
    ren->prompt.focused = false;

    if (!ren->prompt.hooked) {
        free(ren->prompt.text);
    } else ren->prompt.on_close(ren);
    ren->prompt.hooked = false;

    SDL_SetWindowRelativeMouseMode(ren->window.handle, !ren->paused);
}

static inline char *fc_prompt_get_line(
    fc_renderer *ren,
    uint32_t y,
    uint32_t *length
) {
    char *line = ren->prompt.text;
    char *end = line + ren->prompt.written;
    for (uint32_t i = 0; i < y; ++i) {
        char *newline = memchr(line, '\n', (size_t)(end - line));
        if (!newline)
            return NULL;
        line = newline + 1;
    }

    char *newline = memchr(line, '\n', (size_t)(end - line));
    *length = newline
        ? (uint32_t)(newline - line)
        : (uint32_t)(end - line);

    return line;
}
static inline bool fc_prompt_get_caret_index(
    fc_renderer *ren,
    size_t *index
) {
    uint32_t length;
    char *line = fc_prompt_get_line(
        ren,
        ren->prompt.caret.y,
        &length
    );

    if (!line || ren->prompt.caret.x > length)
        return false;

    *index = (size_t)(line - ren->prompt.text) + ren->prompt.caret.x;
    return true;
}

void fc_renderer_update(fc_renderer *ren) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        SDL_Window *from = SDL_GetWindowFromEvent(&event);
        if (ren->prompt.open && from == ren->prompt.handle) {
            switch (event.type) {
                case SDL_EVENT_TEXT_INPUT: {
                    size_t ind;
                    if (!fc_prompt_get_caret_index(ren, &ind)) break;

                    size_t len = strlen(event.text.text);
                    if (ren->prompt.written + len <= ren->prompt.max_text) {
                        memmove(
                            ren->prompt.text + ind + len,
                            ren->prompt.text + ind,
                            ren->prompt.written - ind + 1
                        );
                        memcpy(ren->prompt.text + ind, event.text.text, len);
                        ren->prompt.written += len;
                        ren->prompt.caret.x += (uint32_t)len;
                    }
                    break;
                }
                case SDL_EVENT_KEY_DOWN: {
                    if (event.key.key == SDLK_BACKSPACE) {
                        size_t ind;
                        if (!fc_prompt_get_caret_index(ren, &ind) || ind == 0)
                            break;

                        memmove(
                            ren->prompt.text + ind - 1,
                            ren->prompt.text + ind,
                            ren->prompt.written - ind + 1
                        );

                        --ren->prompt.written;

                        if (ren->prompt.caret.x == 0) {
                            --ren->prompt.caret.y;
                            uint32_t len;
                            fc_prompt_get_line(ren, ren->prompt.caret.y, &len);
                            ren->prompt.caret.x = len;
                            ren->prompt.scroll = GM_MIN(ren->prompt.scroll, ren->prompt.caret.y);
                        } else {
                            --ren->prompt.caret.x;
                        }
                    }
                    if (event.key.key == SDLK_RETURN) {
                        size_t ind;
                        if (!fc_prompt_get_caret_index(ren, &ind) ||
                            ren->prompt.written >= ren->prompt.max_text)
                            break;

                        memmove(
                            ren->prompt.text + ind + 1,
                            ren->prompt.text + ind,
                            ren->prompt.written - ind + 1
                        );

                        ren->prompt.text[ind] = '\n';
                        ++ren->prompt.written;
                        ren->prompt.caret.x = 0;
                        ++ren->prompt.caret.y;

                        if (ren->prompt.caret.y - ren->prompt.scroll >= ren->prompt.scroll_thresh)
                            ++ren->prompt.scroll;
                    }
                    if (event.key.key == SDLK_LEFT) {
                        if (ren->prompt.caret.x == 0) {
                            if (ren->prompt.caret.y == 0) break;

                            uint32_t len;
                            fc_prompt_get_line(ren, --ren->prompt.caret.y, &len);
                            ren->prompt.caret.x = len;
                        } else --ren->prompt.caret.x;
                    }
                    if (event.key.key == SDLK_RIGHT) {
                        uint32_t len;
                        size_t ind;

                        gm_vec2u bcaret = ren->prompt.caret;
                        fc_prompt_get_line(ren, ren->prompt.caret.y, &len);
                        if (ren->prompt.caret.x == len) {
                            ++ren->prompt.caret.y;
                            ren->prompt.caret.x = 0;
                        } else ++ren->prompt.caret.x;

                        if (!fc_prompt_get_caret_index(ren, &ind))
                            ren->prompt.caret = bcaret;
                    }
                    if (event.key.key == SDLK_UP) {
                        uint32_t len;
                        if (!fc_prompt_get_line(ren, ren->prompt.caret.y - 1, &len))
                            break;
                        --ren->prompt.caret.y;
                        ren->prompt.scroll = GM_MIN(ren->prompt.scroll, ren->prompt.caret.y);
                        ren->prompt.caret.x = GM_MIN(len, ren->prompt.caret.x);
                    }
                    if (event.key.key == SDLK_DOWN) {
                        uint32_t len;
                        if (!fc_prompt_get_line(ren, ren->prompt.caret.y + 1, &len))
                            break;
                        ++ren->prompt.caret.y;
                        if (ren->prompt.caret.y - ren->prompt.scroll >= ren->prompt.scroll_thresh)
                            ++ren->prompt.scroll;
                        ren->prompt.caret.x = GM_MIN(len, ren->prompt.caret.x);
                    }
                    if (event.key.key == SDLK_TAB) {
                        gm_vec2u cb = ren->prompt.caret;
                        ren->prompt.caret.x = 0;
                        size_t idx;
                        if (ren->prompt.written + 2 > ren->prompt.max_text ||
                            !fc_prompt_get_caret_index(ren, &idx)) {
                            ren->prompt.caret = cb;
                            break;
                        }
                        ren->prompt.caret = cb;

                        memmove(
                            ren->prompt.text + idx + 2,
                            ren->prompt.text + idx,
                            ren->prompt.written - idx + 1
                        );
                        ren->prompt.text[idx] = ' ';
                        ren->prompt.text[idx+1] = ' ';
                        ren->prompt.caret.x += 2;
                        ren->prompt.written += 2;
                    }

                    if (((event.key.mod & SDL_KMOD_CTRL) || (event.key.mod & SDL_KMOD_GUI)) &&
                        event.key.key == SDLK_R) {
                        ren->prompt.on_run(ren);
                    }
                    if (((event.key.mod & SDL_KMOD_CTRL) || (event.key.mod & SDL_KMOD_GUI)) &&
                        event.key.key == SDLK_K) {
                        fc_prompt_clear(ren);
                    }
                    break;
                }
                case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                    if (ren->window.options.flags & FC_WINDOW_MOUSELOCK)
                        SDL_SetWindowRelativeMouseMode(ren->window.handle, false);
                    if (!ren->prompt.focused)
                        SDL_StartTextInput(ren->prompt.handle);
                    ren->prompt.focused = true;
                    break;
                }
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    fc_prompt_close(ren);
                    return;
                default: break;
            }
            continue;
        }

        switch (event.type) {
            case SDL_EVENT_KEY_DOWN: {
                if (event.key.key == SDLK_ESCAPE) {
                    ren->paused = !ren->paused;
                    if (ren->window.options.flags & FC_WINDOW_MOUSELOCK)
                        SDL_SetWindowRelativeMouseMode(ren->window.handle, !ren->paused);
                }
                if (event.key.key == SDLK_GRAVE) {
                    if (ren->prompt.open)
                        fc_prompt_close(ren);
                    else {
                        fc_ex ex = fc_prompt_open(ren, NULL, 0);
                        if (!ex.is_ok)
                            fc_err_print(stderr, ex.err);
                    }
                }
                if (event.key.key == SDLK_1)
                    ren->raster.options.passes ^= GM_PASS_WIREFRAME;
                if (event.key.key == SDLK_EQUALS && ren->raster.options.render_distance < 20)
                    ren->raster.options.render_distance += 2;
                if (event.key.key == SDLK_MINUS && ren->raster.options.render_distance > 2)
                    ren->raster.options.render_distance -= 2;
                break;
            }
            case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                if (ren->window.options.flags & FC_WINDOW_MOUSELOCK)
                    SDL_SetWindowRelativeMouseMode(ren->window.handle, !ren->paused);
                if (ren->prompt.focused)
                    SDL_StopTextInput(ren->prompt.handle);
                ren->prompt.focused = false;
                break;
            }
            case SDL_EVENT_QUIT: ren->open = false; return;
            case SDL_EVENT_WINDOW_RESIZED: {
                gm_vec2u v = {
                    (uint32_t)event.window.data1 / ren->window.options.scale,
                    (uint32_t)event.window.data2 / ren->window.options.scale,
                };
                fc_renderer_resize(ren, v);

                SDL_DestroyTexture(ren->window.fb_tex);
                ren->window.fb_tex = fc_fb_tex(ren);
                break;
            }
            default: break;
        }
    }
}

static void fc_render_world(fc_renderer *ren, fc_world *world, gm_camera *cam) {
    ren->raster.debug = (gm_renderinfo){0};
    ren->raster.mesh_cap = 0;
    gm_vec3i player = fc_player_chunk(world);
    gm_vec3i half = {(int32_t)world->size.x / 2, (int32_t)world->size.y / 2, (int32_t)world->size.z / 2};
    gm_vec3i center = {half.x + player.x, half.y + player.y, half.z + player.z};
    gm_camera_clear(&world->player.cam, ren->raster.options.sky_color);

    gm_transform tf = GM_TRANSFORM_NULL;
    static const gm_renderpass p_order[] = {
        GM_PASS_OPAQUE,
        GM_PASS_TRANSPARENT,
        GM_PASS_WIREFRAME
    };

    uint8_t render = ren->raster.options.render_distance;
    for (int p = 0; p < (int)(sizeof(p_order) / sizeof(*p_order)); ++p) {
        if (!(ren->raster.options.passes & p_order[p]))
            continue;

        for (int32_t y = center.y + ren->raster.options.v_render; y >= center.y - ren->raster.options.v_render; --y) {
            for (int32_t z = center.z - render; z <= center.z + render; ++z) {
                for (int32_t x = center.x - render; x <= center.x + render; ++x) {
                    if (x < 0 || y < 0 || z < 0 ||
                        x >= (int32_t)world->size.x ||
                        y >= (int32_t)world->size.y ||
                        z >= (int32_t)world->size.z)
                        continue;

                    gm_vec3u cu = {
                        (uint32_t)x, (uint32_t)y, (uint32_t)z,
                    };
                    tf.position = (gm_vec3) {
                        (float)(x - half.x) * FC_CHUNK_X,
                        (float)(half.y - y) * FC_CHUNK_Y,
                        (float)(z - half.z) * FC_CHUNK_Z
                    };

                    fc_chunkmesh *m;
                    size_t i = fc_chunkindex(world, cu);
                    if (!world->chunk_meshes || !(m = world->chunk_meshes + i)->generated) {
                        if (ren->raster.mesh_cap < FC_MESH_CAP) {
                            fc_chunk_meshu(world, cu);
                            m = world->chunk_meshes + i;
                            ++ren->raster.mesh_cap;
                        } else continue;
                    }
                    if (m->mesh.tri_c == 0) continue;

                    gm_render_debug(
                        cam, &m->mesh, &tf, p_order[p], &ren->raster.debug,
                        (gm_shadercall[]){
                            {NULL, world->atlas},
                            {NULL, &(fc_light_cache){.world = world, .valid = false}}
                        }, 2
                    );
                }
            }
        }
    }

    gm_render_composite(cam);
    gm_camera_clear_depth(cam);
    fc_blocktex tex = FC_BLOCKTEX[fc_blockdata(world->player.place_block).id];
    uint16_t tiles[6] = {
        tex.top,
        tex.bottom,
        tex.sides,
        tex.sides,
        tex.sides,
        tex.sides
    };
    for (size_t face = 0; face < 6; ++face) {
        ren->raster.block_mesh.tris[face * 2].shaderdata = tiles[face];
        ren->raster.block_mesh.tris[face * 2 + 1].shaderdata = tiles[face];
    }

    gm_transform held_tf = GM_TRANSFORM_NULL;
    held_tf.parent = &cam->transform;
    held_tf.position = (gm_vec3){0.75f, -0.85f, 1.1f};
    for (int p = 0; p < (int)(sizeof(p_order) / sizeof(*p_order)); ++p) {
        if (!(ren->raster.options.passes & p_order[p]))
            continue;
        gm_render_debug(
            cam, &ren->raster.block_mesh, &held_tf, p_order[p],
            &ren->raster.debug, (gm_shadercall[]) {
                {NULL, world->atlas},
                {NULL, NULL}
            }, 2
        );
    }
    gm_render_composite(cam);

    gm_draw_cam(&ren->raster.fb, cam, (gm_vec2u){0, 0});
}

static inline char *fc_strndup(const char *str, size_t len) {
    size_t n = 0;

    while (n < len && str[n] != '\0')
        ++n;

    char *copy = malloc(n + 1);
    if (!copy)
        return NULL;

    memcpy(copy, str, n);
    copy[n] = '\0';

    return copy;
}
static void fc_draw_text_raw(
    SDL_Renderer *ren,
    TTF_Font *font,
    const char *text,
    float x, float y
) {
    SDL_Color color = {255, 255, 255, 255};
    float line_height = (float)TTF_GetFontLineSkip(font);
    const char *start = text;
    const char *end;

    while ((end = strchr(start, '\n')) != NULL) {
        char *line = fc_strndup(start, (size_t)(end - start));
        SDL_Surface *surface = TTF_RenderText_Blended(font, line, 0, color);
        free(line);

        if (surface) {
            SDL_Texture *texture = SDL_CreateTextureFromSurface(ren, surface);
            if (texture) {
                SDL_FRect dst = {
                    x, y,
                    (float)surface->w,
                    (float)surface->h
                };

                SDL_RenderTexture(ren, texture, NULL, &dst);
                SDL_DestroyTexture(texture);
            }

            SDL_DestroySurface(surface);
        }

        y += line_height;
        start = end + 1;
    }

    if (*start) {
        SDL_Surface *surface = TTF_RenderText_Blended(font, start, 0, color);
        if (surface) {
            SDL_Texture *texture = SDL_CreateTextureFromSurface(ren, surface);
            if (texture) {
                SDL_FRect dst = {
                    x, y,
                    (float)surface->w,
                    (float)surface->h
                };

                SDL_RenderTexture(ren, texture, NULL, &dst);
                SDL_DestroyTexture(texture);
            }

            SDL_DestroySurface(surface);
        }
    }
}

void fc_draw_text(
    fc_renderer *ren,
    TTF_Font *font,
    const char *text,
    float x, float y
) {
    fc_draw_text_raw(ren->window.ren, font, text, x, y);
}

static inline void fc_draw_hud(fc_renderer *ren, fc_world *world, fc_hud *hud) {
    snprintf(ren->window.hud_tl, sizeof(ren->window.hud_tl),
        "FPS: %u\n\nTri: %lu\nVert: %lu\nTrans: %lu\n\nRES: (%u, %u)\n%s",
        hud->fps,
        (unsigned long)ren->raster.debug.tris_accum,
        (unsigned long)ren->raster.debug.verts_accum,
        (unsigned long)ren->raster.debug.transparent_accum,
        ren->raster.options.resolution.x,
        ren->raster.options.resolution.y,
        ren->paused ? "PAUSED" : ""
    );

    snprintf(ren->window.hud_bl, sizeof(ren->window.hud_bl),
        "XYZ: (%d, %d, %d)\nRENDER: %u | HOLDING: %s | LOOKING: %s",
        (int)world->player.tf.position.x,
        (int)world->player.tf.position.y,
        (int)world->player.tf.position.z,
        ren->raster.options.render_distance,
        fc_blockdata(world->player.place_block).string,
        world->player.is_looking ? fc_blockdata(fc_world_getblock(world, world->player.looking).id).string : "Air"
    );

    uint32_t width = ren->raster.options.resolution.x * ren->window.options.scale;
    uint32_t height = ren->raster.options.resolution.y * ren->window.options.scale;

    fc_draw_text(ren, ren->window.hud_font, ren->window.hud_tl, 8.0f, 8.0f);
    fc_draw_text(ren, ren->window.hud_font, ren->window.hud_bl, 8.0f,
        (float)height - 42.0f);

    float cx = (float)width / 2;
    float cy = (float)height / 2;

    SDL_SetRenderDrawColor(ren->window.ren, 255, 255, 255, 255);
    SDL_RenderLine(ren->window.ren, cx - 4, cy, cx + 4, cy);
    SDL_RenderLine(ren->window.ren, cx, cy - 4, cx, cy + 4);
}

static inline void fc_draw_border(
    SDL_Renderer *renderer,
    float x, float y,
    float w, float h,
    float thickness
) {
    SDL_FRect rects[] = {
        { x, y, w, thickness },                  // Top
        { x, y + h - thickness, w, thickness },  // Bottom
        { x, y, thickness, h },                  // Left
        { x + w - thickness, y, thickness, h }   // Right
    };

    for (size_t i = 0; i < 4; ++i)
        SDL_RenderFillRect(renderer, &rects[i]);
}
static inline float fc_draw_keybind(
    SDL_Renderer *renderer,
    TTF_Font *font,
    const char *key,
    const char *action,
    float x,
    float y
) {
    int key_w, key_h;
    int action_w, action_h;

    TTF_GetStringSize(font, key, 0, &key_w, &key_h);
    TTF_GetStringSize(font, action, 0, &action_w, &action_h);

    float pad_x = 6.0f;
    float pad_y = 3.0f;
    float gap = 6.0f;

    SDL_FRect key_bg = {
        x, y,
        (float)key_w + pad_x * 2,
        (float)key_h + pad_y * 2
    };

    SDL_SetRenderDrawColor(renderer, 55, 60, 72, 255);
    SDL_RenderFillRect(renderer, &key_bg);

    SDL_SetRenderDrawColor(renderer, 130, 135, 150, 255);
    SDL_RenderRect(renderer, &key_bg);

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    fc_draw_text_raw(
        renderer, font, key,
        x + pad_x, y + pad_y
    );

    fc_draw_text_raw(
        renderer, font, action,
        x + key_bg.w + gap,
        y + pad_y
    );

    return key_bg.w + gap + (float)action_w;
}
static inline void fc_draw_prompt(fc_renderer *ren) {
    if (!ren->prompt.open)
        return;

    SDL_Renderer *renderer = ren->prompt.ren;
    TTF_Font *font = ren->prompt.code_font;

    int width, height;
    SDL_GetRenderOutputSize(renderer, &width, &height);

    int char_width, char_height;
    TTF_GetStringSize(font, "M", 1, &char_width, &char_height);

    float line_height = (float)TTF_GetFontLineSkip(font);
    float ascent = (float)TTF_GetFontAscent(font);
    float padding = (float)PROMPT_PADDING;
    float border = (float)PROMPT_BORDER;

    // Background
    SDL_SetRenderDrawColor(renderer, 30, 32, 38, 255);
    SDL_RenderClear(renderer);

    // Outer border
    SDL_SetRenderDrawColor(renderer, 90, 95, 110, 255);
    fc_draw_border(
        renderer,
        padding,
        padding + PROMPT_TOPPAD,
        (float)width - padding * 2,
        (float)height - padding * 2 - PROMPT_TOPPAD,
        border
    );

    // Editor dimensions
    float text_x = padding + border;
    float text_y = padding + PROMPT_TOPPAD + ascent;

    float available_height =
        (float)height - text_y - padding - border;

    uint32_t visible_lines = (uint32_t)(
        available_height / line_height
    );

    if (visible_lines == 0)
        visible_lines = 1;

    // Count document lines
    uint32_t total_lines = 1;

    for (size_t i = 0; i < ren->prompt.written; ++i) {
        if (ren->prompt.text[i] == '\n')
            ++total_lines;
    }

    // Clamp scroll
    uint32_t max_scroll = total_lines > visible_lines
        ? total_lines - visible_lines
        : 0;

    ren->prompt.scroll = GM_MIN(
        ren->prompt.scroll,
        max_scroll
    );

    ren->prompt.scroll_thresh = visible_lines;

    // Draw document
    char *text = ren->prompt.text;
    char *end = text + ren->prompt.written;

    uint32_t line = 0;

    while (text < end) {
        char *newline = memchr(
            text,
            '\n',
            (size_t)(end - text)
        );

        char *line_end = newline ? newline : end;

        if (line >= ren->prompt.scroll &&
            line < ren->prompt.scroll + visible_lines) {

            char saved = *line_end;
            *line_end = '\0';

            uint32_t oline = line - ren->prompt.scroll;
            float y = text_y + (float)oline * line_height;

            // Line number
            char line_no[7];
            snprintf(line_no, sizeof(line_no), "%4u | ", line + 1);

            SDL_SetRenderDrawColor(renderer, 200, 200, 200, 255);
            fc_draw_text_raw(
                renderer,
                font,
                line_no,
                text_x,
                y
            );

            // Line contents
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            fc_draw_text_raw(
                renderer,
                font,
                text,
                text_x + (float)char_width * 7,
                y
            );

            *line_end = saved;
        }

        if (!newline)
            break;

        text = newline + 1;
        ++line;
    }

    // Caret
    if (ren->prompt.caret.y >= ren->prompt.scroll &&
        ren->prompt.caret.y < ren->prompt.scroll + visible_lines) {

        float caret_x = text_x
            + (float)char_width * (float)(7 + ren->prompt.caret.x);

        float caret_y = text_y
            + (float)(ren->prompt.caret.y - ren->prompt.scroll)
                * line_height;

        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

        fc_draw_text_raw(
            renderer,
            font,
            "_",
            caret_x,
            caret_y
        );
    }

    // Keybinds
    fc_draw_keybind(
        renderer,
        font,
        "CTRL+R",
        "Run",
        padding,
        4
    );

    fc_draw_keybind(
        renderer,
        font,
        "CTRL+K",
        "Clear",
        padding * 2 + 128,
        4
    );

    SDL_RenderPresent(renderer);
}

void fc_render(fc_renderer *ren, fc_world *world, gm_camera *cam, fc_hud *hud) {
    if (!ren->paused)
        fc_render_world(ren, world, cam);
    fc_tex_copy(ren);
    fc_draw_hud(ren, world, hud);
    SDL_RenderPresent(ren->window.ren);
    fc_draw_prompt(ren);
}
