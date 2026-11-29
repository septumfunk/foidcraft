#include "render.h"
#include "gamma/coord.h"
#include "gamma/render.h"
#include "world.h"
#include <assert.h>
#include <stdlib.h>

fc_renderer fc_renderer_new(gm_vec2u resolution, float fov, gm_color sky_color) {
    return (fc_renderer) {
        GM_PASS_OPAQUE | GM_PASS_TRANSPARENT,
        {0}, sky_color,
        gm_framebuffer_alloc(resolution, sky_color),

        gm_camera_perspective(resolution, sky_color, fov, 0.1f, 100.0f),

        2,
        NULL
    };
}

// light 0..1 at a world block; MUST return 0 for solid blocks and unloaded chunks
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
    float p[3] = { f_pos.x, f_pos.y, f_pos.z };

    int axis = 0;
    float best = 1.0f;
    for (int i = 0; i < 3; ++i) {
        float d = fabsf(p[i] - roundf(p[i]));
        if (d < best) {
            best = d;
            axis = i;
        }
    }

    int32_t b[3] = {
        (int32_t)floorf(p[0]),
        (int32_t)floorf(p[1]),
        (int32_t)floorf(p[2]),
    };

    b[axis] = (int32_t)roundf(p[axis]);
    float l_hi = fc_light_at(world, b);
    b[axis] -= 1;
    float l_lo = fc_light_at(world, b);

    float base = (float)world->global_light / 15.0f;

    float light = fminf(1.0f, fmaxf(fmaxf(l_hi, l_lo), base) * fc_face_shade[axis][l_hi >= l_lo]);

    color.r = (uint8_t)((float)color.r * light);
    color.g = (uint8_t)((float)color.g * light);
    color.b = (uint8_t)((float)color.b * light);
    return color;
}

void fc_render_world(fc_renderer *renderer, const fc_world *world) {
    renderer->debug = (gm_renderinfo){0};
    gm_vec3i player = fc_player_chunk(world);
    gm_vec3i half = {(int32_t)world->size.x / 2, (int32_t)world->size.y / 2, (int32_t)world->size.z / 2};
    gm_vec3i center = {half.x + player.x, half.y + player.y, half.z + player.z};
    gm_camera_clear(&renderer->main_cam, renderer->sky_color);

    gm_transform tf = GM_TRANSFORM_NULL;
    static const gm_renderpass p_order[] = {
        GM_PASS_OPAQUE,
        GM_PASS_TRANSPARENT,
        GM_PASS_WIREFRAME
    };
    for (int p = 0; p < (int)(sizeof(p_order) / sizeof(*p_order)); ++p) {
        if (!(renderer->passes & p_order[p]))
            continue;

        for (int32_t y = center.y + renderer->render_distance; y >= center.y - renderer->render_distance; --y) {
            for (int32_t z = center.z - renderer->render_distance; z <= center.z + renderer->render_distance; ++z) {
                for (int32_t x = center.x - renderer->render_distance; x <= center.x + renderer->render_distance; ++x) {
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
                    if (!renderer->chunk_meshes || !(m = renderer->chunk_meshes + i)->generated) {
                        fc_chunk_meshu(renderer, world, cu);
                        m = renderer->chunk_meshes + i;
                    }

                    gm_render_debug(
                        &renderer->main_cam, &m->mesh, &tf, p_order[p], &renderer->debug,
                        (gm_shadercall[]){
                            {fc_flat_light_shader, (void *)world}
                        }, 1
                    );
                }
            }
        }
    }

    gm_render_composite(&renderer->main_cam);
    gm_draw_cam(&renderer->fb, &renderer->main_cam, (gm_vec2u){0, 0});
}

#define VEC_NAME gm_tris
#define VEC_T gm_tri3
#define VSIZE_T uint32_t
#define VSIZE_MAX UINT32_MAX
#include <sf/containers/vec.h>

typedef enum {
    UP, DOWN, LEFT, RIGHT,
    FRONT, BACK,
} fc_blockface;
static inline void generate_face(gm_tris *tris, fc_blockface face, gm_vec3i pos, gm_color color) {
    float x0 = (float)pos.x, x1 = x0 + 1.0f;
    float y0 = (float)pos.y, y1 = y0 + 1.0f;
    float z0 = (float)pos.z, z1 = z0 + 1.0f;
    switch (face) {
        case UP:
            gm_tris_push(tris, (gm_tri3) {
                {x0, y1, z0},
                {x0, y1, z1},
                {x1, y1, z1},
                color, color, color
            });
            gm_tris_push(tris, (gm_tri3) {
                {x0, y1, z0},
                {x1, y1, z1},
                {x1, y1, z0},
                color, color, color
            });
            break;
        case DOWN:
            gm_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x1, y0, z0},
                {x1, y0, z1},
                color, color, color
            });
            gm_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x1, y0, z1},
                {x0, y0, z1},
                color, color, color
            });
            break;
        case LEFT:
            gm_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x0, y0, z1},
                {x0, y1, z1},
                color, color, color
            });
            gm_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x0, y1, z1},
                {x0, y1, z0},
                color, color, color
            });
            break;
        case RIGHT:
            gm_tris_push(tris, (gm_tri3) {
                {x1, y0, z0},
                {x1, y1, z0},
                {x1, y1, z1},
                color, color, color
            });
            gm_tris_push(tris, (gm_tri3) {
                {x1, y0, z0},
                {x1, y1, z1},
                {x1, y0, z1},
                color, color, color
            });
            break;
        case FRONT:
            gm_tris_push(tris, (gm_tri3) {
                {x0, y0, z1},
                {x1, y0, z1},
                {x1, y1, z1},
                color, color, color
            });
            gm_tris_push(tris, (gm_tri3) {
                {x0, y0, z1},
                {x1, y1, z1},
                {x0, y1, z1},
                color, color, color
            });
            break;
        case BACK:
            gm_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x1, y1, z0},
                {x1, y0, z0},
                color, color, color
            });
            gm_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x0, y1, z0},
                {x1, y1, z0},
                color, color, color
            });
            break;
    }
}

static inline fc_blockid fc_block_at(const fc_world *world, gm_vec3u cpos, int32_t x, int32_t y, int32_t z) {
    gm_vec3i c = {(int32_t)cpos.x, (int32_t)cpos.y, (int32_t)cpos.z};
    if (x < 0) { --c.x; x += FC_CHUNK_X; } else if (x >= FC_CHUNK_X) { ++c.x; x -= FC_CHUNK_X; }
    if (y < 0) { --c.y; y += FC_CHUNK_Y; } else if (y >= FC_CHUNK_Y) { ++c.y; y -= FC_CHUNK_Y; }
    if (z < 0) { --c.z; z += FC_CHUNK_Z; } else if (z >= FC_CHUNK_Z) { ++c.z; z -= FC_CHUNK_Z; }

    if (c.x < 0 || c.y < 0 || c.z < 0 ||
        c.x >= (int32_t)world->size.x ||
        c.y >= (int32_t)world->size.y ||
        c.z >= (int32_t)world->size.z
    ) return FC_BLOCK_AIR;

    fc_chunkdata chunk = fc_getchunku(world, (gm_vec3u){(uint32_t)c.x, (uint32_t)c.y, (uint32_t)c.z});
    return fc_chunk_getblock(chunk, (gm_vec3u){(uint32_t)x, (uint32_t)y, (uint32_t)z}).id;
}
void fc_chunk_meshr(fc_renderer *renderer, const fc_world *world, const fc_chunkdata chunk, size_t index) {
    gm_tris tris = gm_tris_new();
    // recover chunk position
    gm_vec3u cpos = {
        (uint32_t)(index % world->size.x),
        (uint32_t)(index / ((size_t)world->size.x * world->size.z)),
        (uint32_t)(index / world->size.x % world->size.z),
    };

    for (int32_t y = FC_CHUNK_Y - 1; y >= 0; --y) {
        for (uint32_t z = 0; z < FC_CHUNK_Z; ++z) {
            for (uint32_t x = 0; x < FC_CHUNK_X; ++x) {
                uint32_t yy = (uint32_t)y;
                fc_blockid block = fc_chunk_getblock(chunk, (gm_vec3u){x, yy, z}).id;
                if (block == 0) continue;

                int32_t ix = (int32_t)x, iz = (int32_t)z;
                fc_blockid up = fc_block_at(world, cpos, ix, y - 1, iz);
                fc_blockid down = fc_block_at(world, cpos, ix, y + 1, iz);

                fc_blockid left = fc_block_at(world, cpos, ix - 1, y, iz);
                fc_blockid right = fc_block_at(world, cpos, ix + 1, y, iz);

                fc_blockid front = fc_block_at(world, cpos, ix, y, iz + 1);
                fc_blockid back = fc_block_at(world, cpos, ix, y, iz - 1);

                gm_vec3i pos = {(int32_t)x, -(int32_t)y - 1, (int32_t)z};
                fc_blockinfo info = fc_blockdata(block);

                if (up != block && fc_istransparent(up))
                    generate_face(&tris, UP, pos, info.color);
                if (down != block && fc_istransparent(down))
                    generate_face(&tris, DOWN, pos, info.color);
                if (left != block && fc_istransparent(left))
                    generate_face(&tris, LEFT, pos, info.color);
                if (right != block && fc_istransparent(right))
                    generate_face(&tris, RIGHT, pos, info.color);
                if (front != block && fc_istransparent(front))
                    generate_face(&tris, FRONT, pos, info.color);
                if (back != block && fc_istransparent(back))
                    generate_face(&tris, BACK, pos, info.color);
            }
        }
    }

    gm_mesh mesh = gm_mesh_new(tris.count, tris.data);
    gm_tris_free(&tris);

    if (!renderer->chunk_meshes) {
        renderer->chunk_meshes = calloc(world->size.x * world->size.y * world->size.z, sizeof(fc_chunkmesh));
        assert(renderer->chunk_meshes);
    }

    fc_chunkmesh *m = renderer->chunk_meshes + index;
    if (m->generated)
        free(m->mesh.tris);

    *m = (fc_chunkmesh) {mesh, true};
}

void fc_chunk_meshu(fc_renderer *renderer, const fc_world *world, gm_vec3u position) {
    fc_chunkdata chunk = fc_getchunku(world, position);
    size_t index = fc_chunkindex(world, position);
    assert(chunk);

    fc_chunk_meshr(renderer, world, chunk, index);
}
void fc_chunk_mesh(fc_renderer *renderer, const fc_world *world, gm_vec3i position) {
    fc_chunk_meshu(renderer, world, fc_tovecu(world, position));
}
