
#ifndef GM_SHADERS_H
#define GM_SHADERS_H

#include "gamma/render.h"
#include "world.h"
#include <math.h>
#include <stdint.h>
#include <stdbool.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define FC_LIGHT_LEVELS 16
#define FC_LIGHT_MAX 255
#define FC_FACE_EPSILON 0.001f

static gm_color fc_atlas_shader(
    gm_color color,
    gm_vec3 f_pos,
    gm_vec2 uv,
    uint32_t tile,
    void *ud
) {
    (void)color;
    (void)f_pos;
    if (!ud) return color;
    const gm_texture *tex = ud;

    uint32_t ox = (tile % FC_ATLAS_W) * FC_ATLAS_TILESIZE;
    uint32_t oy = (tile / FC_ATLAS_W) * FC_ATLAS_TILESIZE;

    uint32_t x = (uint32_t)(int32_t)floorf(
        uv.x * FC_ATLAS_TILESIZE
    ) & (FC_ATLAS_TILESIZE - 1);

    uint32_t y = (uint32_t)(int32_t)floorf(
        uv.y * FC_ATLAS_TILESIZE
    ) & (FC_ATLAS_TILESIZE - 1);

    return gm_to_rgba(
        tex->pixels[(size_t)(oy + y) * tex->size.x + ox + x]
    );
}

static uint8_t fc_light_lut[16][3][256];
static bool fc_light_lut_ready;

static const float fc_face_shade[3][2] = {
    { 0.6f, 0.6f },
    { 0.5f, 1.0f },
    { 0.8f, 0.8f }
};

typedef struct {
    const fc_world *world;
    int32_t x, y, z;
    int32_t axis;
    uint8_t light;
    bool valid;
    bool highlight;
} fc_light_cache;

static inline void fc_light_init(void) {
    if (fc_light_lut_ready)
        return;

    for (int l = 0; l < FC_LIGHT_LEVELS; ++l) {
        for (int axis = 0; axis < 3; ++axis) {
            for (int side = 0; side < 2; ++side) {
                float factor = ((float)l / 15.0f) *
                    fc_face_shade[axis][side];

                for (int c = 0; c < 256; ++c) {
                    int value = (int)((float)c * factor);
                    fc_light_lut[l][axis * 1 + side][c] =
                        (uint8_t)(value > 255 ? 255 : value);
                }
            }
        }
    }

    fc_light_lut_ready = true;
}

static inline void fc_light_s_update(
    fc_light_cache *cache,
    const fc_world *world,
    const int32_t hi[3],
    int axis
) {
    int32_t lo[3] = { hi[0], hi[1], hi[2] };
    --lo[axis];

    gm_vec3i hp = { hi[0], hi[1], hi[2] };
    gm_vec3i lp = { lo[0], lo[1], lo[2] };

    fc_block hb = fc_world_getblock(world, hp);
    fc_block lb = fc_world_getblock(world, lp);

    bool ht = fc_istransparent(hb.id);
    bool lt = fc_istransparent(lb.id);

    const int32_t *sky = ht ? hi : lo;
    bool exposed = fc_world_skyheight(world, sky[0], sky[2]) < sky[1];

    int level = hb.light > lb.light ? hb.light : lb.light;
    int sky_level = exposed ? world->global_light : 3;

    if (sky_level > level)
        level = sky_level;

    if (level > 15)
        level = 15;

    int side = ht && !lt;

    float factor = fc_face_shade[axis][side];
    cache->light = (uint8_t)((float)level * factor * (255.0f / 15.0f));

    const fc_player *pl = &world->player;

    int32_t *lbp = (int32_t *)&pl->looking;
    int32_t *lnp = (int32_t *)&pl->face;

    cache->highlight =
        pl->is_looking &&
        lnp[axis] != 0 &&
        hi[axis] == lbp[axis] + (lnp[axis] > 0) &&
        hi[(axis + 1) % 3] == lbp[(axis + 1) % 3] &&
        hi[(axis + 2) % 3] == lbp[(axis + 2) % 3];

    cache->world = world;
    cache->x = hi[0];
    cache->y = hi[1];
    cache->z = hi[2];
    cache->axis = axis;
    cache->valid = true;
}

static inline gm_color fc_light_shader(
    gm_color color,
    gm_vec3 f_pos,
    gm_vec2 uv,
    uint32_t shaderdata,
    void *ud
) {
    (void)uv; (void)shaderdata;
    if (!ud) return color;

    fc_light_cache *cache = ud;
    const fc_world *world = cache->world;

    float rx = roundf(f_pos.x);
    float ry = roundf(f_pos.y);
    float rz = roundf(f_pos.z);

    float dx = fabsf(f_pos.x - rx);
    float dy = fabsf(f_pos.y - ry);
    float dz = fabsf(f_pos.z - rz);

    int axis;
    float best;
    float plane;

    if (dx <= dy && dx <= dz) {
        axis = 0;
        best = dx;
        plane = rx;
    } else if (dy <= dz) {
        axis = 1;
        best = dy;
        plane = ry;
    } else {
        axis = 2;
        best = dz;
        plane = rz;
    }

    if (best > FC_FACE_EPSILON)
        return color;

    int32_t hi[3] = {
        (int32_t)floorf(f_pos.x),
        (int32_t)floorf(f_pos.y),
        (int32_t)floorf(f_pos.z)
    };

    hi[axis] = (int32_t)plane;

    if (!cache->valid ||
        cache->world != world ||
        cache->axis != axis ||
        cache->x != hi[0] ||
        cache->y != hi[1] ||
        cache->z != hi[2]) {
        fc_light_s_update(cache, world, hi, axis);
    }

    uint8_t light = cache->light;

    color.r = (uint8_t)((color.r * light) >> 8);
    color.g = (uint8_t)((color.g * light) >> 8);
    color.b = (uint8_t)((color.b * light) >> 8);

    if (cache->highlight) {
        unsigned r = color.r + (color.r >> 2) + 30;
        unsigned g = color.g + (color.g >> 2) + 30;
        unsigned b = color.b + (color.b >> 2) + 30;

        color.r = (uint8_t)(r > 255 ? 255 : r);
        color.g = (uint8_t)(g > 255 ? 255 : g);
        color.b = (uint8_t)(b > 255 ? 255 : b);
    }

    return color;
}

#pragma GCC diagnostic pop

#endif
