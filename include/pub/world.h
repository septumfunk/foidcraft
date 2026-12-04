#ifndef FC_WORLD_H
#define FC_WORLD_H

#include "gamma/coord.h"
#include <stdint.h>
#include <gamma/render.h>

#define FC_CHUNK_X 16
#define FC_CHUNK_Y 32
#define FC_CHUNK_Z 16

#define FC_WORLD_X 10
#define FC_WORLD_Y 8
#define FC_WORLD_Z 10

#define FC_CMD_MAXLEN 2048

#define FC_ATLAS_X 256
#define FC_ATLAS_Y 128
#define FC_ATLAS_TILESIZE 16
#define FC_ATLAS_W (FC_ATLAS_X / FC_ATLAS_TILESIZE)

/// Loading blocks from block.def
typedef enum {
#define TEX(top, bottom, sides)
#define BLOCK(name, string, ...) FC_BLOCK_##name,
#include "block.def"
#undef BLOCK
    FC_BLOCK_COUNT,
} fc_blockid;

typedef struct {
    fc_blockid id;
    uint8_t light;
} fc_block;

enum {
    FC_BLOCKENT_NONE,
    FC_BLOCKENT_SCR = 1u << 0,
    FC_BLOCKENT_TICK = 1u << 1,
    FC_BLOCKENT_TOUCH = 1u << 2,
    FC_BLOCKENT_INSIDE = 1u << 3,
    FC_BLOCKENT_EDIT = 1u << 4,
};
typedef uint8_t fc_blockent_flags;

typedef struct {
    char *script;
    bool lit;
    int reg;
} fc_blockscr;
typedef struct {
    gm_vec3i pos;
    fc_blockent_flags flags;
    float timer;
    void *data;
    bool inside;

    void (*cleanup)(void *);
    fc_blockscr *(*get_scr)(void *);
} fc_blockent;

static inline fc_blockscr *fc_blockent_scr(fc_blockent *ent) {
    return ent->get_scr(ent->data);
}

typedef struct {
    fc_blockid id;
    const char *string;
    gm_color color;
    uint8_t emit;
    bool solid, breakable;

    fc_blockent (*create_ent)(gm_vec3i);
} fc_blockinfo;
extern const fc_blockinfo FC_BLOCKDATA[FC_BLOCK_COUNT];
#define fc_blockdata(id) (FC_BLOCKDATA[(id)])
#define fc_makeblock(id) ((fc_block){id, 0})
#define fc_istransparent(id) (FC_BLOCKDATA[(id)].color.a != 255)
#define fc_solid(id) (FC_BLOCKDATA[(id)].solid)

typedef struct {
    uint16_t top;
    uint16_t bottom;
    uint16_t sides;
} fc_blocktex;
extern const fc_blocktex FC_BLOCKTEX[FC_BLOCK_COUNT];

typedef fc_block *fc_chunkdata;

fc_chunkdata fc_chunk_uniform(fc_blockid fill);
bool fc_chunk_isuniform(const fc_chunkdata chunk);
fc_chunkdata fc_chunk_copy(const fc_chunkdata chunk);

typedef struct {
    gm_transform tf;
    gm_vec3i looking, face;
    bool is_looking;
    gm_camera cam;
    bool flying, grounded;
    gm_vec3 velocity;
    fc_blockid place_block;
} fc_player;

#define VEC_NAME fc_blockents
#define VEC_T fc_blockent
#define VSIZE_T uint32_t
#define VSIZE_MAX UINT32_MAX
#include <sf/containers/vec.h>

typedef struct {
    gm_mesh mesh;
    bool generated;
} fc_chunkmesh;
typedef struct {
    fc_chunkdata *chunks;
    gm_vec3u size;
    fc_player player;
    uint8_t global_light;
    int32_t *sky;

    fc_chunkmesh *chunk_meshes;
    fc_blockents ents;

    gm_texture *atlas;
} fc_world;

static inline fc_blockent *fc_world_getent(fc_world *world, gm_vec3i pos) {
    for (uint32_t i = 0; i < world->ents.count; ++i) {
        fc_blockent *p = world->ents.data + i;
        gm_vec3i pp = p->pos;
        if (pos.x == pp.x && pos.y == pp.y && pos.z == pp.z)
            return p;
    }
    return NULL;
}
static inline void fc_world_newent(fc_world *world, gm_vec3i pos) {
    for (uint32_t i = 0; i < world->ents.count; ++i) {
        fc_blockent *p = world->ents.data + i;
        gm_vec3i pp = p->pos;
        if (pos.x == pp.x && pos.y == pp.y && pos.z == pp.z) {
            if (p->cleanup) p->cleanup(p->data);
            free(p->data);
            fc_blockents_delete(&world->ents, i);
            return;
        }
    }
}
static inline void fc_world_delent(fc_world *world, gm_vec3i pos) {
    for (uint32_t i = 0; i < world->ents.count; ++i) {
        fc_blockent *p = world->ents.data + i;
        gm_vec3i pp = p->pos;
        if (pos.x == pp.x && pos.y == pp.y && pos.z == pp.z) {
            if (p->cleanup) p->cleanup(p->data);
            free(p->data);
            fc_blockents_delete(&world->ents, i);
            return;
        }
    }
}

static inline int32_t fc_floor_div(int32_t a, int32_t b) {
    int32_t q = a / b;
    int32_t r = a % b;
    return q - (r < 0);
}
static inline gm_vec3i fc_block_chunk(gm_vec3i block) {
    return (gm_vec3i) {
        fc_floor_div(block.x, FC_CHUNK_X),
        fc_floor_div(-1 - block.y, FC_CHUNK_Y),
        fc_floor_div(block.z, FC_CHUNK_Z),
    };
}
static inline gm_vec3i fc_player_chunk(const fc_world *world) {
    return (gm_vec3i) {
        (int32_t)floorf(world->player.tf.position.x / FC_CHUNK_X),
        (int32_t)floorf(-world->player.tf.position.y / FC_CHUNK_Y),
        (int32_t)floorf(world->player.tf.position.z / FC_CHUNK_Z),
    };
}

static inline fc_block fc_chunk_getblock(const fc_chunkdata chunk, gm_vec3u block) {
    return chunk[block.x + FC_CHUNK_X * (block.z + FC_CHUNK_Z * block.y)];
}
static inline void fc_chunk_setblock(const fc_chunkdata chunk, gm_vec3u position, fc_block block) {
    chunk[position.x + FC_CHUNK_X * (position.z + FC_CHUNK_Z * position.y)] = block;
}


static inline size_t fc_chunkindex(const fc_world *world, gm_vec3u position) {
    return position.x +
        world->size.x * (position.z + world->size.z * position.y);
}
static inline fc_chunkdata fc_getchunku(const fc_world *world, gm_vec3u position) {
    return world->chunks[fc_chunkindex(world, position)];
}

static inline fc_block fc_world_getblock(const fc_world *world, gm_vec3i b) {
    int32_t gx = b.x + (int32_t)world->size.x / 2 * FC_CHUNK_X;
    int32_t gy = (int32_t)world->size.y / 2 * FC_CHUNK_Y - 1 - b.y;
    int32_t gz = b.z + (int32_t)world->size.z / 2 * FC_CHUNK_Z;
    if (gx < 0 || gy < 0 || gz < 0 ||
        gx >= (int32_t)world->size.x * FC_CHUNK_X ||
        gy >= (int32_t)world->size.y * FC_CHUNK_Y ||
        gz >= (int32_t)world->size.z * FC_CHUNK_Z)
        return (fc_block){FC_BLOCK_BARRIER, 0};

    fc_chunkdata chunk = fc_getchunku(world, (gm_vec3u){(uint32_t)(gx / FC_CHUNK_X), (uint32_t)(gy / FC_CHUNK_Y), (uint32_t)(gz / FC_CHUNK_Z)});
    return fc_chunk_getblock(chunk, (gm_vec3u){(uint32_t)(gx % FC_CHUNK_X), (uint32_t)(gy % FC_CHUNK_Y), (uint32_t)(gz % FC_CHUNK_Z)});
}
static inline void fc_world_setblock(fc_world *world, gm_vec3i position, fc_block block) {
    int32_t gx = position.x + (int32_t)world->size.x / 2 * FC_CHUNK_X;
    int32_t gy = (int32_t)world->size.y / 2 * FC_CHUNK_Y - 1 - position.y;
    int32_t gz = position.z + (int32_t)world->size.z / 2 * FC_CHUNK_Z;
    if (gx < 0 || gy < 0 || gz < 0 ||
        gx >= (int32_t)world->size.x * FC_CHUNK_X ||
        gy >= (int32_t)world->size.y * FC_CHUNK_Y ||
        gz >= (int32_t)world->size.z * FC_CHUNK_Z)
        return;

    gm_vec3u cu = {(uint32_t)(gx / FC_CHUNK_X), (uint32_t)(gy / FC_CHUNK_Y), (uint32_t)(gz / FC_CHUNK_Z)};
    gm_vec3u local = {(uint32_t)(gx % FC_CHUNK_X), (uint32_t)(gy % FC_CHUNK_Y), (uint32_t)(gz % FC_CHUNK_Z)};
    size_t ci = fc_chunkindex(world, cu);
    fc_chunkdata chunk = world->chunks[ci];
    if (fc_chunk_isuniform(chunk)) {
        fc_block old = fc_chunk_getblock(chunk, local);
        if (old.id == block.id && old.light == block.light)
            return;
        chunk = fc_chunk_copy(chunk);
        world->chunks[ci] = chunk;
    }

    fc_blockinfo bd = fc_blockdata(block.id);
    if (bd.create_ent) {
        fc_blockents_push(&world->ents, bd.create_ent(position));
    }
    fc_chunk_setblock(chunk, local, block);
}

// highest non-transparent block y in column, INT32_MIN if none
static inline int32_t fc_world_skyheight(const fc_world *world, int32_t x, int32_t z) {
    int32_t gx = x + (int32_t)world->size.x / 2 * FC_CHUNK_X;
    int32_t gz = z + (int32_t)world->size.z / 2 * FC_CHUNK_Z;
    if (gx < 0 || gz < 0 ||
        gx >= (int32_t)world->size.x * FC_CHUNK_X ||
        gz >= (int32_t)world->size.z * FC_CHUNK_Z)
        return INT32_MIN;

    return world->sky[gx + (int32_t)world->size.x * FC_CHUNK_X * gz];
}

static inline gm_vec3u fc_tovecu(const fc_world *world, gm_vec3i position) {
    return (gm_vec3u) {
        (uint32_t)((int32_t)(world->size.x / 2) + position.x),
        (uint32_t)((int32_t)(world->size.y / 2) + position.y),
        (uint32_t)((int32_t)(world->size.z / 2) + position.z)
    };
}
static inline gm_vec3i fc_toveci(const fc_world *world, gm_vec3u position) {
    return (gm_vec3i) {
        (int32_t)position.x - (int32_t)(world->size.x / 2),
        (int32_t)position.y - (int32_t)(world->size.y / 2),
        (int32_t)position.z - (int32_t)(world->size.z / 2)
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
fc_world fc_world_generate(gm_vec3u size, gm_camera player_cam);
void fc_world_free(fc_world *world);
void fc_world_update_sky(fc_world *world, int32_t x, int32_t z);

void fc_chunk_meshu(fc_world *world, gm_vec3u position);
void fc_chunk_mesh(fc_world *world, gm_vec3i position);

typedef struct {
    bool hit;
    gm_vec3i block;
    gm_vec3i normal;
    fc_blockid id;
} fc_raycast;

fc_raycast fc_world_raycast(const fc_world *world, gm_vec3 o, gm_vec3 d, float max_dist, bool solid);

void fc_light_update(fc_world *world, gm_vec3i pos, uint8_t old);

void fc_world_update_player(fc_world *world, bool can_move);
bool fc_player_overlaps(const fc_world *world, gm_vec3i block);


#endif // FC_WORLD_H