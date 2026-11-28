#include "world.h"
#include <assert.h>

const bk_blockinfo BK_BLOCKDATA[BK_BLOCK_COUNT] = {
#define BLOCK(name, string, ...) {BK_BLOCK_##name, string, __VA_ARGS__},
#include "block.def"
#undef BLOCK
};

bk_chunkdata bk_chunk_new(bk_blockid fill) {
    size_t count =
        (size_t)BK_CHUNK_X *
        BK_CHUNK_Y *
        BK_CHUNK_Z;

    bk_chunkdata chunk = malloc(count * sizeof *chunk);
    assert(chunk);

    for (size_t i = 0; i < count; ++i)
        chunk[i] = fill;

    return chunk;
}

bk_world bk_world_generate(bk_blockid fill, gm_vec3u size) {
    size_t count =
        (size_t)size.x *
        size.y *
        size.z;

    bk_world world = {
        .chunks = calloc(count, sizeof *world.chunks),
        .size = size
    };

    assert(world.chunks);

    for (size_t i = 0; i < count; ++i) {
        world.chunks[i] = bk_chunk_new(fill);
        assert(world.chunks[i]);
    }

    return world;
}
