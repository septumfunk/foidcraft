#ifndef FC_SCRIPT_H
#define FC_SCRIPT_H

#include "log.h"
#include "pub/world.h"
#include <lua.h>
#include <lualib.h>
#include <luacode.h>
#include <stdbool.h>

typedef struct {
    gm_vec3 pos;
} fc_api_entdata;
typedef struct {
    bool ready;
    lua_State *s;
    sf_str scr_folder;
} fc_api;

fc_ex fc_api_init(fc_world *world, char *mods_folder, fc_api *out);
void fc_api_close(fc_api *api);

#define EXPECTED_NAME fc_reg_ex
#define EXPECTED_O int
#define EXPECTED_E fc_error
#include <sf/containers/expected.h>

fc_ex fc_api_runcode(fc_api *api, const char *name, const char *code);
fc_reg_ex fc_api_regcode(fc_api *api, const char *name, const char *code);
fc_ex fc_api_regrun(fc_api *api, int reg, fc_api_entdata data);
fc_ex fc_api_runscript(fc_api *api, const char *path);

static inline void fc_api_unreg(fc_api *api, int reg) {
    lua_unref(api->s, reg);
}

#endif // FC_SCRIPT_H
