#ifndef BK_WORLD_H
#define BK_WORLD_H

#include "gamma/coord.h"
#include <stdint.h>
#include <gamma/render.h>

#define BK_CHUNK_X 8
#define BK_CHUNK_Y 8
#define BK_CHUNK_Z 8

#define BK_WORLD_X 16
#define BK_WORLD_Y 16
#define BK_WORLD_Z 16

/// Loading blocks from block.def
typedef enum {
#define BLOCK(name, string, ...) BK_BLOCK_##name,
#include "block.def"
#undef BLOCK
    BK_BLOCK_COUNT,
} bk_blockid;

typedef struct {
    bk_blockid id;
    const char *string;
    gm_color color;
} bk_blockinfo;
extern const bk_blockinfo BK_BLOCKDATA[BK_BLOCK_COUNT];
#define bk_blockdata(id) (BK_BLOCKDATA[(id)])
#define bk_istransparent(id) (BK_BLOCKDATA[(id)].color.a != 255)

typedef bk_blockid *bk_chunkdata;

typedef struct {
    gm_transform tf;
} bk_player;

typedef struct {
    bk_chunkdata *chunks;
    gm_vec3u size;
    bk_player player;
} bk_world;

static inline gm_vec3i bk_player_chunk(const bk_world *world) {
    return (gm_vec3i) {
        (int32_t)floorf(world->player.tf.position.x / BK_CHUNK_X),
        (int32_t)ceilf(world->player.tf.position.y / BK_CHUNK_Y),
        (int32_t)floorf(world->player.tf.position.z / BK_CHUNK_Z),
    };
}

static inline bk_blockid bk_chunk_getblock(const bk_chunkdata chunk, gm_vec3u block) {
    return chunk[block.x + BK_CHUNK_X * (block.z + BK_CHUNK_Z * block.y)];
}

static inline size_t bk_chunkindex(const bk_world *world, gm_vec3u position) {
    return position.x +
        world->size.x * (position.z + world->size.z * position.y);
}
static inline bk_chunkdata bk_getchunku(const bk_world *world, gm_vec3u position) {
    return world->chunks[bk_chunkindex(world, position)];
}

static inline gm_vec3u bk_tovecu(const bk_world *world, gm_vec3i position) {
    return (gm_vec3u) {
        world->size.x / 2 + (uint32_t)position.x,
        world->size.y / 2 + (uint32_t)position.y,
        world->size.z / 2 + (uint32_t)position.z
    };
}
static inline bk_chunkdata bk_getchunk(const bk_world *world, gm_vec3i position) {
    position = (gm_vec3i) {
        (int32_t)(world->size.x / 2) + position.x,
        (int32_t)(world->size.y / 2) + position.y,
        (int32_t)(world->size.z / 2) + position.z
    };

    if (position.x < 0 || position.x >= (int32_t)world->size.x ||
        position.y < 0 || position.y >= (int32_t)world->size.y ||
        position.z < 0 || position.z >= (int32_t)world->size.z
    ) return NULL;

    gm_vec3u u = {(uint32_t)position.x, (uint32_t)position.y, (uint32_t)position.z};
    return bk_getchunku(world, u);
}

bk_chunkdata bk_chunk_new(bk_blockid fill);
bk_world bk_world_generate(bk_blockid fill, gm_vec3u size);

#endif // BK_WORLD_H
