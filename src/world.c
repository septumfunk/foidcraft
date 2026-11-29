#include "world.h"
#include <assert.h>
#include <time.h>

const fc_blockinfo FC_BLOCKDATA[FC_BLOCK_COUNT] = {
#define BLOCK(name, string, light, ...) {FC_BLOCK_##name, string, __VA_ARGS__, light},
#include "block.def"
#undef BLOCK
};

static inline float frand(void) {
    return (float)rand() / (float)RAND_MAX;
}
fc_chunkdata fc_chunk_new(fc_blockid fill) {
    size_t count =
        (size_t)FC_CHUNK_X *
        FC_CHUNK_Y *
        FC_CHUNK_Z;

    fc_chunkdata chunk = malloc(count * sizeof *chunk);
    assert(chunk);

    for (size_t i = 0; i < count; ++i)
        chunk[i] = (fc_block){fill, fc_blockdata(fill).emit};

    return chunk;
}

fc_world fc_world_generate(gm_vec3u size) {
    srand((unsigned)time(NULL));

    size_t count =
        (size_t)size.x *
        size.y *
        size.z;

    fc_world world = {
        .chunks = calloc(count, sizeof *world.chunks),
        .size = size,
        .global_light = 12,
    };

    assert(world.chunks);

    for (uint32_t cy = 0; cy < size.y; ++cy) {
        for (uint32_t cz = 0; cz < size.z; ++cz) {
            for (uint32_t cx = 0; cx < size.x; ++cx) {
                size_t index = cx + size.x * (cz + size.z * cy);

                fc_chunkdata chunk = fc_chunk_new(cy < size.y / 2 ? FC_BLOCK_AIR : FC_BLOCK_STONE);
                assert(chunk);

                if (cy == size.y / 2) {
                    bool water = (rand() % 8) == 0;
                    float px = 0.0f, pz = 0.0f, rx = 0.0f, rz = 0.0f, depth = 0.0f;
                    if (water) {
                        float maxr = (float)(FC_CHUNK_X < FC_CHUNK_Z ? FC_CHUNK_X : FC_CHUNK_Z) / 2.0f - 1.0f;
                        rx = 1.5f + frand() * (maxr - 1.5f);
                        rz = 1.5f + frand() * (maxr - 1.5f);
                        px = 1.0f + rx + frand() * ((float)FC_CHUNK_X - 2.0f - 2.0f * rx);
                        pz = 1.0f + rz + frand() * ((float)FC_CHUNK_Z - 2.0f - 2.0f * rz);
                        depth = (float)(1 + rand() % 3);
                    }

                    for (uint32_t z = 0; z < FC_CHUNK_Z; ++z) {
                        for (uint32_t x = 0; x < FC_CHUNK_X; ++x) {
                            fc_chunk_setblock(chunk, (gm_vec3u){x, 0, z}, fc_makeblock(FC_BLOCK_GRASS));

                            for (uint32_t y = 1; y <= 2; ++y) {
                                fc_chunk_setblock(chunk, (gm_vec3u){x, y, z},
                                    fc_makeblock(FC_BLOCK_DIRT));
                            }

                            if (water) {
                                float dx = ((float)x + 0.5f - px) / rx;
                                float dz = ((float)z + 0.5f - pz) / rz;
                                float t = dx * dx + dz * dz;
                                if (t < 1.0f) {
                                    uint32_t d = (uint32_t)ceilf(depth * (1.0f - t));
                                    for (uint32_t y = 0; y < d; ++y)
                                        fc_chunk_setblock(chunk, (gm_vec3u){x, y, z}, fc_makeblock(FC_BLOCK_WATER));
                                    fc_chunk_setblock(chunk, (gm_vec3u){x, d, z}, fc_makeblock(FC_BLOCK_DIRT));
                                }
                            }
                        }
                    }
                }

                world.chunks[index] = chunk;
            }
        }
    }

    return world;
}

// Amanatides & Woo
fc_raycast fc_world_raycast(const fc_world *world, gm_vec3 o, gm_vec3 d, float max_dist) {
    fc_raycast r = {0};
    gm_vec3i b = {(int32_t)floorf(o.x), (int32_t)floorf(o.y), (int32_t)floorf(o.z)};
    gm_vec3i step = {d.x > 0.0f ? 1 : -1, d.y > 0.0f ? 1 : -1, d.z > 0.0f ? 1 : -1};

    gm_vec3 delta = {
        d.x != 0.0f ? fabsf(1.0f / d.x) : INFINITY,
        d.y != 0.0f ? fabsf(1.0f / d.y) : INFINITY,
        d.z != 0.0f ? fabsf(1.0f / d.z) : INFINITY,
    };
    gm_vec3 next = {
        (d.x > 0.0f ? (float)b.x + 1.0f - o.x : o.x - (float)b.x) * delta.x,
        (d.y > 0.0f ? (float)b.y + 1.0f - o.y : o.y - (float)b.y) * delta.y,
        (d.z > 0.0f ? (float)b.z + 1.0f - o.z : o.z - (float)b.z) * delta.z,
    };

    gm_vec3i n = {0, 0, 0};
    float t = 0.0f;
    while (t <= max_dist) {
        fc_blockid id = fc_world_getblock(world, b).id;
        if (!fc_istransparent(id)) {
            r = (fc_raycast){true, b, n, id};
            return r;
        }

        if (next.x < next.y && next.x < next.z) {
            b.x += step.x; t = next.x; next.x += delta.x;
            n = (gm_vec3i){-step.x, 0, 0};
        } else if (next.y < next.z) {
            b.y += step.y; t = next.y; next.y += delta.y;
            n = (gm_vec3i){0, -step.y, 0};
        } else {
            b.z += step.z; t = next.z; next.z += delta.z;
            n = (gm_vec3i){0, 0, -step.z};
        }
    }
    return r;
}
