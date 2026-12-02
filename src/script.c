#include "script.h"
#include "log.h"
#include "lua.h"
#include "luacode.h"
#include "lualib.h"
#include "pub/world.h"
#include "sf/fs.h"
#include "sf/str.h"
#include <assert.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    fc_api *api;
    fc_world *world;
} fc_ud;

static fc_world *world_of(lua_State *L) {
    return ((fc_ud *)lua_callbacks(L)->userdata)->world;
}

static fc_api *api_of(lua_State *L) {
    return ((fc_ud *)lua_callbacks(L)->userdata)->api;
}
static inline gm_vec3i check_xyzi(lua_State *L, int idx, int *next) {
    gm_vec3i v;

    if (lua_istable(L, idx)) {
        lua_rawgeti(L, idx, 1);
        v.x = (int32_t)floor(luaL_checknumber(L, -1));
        lua_pop(L, 1);

        lua_rawgeti(L, idx, 2);
        v.y = (int32_t)floor(luaL_checknumber(L, -1));
        lua_pop(L, 1);

        lua_rawgeti(L, idx, 3);
        v.z = (int32_t)floor(luaL_checknumber(L, -1));
        lua_pop(L, 1);

        if (next) *next = idx + 1;
    } else {
        v.x = (int32_t)floor(luaL_checknumber(L, idx));
        v.y = (int32_t)floor(luaL_checknumber(L, idx + 1));
        v.z = (int32_t)floor(luaL_checknumber(L, idx + 2));

        if (next) *next = idx + 3;
    }

    return v;
}
static inline gm_vec3 check_xyz(lua_State *L, int idx, int *next) {
    gm_vec3 v;

    if (lua_istable(L, idx)) {
        lua_rawgeti(L, idx, 1);
        v.x = (float)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        lua_rawgeti(L, idx, 2);
        v.y = (float)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        lua_rawgeti(L, idx, 3);
        v.z = (float)luaL_checknumber(L, -1);
        lua_pop(L, 1);

        if (next) *next = idx + 1;
    } else {
        v.x = (float)luaL_checknumber(L, idx);
        v.y = (float)luaL_checknumber(L, idx + 1);
        v.z = (float)luaL_checknumber(L, idx + 2);

        if (next) *next = idx + 3;
    }

    return v;
}

static bool name_eq(const char *a, const char *b) {
    for (; *a && *b; ++a, ++b)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    return *a == *b;
}

static fc_blockid check_block_id(lua_State *L, int idx) {
    if (lua_isnumber(L, idx)) {
        int id = luaL_checkinteger(L, idx);
        if (id < 0 || id >= FC_BLOCK_COUNT) luaL_argerror(L, idx, "invalid block id");
        return (fc_blockid)id;
    }
    const char *name = luaL_checkstring(L, idx);
    for (int i = 0; i < FC_BLOCK_COUNT; ++i)
        if (name_eq(name, FC_BLOCKDATA[i].string)) return (fc_blockid)i;
    luaL_error(L, "unknown block '%s'", name);
}

static int l_block_get(lua_State *L) {
    gm_vec3i p = check_xyzi(L, 1, NULL);
    lua_pushinteger(L, (int)fc_world_getblock(world_of(L), p).id);
    return 1;
}

static int l_block_set(lua_State *L) {
    int i = 1;
    gm_vec3i p = check_xyzi(L, 1, &i);
    fc_blockid id = check_block_id(L, i);
    fc_world *world = world_of(L);

    fc_world_setblock(world, p, fc_makeblock(id));

    gm_vec3i my_chunk = fc_block_chunk(p);
    fc_chunk_mesh(world, my_chunk);
    return 0;
}

static int l_block_fill(lua_State *L) {
    int i = 1;
    gm_vec3i p = check_xyzi(L, i, &i);
    gm_vec3i t = check_xyzi(L, i, &i);
    fc_blockid id = check_block_id(L, i);
    fc_world *world = world_of(L);
    gm_vec3i min = { GM_MIN(p.x, t.x), GM_MIN(p.y, t.y), GM_MIN(p.z, t.z) };
    gm_vec3i max = { GM_MAX(p.x, t.x), GM_MAX(p.y, t.y), GM_MAX(p.z, t.z) };

    // Modify blocks
    for (int y = min.y; y < max.y; ++y) {
        for (int z = min.z; z < max.z; ++z) {
            for (int x = min.x; x < max.x; ++x) {
                fc_world_setblock(
                    world,
                    (gm_vec3i){x, y, z},
                    fc_makeblock(id)
                );
            }
        }
    }

    // Calculate affected chunk bounds
    gm_vec3i cmin = fc_block_chunk(min);
    gm_vec3i cmax = fc_block_chunk((gm_vec3i){
        max.x - 1,
        max.y - 1,
        max.z - 1
    });
    for (int y = cmin.y; y <= cmax.y; ++y) {
        for (int z = cmin.z; z <= cmax.z; ++z) {
            for (int x = cmin.x; x <= cmax.x; ++x) {
                fc_chunk_mesh(world, (gm_vec3i){x, y, z});
            }
        }
    }

    return 0;
}

static void fc_api_fromscr(fc_api *api);
static int l_script_run(lua_State *L) {
    const char *path = luaL_checkstring(L, 1);
    fc_api *api = api_of(L);
    fc_api_fromscr(api);

    fc_ex run = fc_api_runscript(api, path);
    if (!run.is_ok) {
        fc_err_print(stderr, run.err);
        sf_str_free(run.err.specific);
        return 1;
    }
    return 0;
}


static inline void push_vec3i(lua_State *L, gm_vec3i v) {
    lua_createtable(L, 3, 0);

    lua_pushinteger(L, v.x);
    lua_rawseti(L, -2, 1);

    lua_pushinteger(L, v.y);
    lua_rawseti(L, -2, 2);

    lua_pushinteger(L, v.z);
    lua_rawseti(L, -2, 3);

    lua_getglobal(L, "vec3i");
    lua_setmetatable(L, -2);
}
static inline void push_vec3(lua_State *L, gm_vec3 v) {
    lua_createtable(L, 3, 0);

    lua_pushnumber(L, v.x);
    lua_rawseti(L, -2, 1);

    lua_pushnumber(L, v.y);
    lua_rawseti(L, -2, 2);

    lua_pushnumber(L, v.z);
    lua_rawseti(L, -2, 3);

    lua_getglobal(L, "vec3");
    lua_setmetatable(L, -2);
}

static int l_vec3_eq(lua_State *L) {
    int i = 1;
    gm_vec3 a = check_xyz(L, i, &i);
    gm_vec3 b = check_xyz(L, i, &i);
    lua_pushboolean(L, a.x == b.x && a.y == b.y && a.z == b.z);

    return 1;
}
static int l_vec3_floor(lua_State *L) {
    int i = 1;
    gm_vec3 v = check_xyz(L, i, &i);
    push_vec3(L, (gm_vec3){floorf(v.x), floorf(v.y), floorf(v.z)});

    return 1;
}

static int l_vec3i_eq(lua_State *L) {
    int i = 1;
    gm_vec3i a = check_xyzi(L, i, &i);
    gm_vec3i b = check_xyzi(L, i, &i);
    lua_pushboolean(L, a.x == b.x && a.y == b.y && a.z == b.z);

    return 1;
}

static int l_vec3_add(lua_State *L) {
    int i = 1;
    gm_vec3 a = check_xyz(L, i, &i);
    gm_vec3 b = check_xyz(L, i, &i);
    push_vec3(L, (gm_vec3){a.x + b.x, a.y + b.y, a.z + b.z});
    return 1;
}
static int l_vec3i_add(lua_State *L) {
    int i = 1;
    gm_vec3i a = check_xyzi(L, i, &i);
    gm_vec3i b = check_xyzi(L, i, &i);
    push_vec3i(L, (gm_vec3i){a.x + b.x, a.y + b.y, a.z + b.z});

    return 1;
}
static int l_vec3_sub(lua_State *L) {
    int i = 1;
    gm_vec3 a = check_xyz(L, i, &i);
    gm_vec3 b = check_xyz(L, i, &i);
    push_vec3(L, (gm_vec3){a.x - b.x, a.y - b.y, a.z - b.z});
    return 1;
}
static int l_vec3i_sub(lua_State *L) {
    int i = 1;
    gm_vec3i a = check_xyzi(L, i, &i);
    gm_vec3i b = check_xyzi(L, i, &i);
    push_vec3i(L, (gm_vec3i){a.x - b.x, a.y - b.y, a.z - b.z});

    return 1;
}

static int l_vec3_from(lua_State *L) {
    gm_vec3 v = check_xyz(L, 1, NULL);
    lua_newtable(L);

    lua_pushnumber(L, v.x);
    lua_rawseti(L, -2, 1);
    lua_pushnumber(L, v.y);
    lua_rawseti(L, -2, 2);
    lua_pushnumber(L, v.z);
    lua_rawseti(L, -2, 3);

    lua_getglobal(L, "vec3");
    lua_setmetatable(L, -2);

    return 1;
}
static int l_vec3i_from(lua_State *L) {
    gm_vec3i v = check_xyzi(L, 1, NULL);
    lua_newtable(L);

    lua_pushinteger(L, v.x);
    lua_rawseti(L, -2, 1);
    lua_pushinteger(L, v.y);
    lua_rawseti(L, -2, 2);
    lua_pushinteger(L, v.z);
    lua_rawseti(L, -2, 3);

    lua_getglobal(L, "vec3i");
    lua_setmetatable(L, -2);

    return 1;
}

// api

static inline void fc_api_toscr(fc_api *api) {
    lua_State *L = api->s;
    fc_world *world = world_of(L);

    lua_getglobal(L, "player");

    // Position
    push_vec3(L, world->player.tf.position);
    lua_setfield(L, -2, "pos");

    // Rotation
    push_vec3(L, world->player.tf.rotation);
    lua_setfield(L, -2, "rot");

    // Velocity
    push_vec3(L, world->player.velocity);
    lua_setfield(L, -2, "vel");

    // Looking
    lua_pushboolean(L, world->player.is_looking);
    lua_setfield(L, -2, "looking");

    if (world->player.is_looking)
        push_vec3i(L, world->player.looking);
    else
        lua_pushnil(L);

    lua_setfield(L, -2, "look");

    if (world->player.is_looking)
        push_vec3i(L, world->player.face);
    else
        lua_pushnil(L);

    lua_setfield(L, -2, "lookface");

    lua_pop(L, 1);
}
static inline void fc_api_toscrent(fc_api *api, fc_api_entdata data) {
    lua_State *L = api->s;

    lua_getglobal(L, "entity");

    // Position
    push_vec3(L, data.pos);
    lua_setfield(L, -2, "pos");

    lua_pop(L, 1);
}
static inline gm_vec3i read_vec3i(lua_State *L, int idx) {
    gm_vec3i v;

    lua_rawgeti(L, idx, 1);
    v.x = (int32_t)luaL_checkinteger(L, -1);
    lua_pop(L, 1);

    lua_rawgeti(L, idx, 2);
    v.y = (int32_t)luaL_checkinteger(L, -1);
    lua_pop(L, 1);

    lua_rawgeti(L, idx, 3);
    v.z = (int32_t)luaL_checkinteger(L, -1);
    lua_pop(L, 1);

    return v;
}
static inline gm_vec3 read_vec3(lua_State *L, int idx) {
    gm_vec3 v;

    lua_rawgeti(L, idx, 1);
    v.x = (float)luaL_checknumber(L, -1);
    lua_pop(L, 1);

    lua_rawgeti(L, idx, 2);
    v.y = (float)luaL_checknumber(L, -1);
    lua_pop(L, 1);

    lua_rawgeti(L, idx, 3);
    v.z = (float)luaL_checknumber(L, -1);
    lua_pop(L, 1);

    return v;
}

static void fc_api_fromscr(fc_api *api) {
    lua_State *L = api->s;
    fc_world *world = world_of(L);

    lua_getglobal(L, "player");

    // Position
    lua_getfield(L, -1, "pos");
    gm_vec3 pos = read_vec3(L, -1);
    lua_pop(L, 1);

    gm_vec3 new_pos = {
        pos.x,
        pos.y,
        pos.z
    };
    gm_vec3 old_pos = world->player.tf.position;

    if (new_pos.x != old_pos.x ||
        new_pos.y != old_pos.y ||
        new_pos.z != old_pos.z) {
        world->player.tf.position = new_pos;
        world->player.velocity = GM_VEC3_NULL;
        world->player.grounded = false;
    }

    // Position
    lua_getfield(L, -1, "rot");
    gm_vec3 rot = read_vec3(L, -1);
    lua_pop(L, 1);

    // Velocity
    lua_getfield(L, -1, "vel");
    gm_vec3 vel = read_vec3(L, -1);
    lua_pop(L, 1);
    world->player.velocity = vel;

    gm_vec3 new_rot = {
        rot.x,
        rot.y,
        rot.z
    };
    gm_vec3 old_rot = world->player.tf.rotation;

    if (new_rot.x != old_rot.x ||
        new_rot.y != old_rot.y ||
        new_rot.z != old_rot.z)
        world->player.tf.rotation = new_rot;

    lua_pop(L, 1);
}

typedef struct { const char *name; int value; } mod_int;
static void push_module(lua_State *L, const luaL_Reg *funcs, size_t funcs_s, const mod_int *consts, size_t consts_s) {
    lua_createtable(L, 0, 0);
    for (const luaL_Reg *f = funcs; f && f < funcs + funcs_s; ++f) {
        lua_pushcfunction(L, f->func, f->name);
        lua_setfield(L, -2, f->name);
    }
    for (const mod_int *c = consts; c && c < consts + consts_s; ++c) {
        lua_pushinteger(L, c->value);
        lua_setfield(L, -2, c->name);
    }
    lua_setreadonly(L, -1, 1);
}

fc_ex fc_api_init(fc_world *world, char *scr_folder, fc_api *out) {
    lua_State *s = luaL_newstate();
    fc_ud *ud = malloc(sizeof(fc_ud));
    *ud = (fc_ud){ out, world };

    lua_callbacks(s)->userdata = ud;
    luaL_openlibs(s);

    mod_int blocks[FC_BLOCK_COUNT];
    for (fc_blockid i = 0; i < FC_BLOCK_COUNT; ++i)
        blocks[i] = (mod_int){fc_blockdata(i).string, (int)i};
    push_module(s, (const luaL_Reg[]) {
        {"get", l_block_get},
        {"set", l_block_set},
        {"fill", l_block_fill},
    }, 3, blocks, FC_BLOCK_COUNT);
    lua_setglobal(s, "block");
    push_module(s, (const luaL_Reg[]) {
        {"run", l_script_run},
    }, 1, NULL, 0);
    lua_setglobal(s, "script");

    push_module(s, (const luaL_Reg[]) {
        {"from", l_vec3_from},
        {"equals", l_vec3_eq},
        {"floor", l_vec3_floor},
        {"__eq", l_vec3_eq},
        {"__add", l_vec3_add},
        {"__sub", l_vec3_sub},
    }, 5, NULL, 0);
    lua_setglobal(s, "vec3");
    push_module(s, (const luaL_Reg[]) {
        {"from", l_vec3i_from},
        {"equals", l_vec3i_eq},
        {"__eq", l_vec3i_eq},
        {"__add", l_vec3i_add},
        {"__sub", l_vec3i_sub},
    }, 5, NULL, 0);
    lua_setglobal(s, "vec3i");

    luaL_sandbox(s);
    luaL_sandboxthread(s);
    lua_setsafeenv(s, LUA_GLOBALSINDEX, 0);

    lua_createtable(s, 0, 3);
    lua_setglobal(s, "player");
    lua_createtable(s, 0, 3);
    lua_setglobal(s, "entity");

    *out = (fc_api) {
        true,
        s,
        sf_str_cdup(scr_folder),
    };
    return fc_ex_ok();
}
void fc_api_close(fc_api *api) {
    free(lua_callbacks(api->s)->userdata);
    lua_close(api->s);
    api->ready = false;
    sf_str_free(api->scr_folder);
}

static fc_ex fc_api_run(
    fc_api *api,
    const char *name,
    const char *code,
    size_t code_s,
    int *reg
) {
    size_t bc_s = 0;
    char *bc = luau_compile(code, code_s, NULL, &bc_s);

    if (!bc)
        return fc_ex_err(fc_err(
            FC_LUAU_LOAD_FAIL,
            sf_str_fmt("Failed to compile script")
        ));

    int status = luau_load(api->s, name, bc, bc_s, 0);
    free(bc);

    if (status != 0) {
        fc_ex ex = fc_ex_err(fc_err(
            FC_LUAU_LOAD_FAIL,
            sf_str_fmt("%s", lua_tostring(api->s, -1))
        ));
        lua_pop(api->s, 1);
        return ex;
    }

    if (reg) {
        lua_pushvalue(api->s, -1);
        *reg = lua_ref(api->s, -1);
        return fc_ex_ok();
    }

    fc_api_toscr(api);

    if (lua_pcall(api->s, 0, 0, 0) != 0) {
        fc_ex ex = fc_ex_err(fc_err(
            FC_LUAU_RUNTIME_ERROR,
            sf_str_fmt("%s", lua_tostring(api->s, -1))
        ));
        lua_pop(api->s, 1);
        return ex;
    }

    fc_api_fromscr(api);

    return fc_ex_ok();
}

fc_ex fc_api_runcode(fc_api *api, const char *name, const char *code) {
    return fc_api_run(api, name, code, strlen(code), NULL);
}

fc_reg_ex fc_api_regcode(fc_api *api, const char *name, const char *code) {
    int reg;
    fc_ex ex = fc_api_run(api, name, code, strlen(code), &reg);
    if (ex.is_ok)
        return fc_reg_ex_ok(reg);
    return fc_reg_ex_err(ex.err);
}

fc_ex fc_api_regrun(fc_api *api, int reg, fc_api_entdata data) {
    lua_getref(api->s, reg);

    fc_api_toscr(api);
    fc_api_toscrent(api, data);
    if (lua_pcall(api->s, 0, 0, 0) != 0) {
        fc_ex ex = fc_ex_err(fc_err(
            FC_LUAU_RUNTIME_ERROR,
            sf_str_fmt("%s", lua_tostring(api->s, -1))
        ));
        lua_pop(api->s, 1);
        return ex;
    }
    fc_api_fromscr(api);

    return fc_ex_ok();
}

fc_ex fc_api_runscript(fc_api *api, const char *path) {
    sf_str fpath = sf_str_fmt("%s/%s", api->scr_folder.c_str, path);
    if (!sf_file_exists(fpath))
        return fc_ex_err(fc_err(FC_LUAU_FILE_ERROR, fpath));

    size_t s = (size_t)sf_file_size(fpath);
    uint8_t *buf = malloc(s + 1);
    assert(buf);
    buf[s] = 0;

    sf_fs_ex ex = sf_load_file(buf, fpath);
    if (!ex.is_ok) {
        free(buf);
        return fc_ex_err(fc_err(FC_LUAU_FILE_ERROR, fpath));
    }

    size_t nlen = strlen(path);
    char *nname = malloc(nlen + 1);
    *nname = '=';
    nname[nlen] = 0;
    memcpy(nname + 1, path, nlen);

    fc_ex m_ex = fc_api_run(api, nname, (char *)buf, s, NULL);
    sf_str_free(fpath);
    free(buf);
    free(nname);

    return m_ex;
}
