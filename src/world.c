#include "world.h"
#include <assert.h>
#include <time.h>

const fc_blockinfo FC_BLOCKDATA[FC_BLOCK_COUNT] = {
#define BLOCK(name, string, ...) {FC_BLOCK_##name, string, __VA_ARGS__},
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
        chunk[i] = fill;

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
        .size = size
    };

    assert(world.chunks);

    for (uint32_t cy = 0; cy < size.y; ++cy) {
        for (uint32_t cz = 0; cz < size.z; ++cz) {
            for (uint32_t cx = 0; cx < size.x; ++cx) {
                size_t index = cx + size.x * (cz + size.z * cy);

                fc_chunkdata chunk = fc_chunk_new(FC_BLOCK_STONE);
                assert(chunk);

                                if (cy == 0) {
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
                            fc_chunk_setblock(chunk, (gm_vec3u){x, 0, z}, FC_BLOCK_GRASS);

                            for (uint32_t y = 1; y <= 2; ++y) {
                                fc_chunk_setblock(chunk, (gm_vec3u){x, y, z},
                                    FC_BLOCK_DIRT);
                            }

                            if (water) {
                                float dx = ((float)x + 0.5f - px) / rx;
                                float dz = ((float)z + 0.5f - pz) / rz;
                                float t = dx * dx + dz * dz;
                                if (t < 1.0f) {
                                    uint32_t d = (uint32_t)ceilf(depth * (1.0f - t));
                                    for (uint32_t y = 0; y < d; ++y)
                                        fc_chunk_setblock(chunk, (gm_vec3u){x, y, z}, FC_BLOCK_WATER);
                                    fc_chunk_setblock(chunk, (gm_vec3u){x, d, z}, FC_BLOCK_DIRT);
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
