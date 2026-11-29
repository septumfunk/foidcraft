#include "gamma/coord.h"
#include "gamma/render.h"
#include "render.h"
#include "world.h"
#include <assert.h>
#include <raylib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ini_parser.h"

#define FPS_SAMPLE 16
// 8 minutes
#define DAY_LENGTH (8 * 60.0f)

typedef struct {
    uint32_t fps_target;
    float fov;
    gm_vec2u resolution;
    uint32_t scale;
} fc_config;
static fc_config config;

static fc_blockid place_block = FC_BLOCK_RED;
static fc_renderer renderer;
static Texture2D FB_TEX;

static uint32_t fps_sample[FPS_SAMPLE] = {0};
static uint32_t fps_index = 0;

static char fps_text[16] = {0};
static char passes[64] = {0};
static char debug_text[64] = {0};
static char coord_text[64] = {0};

static fc_blockid looking = FC_BLOCK_AIR;
static float time = 0.3f;


static void init_framebuffer(gm_vec2u size, gm_color fill) {
    InitWindow((int)(config.resolution.x * config.scale), (int)(config.resolution.y * config.scale), "Foidcraft Lite");
    if (config.fps_target > 0)
        SetTargetFPS((int)config.fps_target);

    renderer = fc_renderer_new(size, config.fov, fill);
    Image img = {
        .data = renderer.fb.pixels,
        .width = (int)size.x,
        .height = (int)size.y,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,
    };
    FB_TEX = LoadTextureFromImage(img);
}

static void draw_framebuffer(void) {
    UpdateTexture(FB_TEX, renderer.fb.pixels);

    BeginDrawing();

    ClearBackground(BLACK);
    DrawTexturePro(FB_TEX,
        (Rectangle){0, 0, (float)config.resolution.x, (float)config.resolution.y},
        (Rectangle){0, 0, (float)(config.resolution.x * config.scale),
            (float)(config.resolution.y * config.scale)},
        (Vector2){0, 0}, 0, WHITE
    );
    DrawText(fps_text, 12, 8, 20, GREEN);
    DrawText(passes, 12, 32, 20, RED);
    DrawText(debug_text, 12, 56, 20, BLUE);
    DrawText(coord_text, 12, (int)(config.resolution.y * config.scale) - 48, 20, YELLOW);

    gm_color c = fc_blockdata(place_block).color;
    DrawRectangle((int)(config.resolution.x * config.scale) - 56, 8, 48, 48, (Color){c.r, c.g, c.b, c.a});
    DrawText(
        fc_blockdata(place_block).string,
        (int)(config.resolution.x * config.scale) - 56,
        58,
        16, YELLOW
    );

    int cx = config.resolution.x * config.scale / 2;
    int cy = config.resolution.y * config.scale / 2;

    DrawLine(cx - 6, cy, cx + 6, cy, WHITE);
    DrawLine(cx, cy - 6, cx, cy + 6, WHITE);

    EndDrawing();
}

void move(fc_world *world) {
    float delta_time = GetFrameTime();

    gm_vec3 move = GM_VEC3_NULL;
    float movex1 = IsKeyDown(KEY_D) - IsKeyDown(KEY_A);
    move.x += delta_time * 6.0f * movex1;
    float movey1 = IsKeyDown(KEY_SPACE) - IsKeyDown(KEY_LEFT_SHIFT);
    move.y += delta_time * 5.0f * movey1;
    float movez1 = IsKeyDown(KEY_W) - IsKeyDown(KEY_S);
    move.z += delta_time * 6.0f * movez1;

    Vector2 mouse = GetMouseDelta();
    world->player.tf.rotation.y += mouse.x * 0.15f;
    renderer.main_cam.transform.rotation.x += mouse.y * 0.15f;
    if (renderer.main_cam.transform.rotation.x > 89.0f)
        renderer.main_cam.transform.rotation.x = 89.0f;
    if (renderer.main_cam.transform.rotation.x < -89.0f)
        renderer.main_cam.transform.rotation.x = -89.0f;

    gm_transform_move(&world->player.tf, move);
}

void display_hud(fc_world *world) {
    memset(debug_text, 0, sizeof(debug_text));
    snprintf(debug_text, sizeof(debug_text), "Tri: %lu\nVert: %lu\nTrans: %lu",
        renderer.debug.tris_accum, renderer.debug.verts_accum, renderer.debug.transparent_accum
    );

    memset(coord_text, 0, sizeof(coord_text));
    snprintf(coord_text, sizeof(coord_text), "XYZ: (%d, %d, %d)\nRENDER: %u | LOOKING AT: %s",
        (int)world->player.tf.position.x, (int)world->player.tf.position.y, (int)world->player.tf.position.z,
        renderer.render_distance,
        fc_blockdata(looking).string
    );

    float dt = GetFrameTime();
    if (fps_index == FPS_SAMPLE - 1) {
        memmove(fps_sample, fps_sample + 1, sizeof(uint32_t) * (FPS_SAMPLE - 1));
        fps_sample[fps_index] = (uint32_t)roundf(1.0f / dt);
    } else fps_sample[fps_index] = (uint32_t)roundf(1.0f / dt);

    uint32_t total = 0;
    for (uint32_t i = 0; i < fps_index; ++i)
        total += fps_sample[i];
    snprintf(fps_text, sizeof(fps_text), "%u", fps_index ? total / fps_index : 0);
    if (fps_index != FPS_SAMPLE - 1) ++fps_index;

    memset(passes, 0, sizeof(passes));
    memcpy(passes, "PASS: ", 6);
    if (renderer.passes & GM_PASS_OPAQUE)
        strcat(passes, " OPAQUE");
    if (renderer.passes & GM_PASS_TRANSPARENT)
        strcat(passes, " TRANS");
    if (renderer.passes & GM_PASS_WIREFRAME)
        strcat(passes, " WIRE");
}

typedef struct {
    gm_vec3i pos;
    uint8_t light;
} fc_lightnode;

typedef struct {
    fc_lightnode *items;
    size_t head, tail, cap;
} fc_lightq;

static void fc_lightq_push(fc_lightq *q, gm_vec3i pos, uint8_t light) {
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
#define FC_DIR_DOWN 2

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

void block_selection(fc_world *world) {
    int action = IsMouseButtonPressed(MOUSE_RIGHT_BUTTON) - IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    gm_vec3 o = gm_transform_point(GM_VEC3_NULL, &renderer.main_cam.transform);
    gm_vec3 f = gm_transform_point((gm_vec3){0, 0, 1}, &renderer.main_cam.transform);
    fc_raycast look = fc_world_raycast(world, o, (gm_vec3){f.x - o.x, f.y - o.y, f.z - o.z}, 8.0f);
    if (look.hit) {
        looking = look.id;
        world->player.is_looking = true;
        world->player.looking = look.block;
    } else {
        looking = FC_BLOCK_AIR;
        world->player.is_looking = false;
    }

    if (action) {
        if (look.hit) {
            gm_vec3i to_mod = (gm_vec3i){
                look.block.x + (action == -1 ? 0 : look.normal.x),
                look.block.y + (action == -1 ? 0 : look.normal.y),
                look.block.z + (action == -1 ? 0 : look.normal.z),
            };

            gm_vec3i neighbors[] = {
                {to_mod.x - 1, to_mod.y, to_mod.z},
                {to_mod.x + 1, to_mod.y, to_mod.z},
                {to_mod.x, to_mod.y - 1, to_mod.z},
                {to_mod.x, to_mod.y + 1, to_mod.z},
                {to_mod.x, to_mod.y, to_mod.z - 1},
                {to_mod.x, to_mod.y, to_mod.z + 1},
            };

            fc_blockid replace = place_block;
            if (action == -1) {
                replace = FC_BLOCK_AIR;
                for (size_t i = 0; i < sizeof(neighbors) / sizeof(*neighbors); ++i) {
                    fc_blockid here = fc_world_getblock(world, neighbors[i]).id;
                    if (here == FC_BLOCK_WATER)
                        replace = FC_BLOCK_WATER;
                }
            }

            uint8_t ol = fc_world_getblock(world, to_mod).light;
            fc_world_setblock(world, to_mod, fc_makeblock(replace));
            fc_light_update(world, to_mod, ol);

            gm_vec3i my_chunk = fc_block_chunk(to_mod);
            fc_chunk_mesh(&renderer, world, my_chunk);

            for (size_t i = 0; i < sizeof(neighbors) / sizeof(*neighbors); ++i) {
                gm_vec3i neighbor_chunk = fc_block_chunk(neighbors[i]);
                fc_blockid here = fc_world_getblock(world, neighbors[i]).id;
                if (here == FC_BLOCK_WATER)
                    replace = FC_BLOCK_WATER;

                if (neighbor_chunk.x != my_chunk.x ||
                    neighbor_chunk.y != my_chunk.y ||
                    neighbor_chunk.z != my_chunk.z) {
                    fc_chunk_mesh(&renderer, world, neighbor_chunk);
                }
            }
        }
    }
}

const char *DEFAULT_CONFIG = "[display]\nfps = 0 ; 0 = unlocked\nfov = 90\nwidth = 426\nheight = 240\nscale = 3\n";

bool load_config(void) {
    // defaults
    config.fps_target = 0;
    config.fov = 90;
    config.resolution = (gm_vec2u){426, 240};
    config.scale = 3;

    ini_context_t ctx = {0};

    FILE *f = fopen("settings.ini", "r");
    if (f == NULL) {
        perror("Config: missing");
        f = fopen("settings.ini", "w");
        if (f == NULL) {
            perror("Config write fail: ");
            return false;
        }
        printf("Created new config\n");

        fwrite(DEFAULT_CONFIG, strlen(DEFAULT_CONFIG), 1, f);
    }

    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    if (l < 0) {
        printf("Config malformed. Delete to regenerate\n");
        fclose(f);
        return false;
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
        fprintf(stderr, "Initialization failed\n");
        return 1;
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

    return true;
}

int main(void) {
    if (!load_config()) return -1;

    init_framebuffer(config.resolution, GM_LIGHTBLUE);
    fc_world world = fc_world_generate((gm_vec3u){FC_WORLD_X, FC_WORLD_Y, FC_WORLD_Z});
    world.global_light = 3;

    renderer.main_cam.transform.parent = &world.player.tf;
    renderer.main_cam.transform.position.y = 1.75f;
    renderer.render_distance = 4;

    renderer.main_cam.filters.mask ^= GM_FILTER_DEPTHSHADE;
    renderer.main_cam.filters.depth_shade.near = 0.01f;
    renderer.main_cam.filters.depth_shade.far = renderer.render_distance * FC_CHUNK_Z;
    renderer.main_cam.filters.depth_shade.strength = 0.3f;

    DisableCursor();
    InitAudioDevice();

    Music music = {0};

    if (FileExists("music.mp3")) {
        music = LoadMusicStream("music.mp3");
        PlayMusicStream(music);
    }

    while (!WindowShouldClose()) {
        if (music.ctxData)
            UpdateMusicStream(music);
        move(&world);
        block_selection(&world);

        if (IsKeyPressed(KEY_ONE))
            renderer.passes ^= GM_PASS_OPAQUE;
        if (IsKeyPressed(KEY_TWO))
            renderer.passes ^= GM_PASS_TRANSPARENT;
        if (IsKeyPressed(KEY_THREE))
            renderer.passes ^= GM_PASS_WIREFRAME;
        if (IsKeyPressed(KEY_FOUR))
            renderer.main_cam.filters.mask ^= GM_FILTER_DEPTHSHADE;

        if (IsKeyPressed(KEY_EQUAL) && renderer.render_distance < 32) {
            renderer.render_distance += 2;
            renderer.main_cam.filters.depth_shade.far = renderer.render_distance * FC_CHUNK_Z;
        }
        if (IsKeyPressed(KEY_MINUS) && renderer.render_distance > 2) {
            renderer.render_distance -= 2;
            renderer.main_cam.filters.depth_shade.far = renderer.render_distance * FC_CHUNK_Z;
        }

        if (IsKeyPressed(KEY_Q)) {
            if (place_block == FC_BLOCK_GLASS)
                place_block = FC_BLOCK_COUNT - 1;
            else  --place_block;
        }
        if (IsKeyPressed(KEY_E)) {
            ++place_block;
            if (place_block == FC_BLOCK_COUNT)
                place_block = 1;
        }

        time += GetFrameTime() / DAY_LENGTH;
        if (time >= 1.0f)
            time -= 1.0f;
        float sun = 0.5f - 0.5f * cosf(time * 2.0f * (float)M_PI);

        world.global_light = (uint8_t)roundf(3.0f + 9.0f * sun);
        renderer.sky_color = (gm_color){
            (uint8_t)(GM_LIGHTBLUE.r * GM_CLAMP(sun, 0.2f, 1.0f)),
            (uint8_t)(GM_LIGHTBLUE.g * GM_CLAMP(sun, 0.2f, 1.0f)),
            (uint8_t)(GM_LIGHTBLUE.b * GM_CLAMP(sun, 0.2f, 1.0f)),
            255
        };

        fc_render_world(&renderer, &world);
        display_hud(&world);
        draw_framebuffer();
    }
    UnloadMusicStream(music);
    CloseAudioDevice();

    return 0;
}
