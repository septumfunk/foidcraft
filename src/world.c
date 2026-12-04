#include "pub/world.h"
#include "gamma/coord.h"
#include "gamma/render.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdlib.h>
#include <time.h>

#define PLAYER_RADIUS 0.3f
#define PLAYER_HEIGHT 1.8f
#define PLAYER_SKIN 0.001f
#define GRAVITY 25.0f
#define JUMP_SPEED 8.0f
#define SWIM_SPEED 3.0f
#define MAX_FALL 50.0f

#define FC_MASK_SIZE \
    GM_MAX(FC_CHUNK_X * FC_CHUNK_Y, GM_MAX(FC_CHUNK_Y * FC_CHUNK_Z, FC_CHUNK_X * FC_CHUNK_Z))

#define FC_SEA_LEVEL -1
#define FC_TREE_CHANCE 150

// Blocks

static fc_blockscr *fc_scrblock_getscr(void *d) {
    return d;
}
static void fc_scrblock_cleanup(void *s) {
    fc_blockscr *scr = s;
    free(scr->script);
}
static fc_blockent fc_scrblock_create(gm_vec3i pos) {
    fc_blockent e = {
        pos,
        FC_BLOCKENT_SCR | FC_BLOCKENT_TICK | FC_BLOCKENT_EDIT,
        0.0f,
        malloc(sizeof(fc_blockscr)),
        false,
        fc_scrblock_cleanup,
        fc_scrblock_getscr
    };
    *(fc_blockscr *)e.data = (fc_blockscr){calloc(FC_CMD_MAXLEN + 1, sizeof(char)), true, -1};

    return e;
}

static fc_blockent fc_scrtrigger_create(gm_vec3i pos) {
    fc_blockent e = {
        pos,
        FC_BLOCKENT_SCR | FC_BLOCKENT_TOUCH | FC_BLOCKENT_EDIT,
        0.0f,
        malloc(sizeof(fc_blockscr)),
        false,
        fc_scrblock_cleanup,
        fc_scrblock_getscr
    };
    *(fc_blockscr *)e.data = (fc_blockscr){calloc(FC_CMD_MAXLEN + 1, sizeof(char)), true, -1};

    return e;
}

const fc_blockinfo FC_BLOCKDATA[FC_BLOCK_COUNT] = {
#define TEX(top, bottom, sides)
#define BLOCK(name, string, emission, solid, breakable, ent, ...) \
    {FC_BLOCK_##name, string, __VA_ARGS__, emission, solid, breakable, ent},
#include "pub/block.def"
#undef BLOCK
#undef TEX
};
const fc_blocktex FC_BLOCKTEX[FC_BLOCK_COUNT] = {
#define BLOCK(name, string, emission, solid, breakable, ent, ...)

#define TEX(top, bottom, sides) \
    {top, bottom, sides},
#include "pub/block.def"
#undef TEX
#undef BLOCK
};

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

static fc_chunkdata fc_uniform[FC_BLOCK_COUNT];

fc_chunkdata fc_chunk_uniform(fc_blockid fill) {
    if (!fc_uniform[fill])
        fc_uniform[fill] = fc_chunk_new(fill);
    return fc_uniform[fill];
}
bool fc_chunk_isuniform(const fc_chunkdata chunk) {
    return chunk == fc_uniform[chunk[0].id];
}
fc_chunkdata fc_chunk_copy(const fc_chunkdata chunk) {
    size_t size = (size_t)FC_CHUNK_X * FC_CHUNK_Y * FC_CHUNK_Z * sizeof *chunk;
    fc_chunkdata copy = malloc(size);
    assert(copy);
    memcpy(copy, chunk, size);
    return copy;
}

static inline float fc_hash2(int32_t x, int32_t z, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u + seed * 144665u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffffu) / (float)0xffffffu;
}
static float fc_noise2(float x, float z, uint32_t seed) {
    float fx0 = floorf(x), fz0 = floorf(z);
    int32_t ix = (int32_t)fx0, iz = (int32_t)fz0;
    float fx = x - fx0, fz = z - fz0;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fz = fz * fz * (3.0f - 2.0f * fz);

    float a = fc_hash2(ix, iz, seed), b = fc_hash2(ix + 1, iz, seed);
    float c = fc_hash2(ix, iz + 1, seed), d = fc_hash2(ix + 1, iz + 1, seed);
    return a + (b - a) * fx + (c - a) * fz + (a - b - c + d) * fx * fz;
}
static int32_t fc_terrain_height(int32_t x, int32_t z, uint32_t seed) {
    float n = fc_noise2((float)x / 32.0f, (float)z / 32.0f, seed) * 0.7f
        + fc_noise2((float)x / 8.0f, (float)z / 8.0f, seed + 1) * 0.3f;
    int32_t h = FC_SEA_LEVEL + (int32_t)floorf((n - 0.4f) * 16.0f);
    return GM_CLAMP(h, -FC_CHUNK_Y + 4, FC_CHUNK_Y - 8);
}

static void fc_tree(fc_world *world, gm_vec3i base) {
    int32_t trunk = 4 + rand() % 3;
    int32_t top = base.y + trunk - 1;

    for (int32_t y = top - 2; y <= top + 1; ++y) {
        int32_t r = y <= top - 1 ? 2 : 1;
        for (int32_t dz = -r; dz <= r; ++dz) {
            for (int32_t dx = -r; dx <= r; ++dx) {
                if (abs(dx) == r && abs(dz) == r && (r == 1 ? y == top + 1 : rand() % 2))
                    continue; // round off corners
                gm_vec3i p = {base.x + dx, y, base.z + dz};
                if (fc_world_getblock(world, p).id == FC_BLOCK_AIR)
                    fc_world_setblock(world, p, fc_makeblock(FC_BLOCK_LEAVES));
            }
        }
    }
    for (int32_t y = base.y; y <= top; ++y)
        fc_world_setblock(world, (gm_vec3i){base.x, y, base.z}, fc_makeblock(FC_BLOCK_LOG));
}

fc_world fc_world_generate(gm_vec3u size, gm_camera player_cam) {
    srand((unsigned)time(NULL));

    size_t count =
        (size_t)size.x *
        size.y *
        size.z;

    fc_world world = {
        .chunks = calloc(count, sizeof *world.chunks),
        .size = size,
        .global_light = 12,
        .player = {
            .cam = player_cam,
            .place_block = FC_BLOCK_BRICK,
        },
    };

    world.player.cam.transform.position.y = 1.75f;
    world.global_light = 3;

    assert(world.chunks);

    for (uint32_t cy = 0; cy < size.y; ++cy) {
        for (uint32_t cz = 0; cz < size.z; ++cz) {
            for (uint32_t cx = 0; cx < size.x; ++cx) {
                size_t index = cx + size.x * (cz + size.z * cy);
                world.chunks[index] = fc_chunk_uniform(cy < size.y / 2 ? FC_BLOCK_AIR : FC_BLOCK_STONE);
            }
        }
    }

    uint32_t seed = (uint32_t)rand();
    int32_t hx = (int32_t)size.x / 2 * FC_CHUNK_X, hz = (int32_t)size.z / 2 * FC_CHUNK_Z;
    int32_t ex = (int32_t)size.x * FC_CHUNK_X - hx, ez = (int32_t)size.z * FC_CHUNK_Z - hz;

    // terrain
    for (int32_t z = -hz; z < ez; ++z) {
        for (int32_t x = -hx; x < ex; ++x) {
            int32_t h = fc_terrain_height(x, z, seed);
            int32_t top = h > FC_SEA_LEVEL ? h : FC_SEA_LEVEL;
            bool beach = h <= FC_SEA_LEVEL + 1;
            for (int32_t y = h - 3; y <= top; ++y) {
                fc_blockid id = y > h ? FC_BLOCK_WATER
                    : y > h - 3 && beach ? FC_BLOCK_SAND
                    : y == h ? FC_BLOCK_GRASS
                    : y > h - 3 ? FC_BLOCK_DIRT
                    : FC_BLOCK_STONE;
                fc_world_setblock(&world, (gm_vec3i){x, y, z}, fc_makeblock(id));
            }
        }
    }

    // trees
    for (int32_t z = -hz + 2; z < ez - 2; ++z) {
        for (int32_t x = -hx + 2; x < ex - 2; ++x) {
            if (abs(x) <= 2 && abs(z) <= 2) continue; // keep spawn clear
            if (rand() % FC_TREE_CHANCE != 0) continue;

            int32_t h = fc_terrain_height(x, z, seed);
            if (h < FC_SEA_LEVEL) continue;
            if (fc_world_getblock(&world, (gm_vec3i){x, h, z}).id != FC_BLOCK_GRASS) continue;
            fc_tree(&world, (gm_vec3i){x, h + 1, z});
        }
    }

    int32_t spawn = fc_terrain_height(0, 0, seed);
    world.player.tf.position.y = (float)((spawn > FC_SEA_LEVEL ? spawn : FC_SEA_LEVEL) + 1);

    world.sky = malloc((size_t)size.x * FC_CHUNK_X * size.z * FC_CHUNK_Z * sizeof *world.sky);
    assert(world.sky);
    for (int32_t z = -hz; z < (int32_t)size.z * FC_CHUNK_Z - hz; ++z)
        for (int32_t x = -hx; x < (int32_t)size.x * FC_CHUNK_X - hx; ++x)
            fc_world_update_sky(&world, x, z);

    return world;
}

void fc_world_free(fc_world *world) {
    size_t count = (size_t)world->size.x * world->size.y * world->size.z;
    for (size_t i = 0; i < count; ++i) {
        if (world->chunks && !fc_chunk_isuniform(world->chunks[i]))
            free(world->chunks[i]);
        if (world->chunk_meshes && world->chunk_meshes[i].generated) {
            free(world->chunk_meshes[i].mesh.tris);
            free(world->chunk_meshes[i].mesh.uvs);
        }
    }
    free(world->chunk_meshes);
    free(world->chunks);
    free(world->sky);
    world->chunk_meshes = NULL;
    world->chunks = NULL;
    world->sky = NULL;
}

void fc_world_update_sky(fc_world *world, int32_t x, int32_t z) {
    int32_t gx = x + (int32_t)world->size.x / 2 * FC_CHUNK_X;
    int32_t gz = z + (int32_t)world->size.z / 2 * FC_CHUNK_Z;
    if (gx < 0 || gz < 0 ||
        gx >= (int32_t)world->size.x * FC_CHUNK_X ||
        gz >= (int32_t)world->size.z * FC_CHUNK_Z)
        return;

    int32_t top = (int32_t)world->size.y / 2 * FC_CHUNK_Y;
    int32_t bottom = top - (int32_t)world->size.y * FC_CHUNK_Y;
    int32_t h = INT32_MIN;
    for (int32_t y = top - 1; y >= bottom; --y) {
        if (!fc_istransparent(fc_world_getblock(world, (gm_vec3i){x, y, z}).id)) {
            h = y;
            break;
        }
    }
    world->sky[gx + (int32_t)world->size.x * FC_CHUNK_X * gz] = h;
}

#define VEC_NAME fc_tris
#define VEC_T gm_tri3
#define VSIZE_T uint32_t
#define VSIZE_MAX UINT32_MAX
#include <sf/containers/vec.h>
typedef struct {
    gm_vec2 uvs[3];
} fc_uvgroup;
#define VEC_NAME fc_uvs
#define VEC_T gm_vec2
#define VSIZE_T uint32_t
#define VSIZE_MAX UINT32_MAX
#include <sf/containers/vec.h>
static inline void fc_adduv(fc_uvs *uvs, fc_uvgroup group) {
    fc_uvs_push(uvs, group.uvs[0]);
    fc_uvs_push(uvs, group.uvs[1]);
    fc_uvs_push(uvs, group.uvs[2]);
}

typedef enum {
    UP, DOWN, LEFT, RIGHT,
    FRONT, BACK,
} fc_blockface;
static inline gm_vec2 fc_atlas_uv(const gm_texture *tex, uint16_t i) {
    uint32_t tile = tex->size.x / FC_ATLAS_W;
    uint32_t rows = tex->size.y / tile;
    if (i >= FC_ATLAS_W * rows)
        return GM_VEC2_NULL;

    return (gm_vec2){
        (float)((i % FC_ATLAS_W) * tile) / (float)tex->size.x,
        (float)((i / FC_ATLAS_W) * tile) / (float)tex->size.y,
    };
}
static inline void generate_face(fc_tris *tris, fc_uvs *uvs, fc_blockface face, gm_vec3i pos, gm_vec3i sz, uint16_t tile) {
    float x0 = (float)pos.x, x1 = x0 + (float)sz.x;
    float y0 = (float)pos.y, y1 = y0 + (float)sz.y;
    float z0 = (float)pos.z, z1 = z0 + (float)sz.z;
    gm_color white = {255, 255, 255, 255};

    float su, sv;
    switch (face) {
        case UP:
        case DOWN:
            su = (float)sz.x;
            sv = (float)sz.z;
            break;
        case LEFT:
        case RIGHT:
            su = (float)sz.z;
            sv = (float)sz.y;
            break;
        case FRONT:
        case BACK:
            su = (float)sz.x;
            sv = (float)sz.y;
            break;
        default:
            return;
    }

    gm_vec2 tl = {0.0f, 0.0f};
    gm_vec2 tr = {su, 0.0f};
    gm_vec2 bl = {0.0f, sv};
    gm_vec2 br = {su, sv};

    switch (face) {
        case UP:
            fc_tris_push(tris, (gm_tri3) {
                {x0, y1, z0},
                {x0, y1, z1},
                {x1, y1, z1},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{bl, tl, tr}});
            fc_tris_push(tris, (gm_tri3) {
                {x0, y1, z0},
                {x1, y1, z1},
                {x1, y1, z0},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{bl, tr, br}});
            break;
        case DOWN:
            fc_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x1, y0, z0},
                {x1, y0, z1},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{br, bl, tl}});
            fc_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x1, y0, z1},
                {x0, y0, z1},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{br, tl, tr}});
            break;
        case LEFT:
            fc_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x0, y0, z1},
                {x0, y1, z1},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{br, bl, tl}});
            fc_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x0, y1, z1},
                {x0, y1, z0},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{br, tl, tr}});
            break;
        case RIGHT:
            fc_tris_push(tris, (gm_tri3) {
                {x1, y0, z0},
                {x1, y1, z0},
                {x1, y1, z1},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{bl, tl, tr}});
            fc_tris_push(tris, (gm_tri3) {
                {x1, y0, z0},
                {x1, y1, z1},
                {x1, y0, z1},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{bl, tr, br}});
            break;
        case FRONT:
            fc_tris_push(tris, (gm_tri3) {
                {x0, y0, z1},
                {x1, y0, z1},
                {x1, y1, z1},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{br, bl, tl}});
            fc_tris_push(tris, (gm_tri3) {
                {x0, y0, z1},
                {x1, y1, z1},
                {x0, y1, z1},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{br, tl, tr}});
            break;
        case BACK:
            fc_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x1, y1, z0},
                {x1, y0, z0},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{bl, tr, br}});
            fc_tris_push(tris, (gm_tri3) {
                {x0, y0, z0},
                {x0, y1, z0},
                {x1, y1, z0},
                white, white, white,
                tile
            });
            fc_adduv(uvs, (fc_uvgroup){{bl, tl, tr}});
            break;
    }
}

static inline fc_blockid fc_block_at(const fc_world *world, gm_vec3u cpos, int32_t x, int32_t y, int32_t z) {
    gm_vec3i c = {(int32_t)cpos.x, (int32_t)cpos.y, (int32_t)cpos.z};
    if (x < 0) { --c.x; x += FC_CHUNK_X; } else if (x >= FC_CHUNK_X) { ++c.x; x -= FC_CHUNK_X; }
    if (y < 0) { --c.y; y += FC_CHUNK_Y; } else if (y >= FC_CHUNK_Y) { ++c.y; y -= FC_CHUNK_Y; }
    if (z < 0) { --c.z; z += FC_CHUNK_Z; } else if (z >= FC_CHUNK_Z) { ++c.z; z -= FC_CHUNK_Z; }

    if (c.x < 0 || c.y < 0 || c.z < 0 ||
        c.x >= (int32_t)world->size.x ||
        c.y >= (int32_t)world->size.y ||
        c.z >= (int32_t)world->size.z
    ) return FC_BLOCK_AIR;

    fc_chunkdata chunk = fc_getchunku(world, (gm_vec3u){(uint32_t)c.x, (uint32_t)c.y, (uint32_t)c.z});
    return fc_chunk_getblock(chunk, (gm_vec3u){(uint32_t)x, (uint32_t)y, (uint32_t)z}).id;
}
static void fc_chunk_meshr(fc_world *world, const fc_chunkdata chunk, size_t index) {
    fc_tris tris = fc_tris_new();
    fc_uvs uvs = fc_uvs_new();
    // recover chunk position
    gm_vec3u cpos = {
        (uint32_t)(index % world->size.x),
        (uint32_t)(index / ((size_t)world->size.x * world->size.z)),
        (uint32_t)(index / world->size.x % world->size.z),
    };

    // face directions
    static const struct { fc_blockface face; int32_t axis, dir; } faces[6] = {
        {UP, 1, -1}, {DOWN, 1, 1},
        {LEFT, 0, -1}, {RIGHT, 0, 1},
        {FRONT, 2, 1}, {BACK, 2, -1},
    };
    // chunk dimensions for faces.axis
    static const int32_t dims[3] = {FC_CHUNK_X, FC_CHUNK_Y, FC_CHUNK_Z};

    // slice mask
    fc_blockid mask[FC_MASK_SIZE];
    for (int f = 0; f < 6; ++f) { // faces
        // looking axis, other two
        int32_t d = faces[f].axis, u = (d + 1) % 3, v = (d + 2) % 3;

        // walk slices on direction `d`, s is pos in that direction
        for (int32_t s = 0; s < dims[d]; ++s) {
            int32_t p[3]; // position
            p[d] = s;

            // walk other directions
            for (p[v] = 0; p[v] < dims[v]; ++p[v]) { // row
                for (p[u] = 0; p[u] < dims[u]; ++p[u]) { // col
                    fc_blockid *me = &mask[p[u] + dims[u] * p[v]];

                    *me = fc_chunk_getblock(chunk, (gm_vec3u) {
                        (uint32_t)p[0], (uint32_t)p[1], (uint32_t)p[2]
                    }).id;
                    assert(*me < FC_BLOCK_COUNT);

                    int32_t n[3] = {p[0], p[1], p[2]};
                    n[d] += faces[f].dir;
                    fc_blockid neighbor = fc_block_at(world, cpos, n[0], n[1], n[2]);

                    if (neighbor == *me || !fc_istransparent(neighbor))
                        *me = 0;
                }
            }

            for (int32_t j = 0; j < dims[v]; ++j) {
                for (int32_t i = 0; i < dims[u];) {
                    fc_blockid me = mask[i + dims[u] * j];
                    if (me == 0) {
                        ++i;
                        continue;
                    }

                    int32_t w = 1, h = 1;
                    // grow horizontal
                    while (i + w < dims[u] && mask[i + w + dims[u] * j] == me)
                        ++w;
                    // grow vertical
                    for (; j + h < dims[v]; ++h) {
                        int32_t k = 0;
                        while (k < w && mask[i + k + dims[u] * (j + h)] == me)
                            ++k;
                        if (k < w) break;
                    }

                    // erase consumed faces
                    for (int32_t l = 0; l < h; ++l) // horiz
                        for (int32_t k = 0; k < w; ++k) // vert
                            mask[i + k + dims[u] * (j + l)] = 0;

                    int32_t start[3], size[3];
                    start[d] = s; size[d] = 1;
                    start[u] = i; size[u] = w;
                    start[v] = j; size[v] = h;

                    // flip y
                    gm_vec3i pos = {start[0], -start[1] - size[1], start[2]};
                    gm_vec3i sz = {size[0], size[1], size[2]};

                    // generate
                    uint16_t id = FC_BLOCKTEX[me].sides;
                    if (faces[f].face == UP)
                        id = FC_BLOCKTEX[me].top;
                    if (faces[f].face == DOWN)
                        id = FC_BLOCKTEX[me].bottom;

                    generate_face(&tris, &uvs, faces[f].face, pos, sz, id);

                    i += w;
                }
            }
        }
    }

    gm_mesh mesh = gm_mesh_new(tris.count, tris.data);
    if (uvs.data)
        gm_mesh_uvs(&mesh, uvs.data);
    fc_tris_free(&tris);
    fc_uvs_free(&uvs);

    if (!world->chunk_meshes) {
        world->chunk_meshes = calloc(world->size.x * world->size.y * world->size.z, sizeof(fc_chunkmesh));
        assert(world->chunk_meshes);
    }

    fc_chunkmesh *m = world->chunk_meshes + index;
    if (m->generated) {
        free(m->mesh.tris);
        free(m->mesh.uvs);
    }

    *m = (fc_chunkmesh) {mesh, true};
}

void fc_chunk_meshu(fc_world *world, gm_vec3u position) {
    fc_chunkdata chunk = fc_getchunku(world, position);
    size_t index = fc_chunkindex(world, position);
    assert(chunk);

    fc_chunk_meshr(world, chunk, index);
}
void fc_chunk_mesh(fc_world *world, gm_vec3i position) {
    gm_vec3i p = {
        (int32_t)(world->size.x / 2) + position.x,
        (int32_t)(world->size.y / 2) + position.y,
        (int32_t)(world->size.z / 2) + position.z
    };

    if (p.x < 0 || p.y < 0 || p.z < 0 ||
        p.x >= (int32_t)world->size.x ||
        p.y >= (int32_t)world->size.y ||
        p.z >= (int32_t)world->size.z)
        return;

    fc_chunk_meshu(world, (gm_vec3u) {
        (uint32_t)p.x,
        (uint32_t)p.y,
        (uint32_t)p.z
    });
}

// Amanatides & Woo
fc_raycast fc_world_raycast(const fc_world *world, gm_vec3 o, gm_vec3 d, float max_dist, bool solid) {
    fc_raycast r = {0};
    gm_vec3i b = {(int32_t)floorf(o.x), (int32_t)floorf(o.y), (int32_t)floorf(o.z)};
    gm_vec3i step = {d.x > 0.0f ? 1 : -1, d.y > 0.0f ? 1 : -1, d.z > 0.0f ? 1 : -1};

    gm_vec3 delta = {
        d.x != 0.0f ? fabsf(1.0f / d.x) : INFINITY,
        d.y != 0.0f ? fabsf(1.0f / d.y) : INFINITY,
        d.z != 0.0f ? fabsf(1.0f / d.z) : INFINITY,
    };
    gm_vec3 next = {
        d.x != 0.0f ? (d.x > 0.0f ? (float)b.x + 1.0f - o.x : o.x - (float)b.x) * delta.x : INFINITY,
        d.y != 0.0f ? (d.y > 0.0f ? (float)b.y + 1.0f - o.y : o.y - (float)b.y) * delta.y : INFINITY,
        d.z != 0.0f ? (d.z > 0.0f ? (float)b.z + 1.0f - o.z : o.z - (float)b.z) * delta.z : INFINITY,
    };

    gm_vec3i n = {0, 0, 0};
    float t = 0.0f;
    while (t <= max_dist) {
        fc_blockid id = fc_world_getblock(world, b).id;
        if (fc_solid(id) || (!solid && fc_blockdata(id).breakable)) {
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

// -- Lighting -- //
typedef struct {
    gm_vec3i pos;
    uint8_t light;
} fc_lightnode;

typedef struct {
    fc_lightnode *items;
    size_t head, tail, cap;
} fc_lightq;

static void fc_lightq_push(fc_lightq *q, gm_vec3i pos, uint8_t light) {
    if (q->head == q->tail)
        q->head = q->tail = 0;
    if (q->tail == q->cap) {
        q->cap = q->cap ? q->cap * 2 : 1024;
        q->items = realloc(q->items, q->cap * sizeof(fc_lightnode));
    }
    q->items[q->tail++] = (fc_lightnode){ pos, light };
}
static bool fc_lightq_pop(fc_lightq *q, fc_lightnode *out) {
    if (q->head == q->tail)
        return false;
    *out = q->items[q->head++];
    return true;
}

static const gm_vec3i fc_dirs[6] = {
    {-1, 0, 0}, {1, 0, 0},
    {0, -1, 0}, {0, 1, 0},
    {0, 0, -1}, {0, 0, 1},
};
#define FC_DIR_DOWN 3

static void fc_light_spread(fc_world *world, fc_lightq *q) {
    fc_lightnode node;
    while (fc_lightq_pop(q, &node)) {
        uint8_t light = fc_world_getblock(world, node.pos).light;
        if (light == 0)
            continue;

        for (int d = 0; d < 6; ++d) {
            gm_vec3i n = {
                node.pos.x + fc_dirs[d].x,
                node.pos.y + fc_dirs[d].y,
                node.pos.z + fc_dirs[d].z,
            };
            fc_block b = fc_world_getblock(world, n);
            if (!fc_istransparent(b.id))
                continue;

            uint8_t nl = (d == FC_DIR_DOWN && light == 15) ? 15 : light - 1;
            if (b.light < nl) {
                b.light = nl;
                fc_world_setblock(world, n, b);
                fc_lightq_push(q, n, nl);
            }
        }
    }
}

static void fc_light_remove(fc_world *world, fc_lightq *rem, fc_lightq *add) {
    fc_lightnode node;
    while (fc_lightq_pop(rem, &node)) {
        for (int d = 0; d < 6; ++d) {
            gm_vec3i n = {
                node.pos.x + fc_dirs[d].x,
                node.pos.y + fc_dirs[d].y,
                node.pos.z + fc_dirs[d].z,
            };
            fc_block b = fc_world_getblock(world, n);
            uint8_t nl = b.light;
            if (nl == 0)
                continue;

            if (nl < node.light || (d == FC_DIR_DOWN && node.light == 15 && nl == 15)) {
                b.light = 0;
                fc_world_setblock(world, n, b);
                fc_lightq_push(rem, n, nl);
            } else {
                fc_lightq_push(add, n, nl);
            }
        }
    }
}

void fc_light_update(fc_world *world, gm_vec3i pos, uint8_t old) {
    fc_lightq rem = {0}, add = {0};

    fc_block b = fc_world_getblock(world, pos);
    if (old > 0) {
        b.light = 0;
        fc_world_setblock(world, pos, b);
        fc_lightq_push(&rem, pos, old);
        fc_light_remove(world, &rem, &add);
    }

    uint8_t emit = fc_blockdata(b.id).emit;
    if (emit > 0) {
        b.light = emit;
        fc_world_setblock(world, pos, b);
        fc_lightq_push(&add, pos, emit);
    }
    if (fc_istransparent(b.id)) {
        for (int d = 0; d < 6; ++d) {
            gm_vec3i n = { pos.x + fc_dirs[d].x, pos.y + fc_dirs[d].y, pos.z + fc_dirs[d].z };
            if (fc_world_getblock(world, n).light > 0)
                fc_lightq_push(&add, n, 0);
        }
    }

    fc_light_spread(world, &add);
    free(rem.items);
    free(add.items);
}

// -- Player --
static float fc_axis_cast(const fc_world *world, gm_vec3 o, int axis, float dist) {
    float d[3] = {0.0f, 0.0f, 0.0f};
    d[axis] = dist > 0.0f ? 1.0f : -1.0f;

    fc_raycast hit = hit = fc_world_raycast(world, o, (gm_vec3){d[0], d[1], d[2]}, fabsf(dist), true);
    if (!hit.hit || !fc_solid(hit.id))
        return dist;

    float f = axis == 0 ? o.x : axis == 1 ? o.y : o.z;
    int32_t c = axis == 0 ? hit.block.x : axis == 1 ? hit.block.y : hit.block.z;
    float m = dist > 0.0f ? (float)c - f : f - (float)(c + 1);
    m = fminf(fmaxf(m, 0.0f), fabsf(dist));

    return dist > 0.0f ? m : -m;
}
static float fc_sweep(const fc_world *world, gm_vec3 *pos, int axis, float dist) {
    if (dist == 0.0f)
        return 0.0f;

    const float r = PLAYER_RADIUS - PLAYER_SKIN;
    const float ys[3] = {PLAYER_SKIN, PLAYER_HEIGHT * 0.5f, PLAYER_HEIGHT - PLAYER_SKIN};

    float moved = dist;

    if (axis == 1) {
        float face = dist > 0.0f ? pos->y + PLAYER_HEIGHT : pos->y;

        for (int i = 0; i < 4; ++i) {
            gm_vec3 o = {pos->x + (i & 1 ? r : -r), face, pos->z + (i & 2 ? r : -r)};
            float m = fc_axis_cast(world, o, 1, dist);
            if (fabsf(m) < fabsf(moved)) moved = m;
        }

        pos->y += moved;
    } else {
        float *pa = axis == 0 ? &pos->x : &pos->z;
        float *pb = axis == 0 ? &pos->z : &pos->x;
        float face = *pa + (dist > 0.0f ? PLAYER_RADIUS : -PLAYER_RADIUS);

        for (int i = 0; i < 2; ++i) {
            for (int j = 0; j < 3; ++j) {
                float side = *pb + (i ? r : -r);

                gm_vec3 o = axis == 0
                    ? (gm_vec3){face, pos->y + ys[j], side}
                    : (gm_vec3){side, pos->y + ys[j], face};

                float m = fc_axis_cast(world, o, axis, dist);
                if (fabsf(m) < fabsf(moved)) moved = m;
            }
        }

        *pa += moved;
    }

    return moved;
}

bool fc_player_overlaps(const fc_world *world, gm_vec3i block) {
    gm_vec3 p = world->player.tf.position;

    return (float)block.x < p.x + PLAYER_RADIUS && (float)block.x + 1.0f > p.x - PLAYER_RADIUS &&
           (float)block.y < p.y + PLAYER_HEIGHT && (float)block.y + 1.0f > p.y &&
           (float)block.z < p.z + PLAYER_RADIUS && (float)block.z + 1.0f > p.z - PLAYER_RADIUS;
}

void fc_world_update_player(fc_world *world, bool can_move) {
    float delta_time = (float)SDL_GetTicksNS() / 1e9f;
    static uint64_t last_time = 0;
    uint64_t now = SDL_GetTicksNS();

    if (last_time != 0)
        delta_time = (float)(now - last_time) / 1e9f;
    last_time = now;

    const bool *keys = SDL_GetKeyboardState(NULL);

    static bool flying_key = false;
    if (can_move && keys[SDL_SCANCODE_V] && !flying_key) {
        world->player.flying = !world->player.flying;
        world->player.velocity.y = 0.0f;
    }
    flying_key = keys[SDL_SCANCODE_V];

    static bool bl_key = false;
    if (can_move && keys[SDL_SCANCODE_Q] && !bl_key) {
        world->player.place_block--;
        if (world->player.place_block == FC_BLOCK_AIR)
            world->player.place_block = FC_BLOCK_COUNT - 1;
    }
    bl_key = keys[SDL_SCANCODE_Q];

    static bool br_key = false;
    if (can_move && keys[SDL_SCANCODE_E] && !br_key) {
        world->player.place_block++;
        if (world->player.place_block == FC_BLOCK_COUNT)
            world->player.place_block = FC_BLOCK_AIR + 2;
    }
    br_key = keys[SDL_SCANCODE_E];

    gm_vec3 move = GM_VEC3_NULL;

    if (can_move) {
        move.x = delta_time * 6.0f *
            ((float)keys[SDL_SCANCODE_D] - (float)keys[SDL_SCANCODE_A]);

        move.z = delta_time * 6.0f *
            ((float)keys[SDL_SCANCODE_W] - (float)keys[SDL_SCANCODE_S]);

        float mouse_x, mouse_y;
        SDL_GetRelativeMouseState(&mouse_x, &mouse_y);

        world->player.tf.rotation.y += mouse_x * 0.15f;
        world->player.cam.transform.rotation.x += mouse_y * 0.15f;

        if (world->player.cam.transform.rotation.x > 89.0f)
            world->player.cam.transform.rotation.x = 89.0f;
        if (world->player.cam.transform.rotation.x < -89.0f)
            world->player.cam.transform.rotation.x = -89.0f;
    } else {
        float mouse_x, mouse_y;
        SDL_GetRelativeMouseState(&mouse_x, &mouse_y);
    }

    if (world->player.flying) {
        if (can_move) {
            float movey = (float)keys[SDL_SCANCODE_SPACE] -
                (float)keys[SDL_SCANCODE_LSHIFT];

            move.y += delta_time * 5.0f * movey;
            gm_transform_move(&world->player.tf, move);
        }
        return;
    }

    gm_vec3 *pos = &world->player.tf.position;

    bool in_water = fc_world_getblock(world, (gm_vec3i) {
        (int32_t)floorf(pos->x),
        (int32_t)floorf(pos->y),
        (int32_t)floorf(pos->z)
    }).id == FC_BLOCK_WATER;

    if (in_water) {
        world->player.velocity.y -= GRAVITY * 0.2f * delta_time;

        if (can_move && keys[SDL_SCANCODE_SPACE])
            world->player.velocity.y = SWIM_SPEED;

        world->player.velocity.y = fmaxf(world->player.velocity.y, -SWIM_SPEED);
    } else {
        world->player.velocity.y -= GRAVITY * delta_time;

        if (can_move && world->player.grounded && keys[SDL_SCANCODE_SPACE])
            world->player.velocity.y = JUMP_SPEED;

        world->player.velocity.y = fmaxf(world->player.velocity.y, -MAX_FALL);
    }

    float dy = world->player.velocity.y * delta_time;
    float moved_y = fc_sweep(world, pos, 1, dy);

    world->player.grounded = dy < 0.0f && moved_y > dy;

    if (moved_y != dy)
        world->player.velocity.y = 0.0f;

    if (can_move) {
        gm_vec3 walk = gm_vec3_roty(move, world->player.tf.rotation.y);
        fc_sweep(world, pos, 0, walk.x);
        fc_sweep(world, pos, 2, walk.z);
    }
}