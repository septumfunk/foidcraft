#include "log.h"
#include "render.h"
#include "ini.h"
#include "script.h"
#include "sf/str.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <SDL3_mixer/SDL_mixer.h>

#define FPS_SAMPLE 16
#define DAY_LENGTH (5.0f * 60.0f)

const char *DEFAULT_CONFIG = "[display]\nfps = 120 ; 0 = unlocked\nfov = 90\nwidth = 426\nheight = 240\nscale = 3\n";

typedef struct {
    bool loaded;
    uint32_t fps_target;
    float fov;
    gm_vec2u resolution;
    uint32_t scale;
} fc_config;

typedef struct {
    fc_config config;
    fc_world world;
    fc_renderer ren;
    fc_hud hud;

    uint32_t fps_sample[FPS_SAMPLE];
    uint32_t fps_index;

    float day_time;
    MIX_Mixer *mixer;
    MIX_Track *track;
    MIX_Audio *music;

    fc_api scr_api;
} fc_game;

static fc_config fc_game_config(void) {
    // defaults
    fc_config config = {
        .loaded = true,
        .fps_target = 0,
        .fov = 90,
        .resolution = {426, 240},
        .scale = 3,
    };

    ini_context_t ctx = {0};

    FILE *f = fopen("settings.ini", "r");
    if (f == NULL) {
        f = fopen("settings.ini", "w");
        if (f == NULL) {
            fc_log_err(stderr, "Config missing and failed to create");
            return (fc_config){.loaded = false};
        }
        fc_log(stderr, "Created new config");

        fwrite(DEFAULT_CONFIG, strlen(DEFAULT_CONFIG), 1, f);
        fclose(f);
        f = fopen("settings.ini", "r");
    }

    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    if (l < 0) {
        fc_log_err(stderr, "Config malformed. Delete to regenerate\n");
        fclose(f);
        return (fc_config){.loaded = false};
    }
    size_t length = (size_t)l;
    rewind(f);

    char* buffer = malloc(length + 1);
    assert(buffer);
    size_t bytes_read = fread(buffer, 1, length, f);
    buffer[bytes_read] = '\0';
    fclose(f);

    if(!ini_initialize(&ctx, buffer, bytes_read))
    {
        fc_log_err(stderr, "Config initialization failed\n");
        return (fc_config){.loaded = false};
    }

    char value[128];
    if(ini_getValue(&ctx, "display", "fps", value, sizeof(value))) {
        uint64_t target = strtoul(value, NULL, 10);
        if (target >= 0 && target <= UINT32_MAX)
            config.fps_target = (uint32_t)target;
    }
    if(ini_getValue(&ctx, "display", "fov", value, sizeof(value))) {
        float target = strtof(value, NULL);
        if (target >= 0 && target < 180)
            config.fov = target;
    }
    if(ini_getValue(&ctx, "display", "width", value, sizeof(value))) {
        uint64_t target = strtoul(value, NULL, 10);
        if (target >= 0 && target <= UINT32_MAX)
            config.resolution.x = (uint32_t)target;
    }
    if(ini_getValue(&ctx, "display", "height", value, sizeof(value))) {
        uint64_t target = strtoul(value, NULL, 10);
        if (target >= 0 && target <= UINT32_MAX)
            config.resolution.y = (uint32_t)target;
    }
    if(ini_getValue(&ctx, "display", "scale", value, sizeof(value))) {
        uint64_t target = strtoul(value, NULL, 10);
        if (target >= 0 && target <= UINT32_MAX)
            config.scale = (uint32_t)target;
    }

    ini_cleanup(&ctx);
    free(buffer);

    return config;
}

static void fc_audio_init(fc_game *game) {
    if (!MIX_Init()) {
        fc_log_err(stderr, "MIX_Init: %s", SDL_GetError());
        return;
    }

    game->mixer = MIX_CreateMixerDevice(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
        NULL
    );
    if (!game->mixer) {
        fc_log_err(stderr, "MIX_CreateMixerDevice: %s", SDL_GetError());
        return;
    }

    game->music = MIX_LoadAudio(game->mixer, "assets/music.mp3", true);
    if (!game->music) {
        fc_log_err(stderr, "MIX_LoadAudio: %s", SDL_GetError());
        return;
    }

    game->track = MIX_CreateTrack(game->mixer);
    if (!game->track) {
        fc_log_err(stderr, "MIX_CreateTrack: %s", SDL_GetError());
        return;
    }
    if (!MIX_SetTrackAudio(game->track, game->music)) {
        fc_log_err(stderr, "MIX_SetTrackAudio: %s", SDL_GetError());
        return;
    }

    SDL_PropertiesID options = SDL_CreateProperties();
    SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, -1);

    bool result = MIX_PlayTrack(game->track, options);

    SDL_DestroyProperties(options);

    if (!result)
        fc_log_err(stderr, "MIX_PlayTrack: %s", SDL_GetError());
}

static void fc_prompt_on_run(fc_renderer *ren) {
    fc_api *api = ren->prompt.load;
    fc_ex ex = fc_api_runcode(api, "=prompt", ren->prompt.text);
    if (!ex.is_ok) {
        fc_err_print(stderr, ex.err);
        sf_str_free(ex.err.specific);
    }
}
static bool fc_game_create(fc_game *out) {
    fc_config conf = fc_game_config();
    if (!conf.loaded) return false;

    fc_renderer_ex ex = fc_renderer_new((fc_renderoptions) {
        conf.resolution,
        GM_PASS_OPAQUE | GM_PASS_TRANSPARENT,
        GM_LIGHTBLUE, 4, 4, conf.fov
    }, (fc_windowoptions) {
        sf_str_cdup("Foidcraft Lite"),
        FC_WINDOW_MOUSELOCK,
        conf.scale
    }, (fc_promptoptions) {
        sf_str_cdup("Foidcraft Prompt"),
        2048, 12.0f, {60, 30}, 1.2f
    });
    if (!ex.is_ok) {
        fc_err_print(stderr, ex.err);
        return false;
    }
    ex.ok.prompt.on_run = fc_prompt_on_run;
    ex.ok.prompt.load = &out->scr_api;

    *out = (fc_game) {
        .config = conf,
        .world = fc_world_generate((gm_vec3u){FC_WORLD_X, FC_WORLD_Y, FC_WORLD_Z},
            gm_camera_perspective(conf.resolution, GM_LIGHTBLUE, conf.fov, 0.1f, 500.0f)),
        .ren = ex.ok,
        .hud = {0},
        .day_time = 0.3f,
    };
    fc_ex api_ex = fc_api_init(&out->world, "scr", &out->scr_api);
    if (!api_ex.is_ok) {
        fc_err_print(stderr, api_ex.err);
        fc_world_free(&out->world);
        return false;
    }

    out->world.player.cam.transform.parent = &out->world.player.tf;
    fc_audio_init(out);

    return true;
}

static void fc_game_run(fc_game *game) {
    uint64_t now = SDL_GetPerformanceCounter();
    uint64_t last = 0;
    uint64_t next_frame = SDL_GetTicksNS();
    while (game->ren.open) {
        const uint64_t target_frame_ns = game->config.fps_target
            ? 1000000000ULL / game->config.fps_target : 0;

        last = now;
        now = SDL_GetPerformanceCounter();
        float delta_time = (float)(now - last) / (float)SDL_GetPerformanceFrequency();

        fc_renderer_update(&game->ren);
        if (!game->ren.open) break;

        if (!game->ren.prompt.focused)
            fc_world_update_player(&game->world);

        if (game->fps_index == FPS_SAMPLE - 1) {
            memmove(game->fps_sample, game->fps_sample + 1, sizeof(uint32_t) * (FPS_SAMPLE - 1));
            game->fps_sample[game->fps_index] = (uint32_t)roundf(1.0f / delta_time);
        } else game->fps_sample[game->fps_index] = (uint32_t)roundf(1.0f / delta_time);

        uint32_t total = 0;
        for (uint32_t i = 0; i <= game->fps_index; ++i)
            total += game->fps_sample[i];
        game->hud.fps = total / (game->fps_index + 1);
        if (game->fps_index != FPS_SAMPLE - 1)
            ++game->fps_index;

        if (!game->ren.paused) {
            game->day_time += delta_time / DAY_LENGTH;
            if (game->day_time >= 1.0f)
                game->day_time -= 1.0f;
            float sun = 0.5f - 0.5f * cosf(game->day_time * 2.0f * (float)M_PI);

            game->world.global_light = (uint8_t)roundf(3.0f + 9.0f * sun);
            game->ren.raster.options.sky_color = (gm_color){
                (uint8_t)(GM_LIGHTBLUE.r * GM_CLAMP(sun, 0.2f, 1.0f)),
                (uint8_t)(GM_LIGHTBLUE.g * GM_CLAMP(sun, 0.2f, 1.0f)),
                (uint8_t)(GM_LIGHTBLUE.b * GM_CLAMP(sun, 0.2f, 1.0f)),
                255
            };
        }

        fc_render(&game->ren, &game->world, &game->world.player.cam, &game->hud);

        if (target_frame_ns) {
            next_frame += target_frame_ns;
            uint64_t t = SDL_GetTicksNS();
            if (t < next_frame)
                SDL_DelayPrecise(next_frame - t);
            else if (t - next_frame > target_frame_ns)
                next_frame = t; // fell behind, don't try to catch up
        }
    }
}

static void fc_game_cleanup(fc_game *game) {
    fc_renderer_close(&game->ren);
    fc_world_free(&game->world);
}

int main(void) {
    fc_game game;
    if (!fc_game_create(&game))
        return 1;
    fc_game_run(&game);
    fc_game_cleanup(&game);
}
