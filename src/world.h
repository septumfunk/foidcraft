#ifndef FC_WORLD_H
#define FC_WORLD_H

#include "gamma/coord.h"
#include <stdint.h>
#include <gamma/render.h>

#define FC_CHUNK_X 8
#define FC_CHUNK_Y 8
#define FC_CHUNK_Z 8

#define FC_WORLD_X 16
#define FC_WORLD_Y 16
#define FC_WORLD_Z 16

/// Loading blocks from block.def
typedef enum {
#define BLOCK(name, string, ...) FC_BLOCK_##name,
#include "block.def"
#undef BLOCK
    FC_BLOCK_COUNT,
} fc_blockid;

typedef struct {
    fc_blockid id;
    const char *string;
    gm_color color;
} fc_blockinfo;
extern const fc_blockinfo FC_BLOCKDATA[FC_BLOCK_COUNT];
#define fc_blockdata(id) (FC_BLOCKDATA[(id)])
#define fc_istransparent(id) (FC_BLOCKDATA[(id)].color.a != 255)

typedef fc_blockid *fc_chunkdata;

typedef struct {
    gm_transform tf;
} fc_player;

typedef struct {
    fc_chunkdata *chunks;
    gm_vec3u size;
    fc_player player;
} fc_world;

static inline gm_vec3i fc_player_chunk(const fc_world *world) {
    return (gm_vec3i) {
        (int32_t)floorf(world->player.tf.position.x / FC_CHUNK_X),
        (int32_t)ceilf(-world->player.tf.position.y / FC_CHUNK_Y),
        (int32_t)floorf(world->player.tf.position.z / FC_CHUNK_Z),
    };
}

static inline fc_blockid fc_chunk_getblock(const fc_chunkdata chunk, gm_vec3u block) {
    return chunk[block.x + FC_CHUNK_X * (block.z + FC_CHUNK_Z * block.y)];
}
static inline void fc_chunk_setblock(const fc_chunkdata chunk, gm_vec3u position, fc_blockid block) {
    chunk[position.x + FC_CHUNK_X * (position.z + FC_CHUNK_Z * position.y)] = block;
}

static inline size_t fc_chunkindex(const fc_world *world, gm_vec3u position) {
    return position.x +
        world->size.x * (position.z + world->size.z * position.y);
}
static inline fc_chunkdata fc_getchunku(const fc_world *world, gm_vec3u position) {
    return world->chunks[fc_chunkindex(world, position)];
}

static inline gm_vec3u fc_tovecu(const fc_world *world, gm_vec3i position) {
    return (gm_vec3u) {
        world->size.x / 2 + (uint32_t)position.x,
        world->size.y / 2 + (uint32_t)position.y,
        world->size.z / 2 + (uint32_t)position.z
    };
}
static inline fc_chunkdata fc_getchunk(const fc_world *world, gm_vec3i position) {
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
    return fc_getchunku(world, u);
}

fc_chunkdata fc_chunk_new(fc_blockid fill);
fc_world fc_world_generate(gm_vec3u size);

#endif // FC_WORLD_H
