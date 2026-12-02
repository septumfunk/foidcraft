#ifndef FC_SCRIPT_H
#define FC_SCRIPT_H

#include "log.h"
#include "pub/world.h"
#include <lua.h>
#include <lualib.h>
#include <luacode.h>
#include <stdbool.h>

typedef struct {
    bool ready;
    lua_State *s;
    sf_str scr_folder;
} fc_api;

fc_ex fc_api_init(fc_world *world, char *mods_folder, fc_api *out);
void fc_api_close(fc_api *api);

fc_ex fc_api_runcode(fc_api *api, const char *name, const char *code);
fc_ex fc_api_runscript(fc_api *api, const char *path);

#endif // FC_SCRIPT_H
