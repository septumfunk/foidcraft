#include "render.h"
#include "gamma/coord.h"
#include "gamma/render.h"
#include "world.h"
#include <assert.h>
#include <stdlib.h>

bk_renderer bk_renderer_new(gm_vec2u resolution, float fov, gm_color sky_color) {
    return (bk_renderer) {
        GM_PASS_OPAQUE | GM_PASS_TRANSPARENT,
        {0}, sky_color,
        gm_framebuffer_alloc(resolution, sky_color),

        gm_camera_perspective(resolution, sky_color, fov, 0.1f, 30.0f),

        5,
        NULL
    };
}

void bk_render_world(bk_renderer *renderer, const bk_world *world) {
    renderer->debug = (gm_renderinfo){0};
    int32_t renderhalf = renderer->render_distance / 2;
    gm_vec3i player = bk_player_chunk(world);
    gm_vec3i half = {(int32_t)world->size.x / 2, (int32_t)world->size.y / 2, (int32_t)world->size.z / 2};
    gm_vec3i center = {half.x + player.x, half.y + player.y, half.z + player.z};

    gm_transform tf = GM_TRANSFORM_NULL;
    for (int32_t y = center.y + renderhalf; y >= center.y - renderhalf; --y) {
        for (int32_t z = center.z - renderhalf; z <= center.z + renderhalf; ++z) {
            for (int32_t x = center.x - renderhalf; x <= center.x + renderhalf; ++x) {
                if (x < 0 || y < 0 || z < 0 ||
                    x >= (int32_t)world->size.x ||
                    y >= (int32_t)world->size.y ||
                    z >= (int32_t)world->size.z)
                    continue;

                gm_vec3u cu = {
                    (uint32_t)x, (uint32_t)y, (uint32_t)z,
                };
                tf.position = (gm_vec3) {
                    (float)(x - half.x) * BK_CHUNK_X,
                    (float)(y - half.y) * BK_CHUNK_Y,
                    (float)(z - half.z) * BK_CHUNK_Z
                };

                bk_chunkmesh *m;
                size_t i = bk_chunkindex(world, cu);
                if (!renderer->chunk_meshes || !(m = renderer->chunk_meshes + i)->generated) {
                    bk_chunk_meshu(renderer, world, cu);
                    m = renderer->chunk_meshes + i;
                }

                gm_render_debug(&renderer->main_cam, &m->mesh, &tf, GM_PASS_OPAQUE, &renderer->debug);
            }
        }
    }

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
} bk_blockface;
static inline void generate_face(gm_tris *tris, bk_blockface face, gm_vec3i pos, gm_color color) {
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

void bk_chunk_meshr(bk_renderer *renderer, const bk_world *world, const bk_chunkdata chunk, size_t index) {
    gm_tris tris = gm_tris_new();
    for (int32_t y = BK_CHUNK_Y - 1; y >= 0; --y) {
        for (uint32_t z = 0; z < BK_CHUNK_Z; ++z) {
            for (uint32_t x = 0; x < BK_CHUNK_X; ++x) {
                uint32_t yy = (uint32_t)y;
                bk_blockid block = bk_chunk_getblock(chunk, (gm_vec3u){x, yy, z});
                if (block == 0) continue;

                bk_blockid up = (y == 0) ? BK_BLOCK_AIR : bk_chunk_getblock(chunk, (gm_vec3u){x, yy - 1, z});
                bk_blockid down = (y == BK_CHUNK_Y - 1) ? BK_BLOCK_AIR : bk_chunk_getblock(chunk, (gm_vec3u){x, yy + 1, z});

                bk_blockid left = (x == 0) ? BK_BLOCK_AIR : bk_chunk_getblock(chunk, (gm_vec3u){x - 1, yy, z});
                bk_blockid right = (x == BK_CHUNK_X - 1) ? BK_BLOCK_AIR : bk_chunk_getblock(chunk, (gm_vec3u){x + 1, yy, z});

                bk_blockid front = (z == BK_CHUNK_Z - 1) ? BK_BLOCK_AIR : bk_chunk_getblock(chunk, (gm_vec3u){x, yy, z + 1});
                bk_blockid back = (z == 0) ? BK_BLOCK_AIR : bk_chunk_getblock(chunk, (gm_vec3u){x, yy, z - 1});

                gm_vec3i pos = {(int32_t)x, BK_CHUNK_Y - 1 - (int32_t)y, (int32_t)z};
                bk_blockinfo info = bk_blockdata(block);
                if (up != block && bk_istransparent(up))
                    generate_face(&tris, UP, pos, info.color);
                if (down != block && bk_istransparent(down))
                    generate_face(&tris, DOWN, pos, info.color);
                if (left != block && bk_istransparent(left))
                    generate_face(&tris, LEFT, pos, info.color);
                if (right != block && bk_istransparent(right))
                    generate_face(&tris, RIGHT, pos, info.color);
                if (front != block && bk_istransparent(front))
                    generate_face(&tris, FRONT, pos, info.color);
                if (back != block && bk_istransparent(back))
                    generate_face(&tris, BACK, pos, info.color);
            }
        }
    }

    gm_mesh mesh = gm_mesh_new(tris.count, tris.data);
    gm_tris_free(&tris);

    if (!renderer->chunk_meshes) {
        renderer->chunk_meshes = calloc(world->size.x * world->size.y * world->size.z, sizeof(bk_chunkmesh));
        assert(renderer->chunk_meshes);
    }

    bk_chunkmesh *m = renderer->chunk_meshes + index;
    //if (m->tri_c != 0)
    //    gm_mesh_free(m);
    *m = (bk_chunkmesh) {mesh, true};
}

void bk_chunk_meshu(bk_renderer *renderer, const bk_world *world, gm_vec3u position) {
    bk_chunkdata chunk = bk_getchunku(world, position);
    size_t index = bk_chunkindex(world, position);
    assert(chunk);

    bk_chunk_meshr(renderer, world, chunk, index);
}
void bk_chunk_mesh(bk_renderer *renderer, const bk_world *world, gm_vec3i position) {
    bk_chunk_meshu(renderer, world, bk_tovecu(world, position));
}
