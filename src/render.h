#ifndef FC_RENDER_H
#define FC_RENDER_H

#include "world.h"

typedef struct {
    gm_mesh mesh;
    bool generated;
} fc_chunkmesh;
typedef struct {
    gm_renderpass passes;
    gm_renderinfo debug;
    gm_color sky_color;
    gm_framebuffer fb;

    gm_camera main_cam;
    uint8_t render_distance;

    fc_chunkmesh *chunk_meshes;
} fc_renderer;

fc_renderer fc_renderer_new(gm_vec2u resolution, float fov, gm_color sky_color);
void fc_render_world(fc_renderer *renderer, const fc_world *world);

void fc_chunk_meshu(fc_renderer *renderer, const fc_world *world, gm_vec3u position);
void fc_chunk_mesh(fc_renderer *renderer, const fc_world *world, gm_vec3i position);

#endif // FC_RENDER_H
