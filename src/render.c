#include "render.h"
#include "SDL3/SDL_events.h"
#include "SDL3/SDL_render.h"
#include "gamma/coord.h"
#include "gamma/render.h"
#include "world.h"
#include <assert.h>
#include <stdlib.h>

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
    // Front (+Z)
    {.a = {0, 0, .5}, .b = {.5, 0, .5}, .c = {.5, .5, .5}},
    {.a = {0, 0, .5}, .b = {.5, .5, .5}, .c = {0, .5, .5}},

    // Back (-Z)
    {.a = {.5, 0, 0}, .b = {0, 0, 0}, .c = {0, .5, 0}},
    {.a = {.5, 0, 0}, .b = {0, .5, 0}, .c = {.5, .5, 0}},

    // Right (+X)
    {.a = {.5, 0, .5}, .b = {.5, 0, 0}, .c = {.5, .5, 0}},
    {.a = {.5, 0, .5}, .b = {.5, .5, 0}, .c = {.5, .5, .5}},

    // Left (-X)
    {.a = {0, 0, 0}, .b = {0, 0, .5}, .c = {0, .5, .5}},
    {.a = {0, 0, 0}, .b = {0, .5, .5}, .c = {0, .5, 0}},

    // Top (+Y)
    {.a = {0, .5, .5}, .b = {.5, .5, .5}, .c = {.5, .5, 0}},
    {.a = {0, .5, .5}, .b = {.5, .5, 0}, .c = {0, .5, 0}},

    // Bottom (-Y)
    {.a = {0, 0, 0}, .b = {.5, 0, 0}, .c = {.5, 0, .5}},
    {.a = {0, 0, 0}, .b = {.5, 0, .5}, .c = {0, 0, .5}},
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
    fc_windowoptions w_options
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
    };

    ren.window.hud_font = TTF_OpenFont("assets/font.ttf", 16.0f);
    sdl_is_init = true;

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

static inline float fc_light_at(const fc_world *world, const int32_t b[3]) {
    return (float)fc_world_getblock(world, (gm_vec3i){ b[0], b[1], b[2] }).light / 15.0f;
}

static const float fc_face_shade[3][2] = {
    { 0.6f, 0.6f }, // -x, +x
    { 0.5f, 1.0f }, // -y, +y
    { 0.8f, 0.8f }, // -z, +z
};
static gm_color fc_flat_light_shader(gm_color color, gm_vec3 f_pos, void *ud) {
    const fc_world *world = ud;

    float p[3] = {f_pos.x, f_pos.y, f_pos.z};

    int axis = 0;
    float best = fabsf(p[0] - roundf(p[0]));

    for (int i = 1; i < 3; ++i) {
        float d = fabsf(p[i] - roundf(p[i]));

        if (d < best) {
            best = d;
            axis = i;
        }
    }
    if (best > 0.001f)
        return color;

    int32_t hi[3] = {
        (int32_t)floorf(p[0]),
        (int32_t)floorf(p[1]),
        (int32_t)floorf(p[2])
    };

    hi[axis] = (int32_t)roundf(p[axis]);

    int32_t lo[3] = {hi[0], hi[1], hi[2]};
    lo[axis]--;

    float l_hi = fc_light_at(world, hi);
    float l_lo = fc_light_at(world, lo);

    bool hi_trans = fc_istransparent(
        fc_world_getblock(world, (gm_vec3i){hi[0], hi[1], hi[2]}).id
    );
    bool lo_trans = fc_istransparent(
        fc_world_getblock(world, (gm_vec3i){lo[0], lo[1], lo[2]}).id
    );

    int side = 0;
    if (hi_trans && !lo_trans)
        side = 1;
    int32_t *sky = hi_trans ? hi : lo;

    bool exposed = fc_world_skyheight(
        world, sky[0], sky[2]
    ) < sky[1];
    float base = exposed
        ? (float)world->global_light / 15.0f
        : 0.2f;

    float light = fmaxf(fmaxf(l_hi, l_lo), base);
    light *= fc_face_shade[axis][side];
    light = fminf(1.0f, light);

    color.r = (uint8_t)((float)color.r * light);
    color.g = (uint8_t)((float)color.g * light);
    color.b = (uint8_t)((float)color.b * light);

    const fc_player *pl = &world->player;
    int32_t lb[3] = {
        pl->looking.x, pl->looking.y, pl->looking.z
    };
    int32_t ln[3] = {
        pl->face.x, pl->face.y, pl->face.z
    };

    if (pl->is_looking && ln[axis] != 0 &&
        hi[axis] == lb[axis] + (ln[axis] > 0) &&
        hi[(axis + 1) % 3] == lb[(axis + 1) % 3] &&
        hi[(axis + 2) % 3] == lb[(axis + 2) % 3]
    ) {
        color.r = (uint8_t)fminf(255.0f, color.r * 1.2f + 30.0f);
        color.g = (uint8_t)fminf(255.0f, color.g * 1.2f + 30.0f);
        color.b = (uint8_t)fminf(255.0f, color.b * 1.2f + 30.0f);
    }

    return color;
}

void fc_renderer_update(fc_renderer *ren) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_EVENT_KEY_DOWN: {
                if (event.key.key == SDLK_ESCAPE) {
                    ren->paused = !ren->paused;
                    if (ren->window.options.flags & FC_WINDOW_MOUSELOCK)
                        SDL_SetWindowRelativeMouseMode(ren->window.handle, !ren->paused);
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
                        ren->raster.options.lighting ? (gm_shadercall[]){
                            {fc_flat_light_shader, (void *)world}
                        } : NULL, ren->raster.options.lighting ? 1 : 0
                    );
                }
            }
        }
    }

    gm_render_composite(cam);
    gm_camera_clear_depth(cam);
    gm_color color = fc_blockdata(world->player.place_block).color;
    for (size_t i = 0; i < ren->raster.block_mesh.tri_c; ++i) {
        ren->raster.block_mesh.tris[i].ac = color;
        ren->raster.block_mesh.tris[i].bc = color;
        ren->raster.block_mesh.tris[i].cc = color;
    }
    gm_transform held_tf = GM_TRANSFORM_NULL;
    held_tf.parent = &cam->transform;
    held_tf.position = (gm_vec3){0.75f, -0.85f, 1.1f};
    for (int p = 0; p < (int)(sizeof(p_order) / sizeof(*p_order)); ++p) {
        if (!(ren->raster.options.passes & p_order[p]))
            continue;
        gm_render_debug(
            cam, &ren->raster.block_mesh, &held_tf, p_order[p],
            &ren->raster.debug, NULL, 0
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
void fc_draw_text(
    fc_renderer *ren,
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
            SDL_Texture *texture = SDL_CreateTextureFromSurface(ren->window.ren, surface);
            if (texture) {
                SDL_FRect dst = {
                    x, y,
                    (float)surface->w,
                    (float)surface->h
                };

                SDL_RenderTexture(ren->window.ren, texture, NULL, &dst);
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
            SDL_Texture *texture = SDL_CreateTextureFromSurface(ren->window.ren, surface);
            if (texture) {
                SDL_FRect dst = {
                    x, y,
                    (float)surface->w,
                    (float)surface->h
                };

                SDL_RenderTexture(ren->window.ren, texture, NULL, &dst);
                SDL_DestroyTexture(texture);
            }

            SDL_DestroySurface(surface);
        }
    }
}

static void fc_draw_hud(fc_renderer *ren, fc_world *world, fc_hud *hud) {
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

void fc_render(fc_renderer *ren, fc_world *world, gm_camera *cam, fc_hud *hud) {
    if (!ren->paused)
        fc_render_world(ren, world, cam);
    fc_tex_copy(ren);
    fc_draw_hud(ren, world, hud);
    SDL_RenderPresent(ren->window.ren);
}
