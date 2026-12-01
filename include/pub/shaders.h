#ifndef GM_SHADERS_H
#define GM_SHADERS_H

#include <gamma/render.h>
#include "world.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

static inline float fc_light_at(const fc_world *world, const int32_t b[3]) {
    return (float)fc_world_getblock(world, (gm_vec3i){ b[0], b[1], b[2] }).light / 15.0f;
}
static const float fc_face_shade[3][2] = {
    { 0.6f, 0.6f }, // -x, +x
    { 0.5f, 1.0f }, // -y, +y
    { 0.8f, 0.8f }, // -z, +z
};
static gm_color fc_light_shader(gm_color color, gm_vec3 f_pos, void *ud) {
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

#pragma GCC diagnostic pop

#endif // GM_SHADERS_H
