#include "gamma/coord.h"
#include "gamma/render.h"
#include "render.h"
#include "world.h"
#include <raylib.h>
#include <stdio.h>
#include <string.h>

#define FPS        0
#define FPS_SAMPLE 255
#define WIDTH      320
#define HEIGHT     240
#define SCALE      4

static bk_renderer renderer;
static Texture2D FB_TEX;
static uint32_t fps_sample[FPS_SAMPLE] = {0};
static uint32_t fps_index = 0;
static char fps_text[16] = {0};
static char passes[64] = {0};
static char debug_text[64] = {0};

static void init_framebuffer(gm_vec2u size, gm_color fill) {
    InitWindow(WIDTH * SCALE, HEIGHT * SCALE, "Gamma (Raylib)");
    if (FPS > 0) SetTargetFPS(FPS);

    renderer = bk_renderer_new(size, 90, fill);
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
    DrawTexturePro(FB_TEX, (Rectangle){0, 0, WIDTH, HEIGHT}, (Rectangle){0, 0, WIDTH * SCALE, HEIGHT * SCALE}, (Vector2){0, 0}, 0, WHITE);
    DrawText(fps_text, 12, 8, 20, GREEN);
    DrawText(passes, 12, 32, 20, RED);
    DrawText(debug_text, 12, 56, 20, BLUE);
    EndDrawing();
}

int main(void) {
    init_framebuffer((gm_vec2u){WIDTH, HEIGHT}, GM_LIGHTBLUE);
    bk_world world = bk_world_generate(BK_BLOCK_DIRT, (gm_vec3u){BK_WORLD_X, BK_WORLD_Y, BK_WORLD_Z});
    renderer.main_cam.transform.parent = &world.player.tf;

    while (!WindowShouldClose()) {
        float delta_time = GetFrameTime();

        gm_vec3 move = GM_VEC3_NULL;
        float movex1 = IsKeyDown(KEY_D) - IsKeyDown(KEY_A);
        move.x += delta_time * 15.0f * movex1;
        float movey1 = IsKeyDown(KEY_UP) - IsKeyDown(KEY_DOWN);
        move.y += delta_time * 15.0f * movey1;
        float movez1 = IsKeyDown(KEY_W) - IsKeyDown(KEY_S);
        move.z += delta_time * 15.0f * movez1;

        float roty1 = IsKeyDown(KEY_RIGHT) - IsKeyDown(KEY_LEFT);
        world.player.tf.rotation.y += delta_time * 100.0f * roty1;
        gm_transform_move(&world.player.tf, move);

        if (IsKeyPressed(KEY_ONE))
            renderer.main_cam.passes ^= GM_PASS_OPAQUE;
        if (IsKeyPressed(KEY_TWO))
            renderer.main_cam.passes ^= GM_PASS_TRANSPARENT;
        if (IsKeyPressed(KEY_THREE))
            renderer.main_cam.passes ^= GM_PASS_WIREFRAME;

        memset(passes, 0, sizeof(passes));
        memcpy(passes, "PASS: ", 6);
        if (renderer.main_cam.passes & GM_PASS_OPAQUE)
            strcat(passes, " OPAQUE");
        if (renderer.main_cam.passes & GM_PASS_TRANSPARENT)
            strcat(passes, " TRANS");
        if (renderer.main_cam.passes & GM_PASS_WIREFRAME)
            strcat(passes, " WIRE");

        bk_render_world(&renderer, &world);
        memset(debug_text, 0, sizeof(debug_text));
        snprintf(debug_text, sizeof(debug_text), "Tri: %lu\nVert: %lu\nTrans: %lu", 
            renderer.debug.tris_accum, renderer.debug.verts_accum, renderer.debug.transparent_accum
        );

        float dt = GetFrameTime();
        if (fps_index == FPS_SAMPLE - 1) {
            memmove(fps_sample, fps_sample + 1, sizeof(uint32_t) * (FPS_SAMPLE - 1));
            fps_sample[fps_index] = (uint32_t)roundf(1.0f / dt);
        } else fps_sample[fps_index] = (uint32_t)roundf(1.0f / dt);

        uint32_t total = 0;
        for (uint32_t i = 0; i < fps_index; ++i)
            total += fps_sample[i];
        snprintf(fps_text, sizeof(fps_text), "%u", total / fps_index);
        if (fps_index != FPS_SAMPLE - 1) ++fps_index;

        draw_framebuffer();
    }

    return 0;
}
