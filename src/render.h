#ifndef BK_RENDER_H
#define BK_RENDER_H

#include "world.h"

typedef struct {
    gm_mesh mesh;
    bool generated;
} bk_chunkmesh;
typedef struct {
    gm_renderpass passes;
    gm_renderinfo debug;
    gm_color sky_color;
    gm_framebuffer fb;

    gm_camera main_cam;
    uint8_t render_distance;

    bk_chunkmesh *chunk_meshes;
} bk_renderer;

bk_renderer bk_renderer_new(gm_vec2u resolution, float fov, gm_color sky_color);
void bk_render_world(bk_renderer *renderer, const bk_world *world);

void bk_chunk_meshu(bk_renderer *renderer, const bk_world *world, gm_vec3u position);
void bk_chunk_mesh(bk_renderer *renderer, const bk_world *world, gm_vec3i position);

#endif // BK_RENDER_H
