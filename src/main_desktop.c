// Desktop entry point (Windows, Linux, macOS).
//
// Controls: arrow keys move, Z shoots (hold), Z / Enter / R start or restart,
// Esc quits. The game renders at 480x720 into a texture that is letterboxed
// into the (resizable) window.
//
// Debug: `-autotest` plays the whole level with an invincible auto-firing
// witch and prints wave timings; add `-shots <dir>` to save a screenshot
// every 5 seconds of game time.
//
// `-psp-icon <file.png>` renders the 144x80 PSP menu icon (psp/ICON0.PNG)
// from the game's own art and exits.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "audio.h"

static void draw_world(void)
{
    draw_background(g.anim_t);
    if (g.state == STATE_TITLE) {
        draw_title("ARROW KEYS  -  move", "Z  -  shoot", "PRESS Z TO START");
        return;
    }
    draw_entities();
}

static int make_psp_icon(const char *path)
{
    const RenderTexture2D icon = LoadRenderTexture(144, 80);
    BeginTextureMode(icon);
    ClearBackground(BLACK);
    Camera2D cam = { 0 };
    cam.zoom = 0.75f;
    cam.offset = (Vector2){ 30 - 372 * 0.75f, 40 - 118 * 0.75f }; // the moon behind the witch
    BeginMode2D(cam);
    draw_background(1.5f);
    EndMode2D();
    draw_sprite(spr_witch, (Vector2){ 30, 42 }, 3, false, WHITE, 0, 1, 1);
    const char *words[2] = { "WITCH", "SHOOTER" };
    const Color colors[2] = { COL_PURPLE, COL_YELLOW };
    for (int i = 0; i < 2; i++) {
        // Letter spacing 1 instead of DrawText's 2 so "SHOOTER" fits.
        const Vector2 size = MeasureTextEx(GetFontDefault(), words[i], 20, 1);
        const Vector2 pos = { floorf(98 - size.x / 2), (float)(16 + 26 * i) };
        DrawTextEx(GetFontDefault(), words[i], (Vector2){ pos.x + 1, pos.y + 1 }, 20, 1, BLACK);
        DrawTextEx(GetFontDefault(), words[i], pos, 20, 1, colors[i]);
    }
    EndTextureMode();
    Image img = LoadImageFromTexture(icon.texture);
    ImageFlipVertical(&img);
    const bool ok = ExportImage(img, path);
    UnloadImage(img);
    UnloadRenderTexture(icon);
    return ok ? 0 : 1;
}

static int run_autotest(RenderTexture2D target, const char *shots_dir)
{
    reset_game();
    int max_bullets = 0;
    while (g.state == STATE_PLAYING && g.time < 600) {
        update_game();
        if (g.bullet_count > max_bullets) max_bullets = g.bullet_count;
        if (shots_dir != NULL && g.ticks % 300 == 0) {
            g.anim_t = g.time;
            BeginTextureMode(target);
            draw_world();
            draw_hud(14);
            draw_banner();
            EndTextureMode();
            Image img = LoadImageFromTexture(target.texture);
            ImageFlipVertical(&img);
            ExportImage(img, TextFormat("%s/shot_%04d.png", shots_dir, g.ticks / 60));
            UnloadImage(img);
        }
        if (g.ticks % 600 == 0) {
            printf("t=%.0f wave=%d enemies=%d bullets=%d boss=%s hp=%d\n", (double)g.time, g.wave, g.enemy_count,
                   g.bullet_count, BOSS_STATE_NAMES[g.boss.state], g.boss.hp);
        }
    }
    printf("END state=%s t=%.2f score=%d kills=%d max_bullets=%d\n", STATE_NAMES[g.state], (double)g.time, g.score,
           g.kills, max_bullets);
    return 0;
}

int main(int argc, char **argv)
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(W, H, "Witch Shooter");

    // Shrink the window on small displays.
    const int mh = GetMonitorHeight(GetCurrentMonitor());
    if (mh > 0 && mh < H + 120) {
        const int h = mh - 120;
        SetWindowSize((int)((float)h * W / H), h);
    }
    SetTargetFPS(60);
    SetExitKey(KEY_ESCAPE);

    load_sprites();
    audio_init();

    const RenderTexture2D target = LoadRenderTexture(W, H);
    SetTextureFilter(target.texture, TEXTURE_FILTER_BILINEAR);

    g.state = STATE_TITLE;
    g.fx_rng = (Rng){ 777 };
    const char *shots_dir = NULL;
    const char *icon_path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-autotest") == 0) autotest = true;
        if (strcmp(argv[i], "-shots") == 0 && i + 1 < argc) shots_dir = argv[i + 1];
        if (strcmp(argv[i], "-psp-icon") == 0 && i + 1 < argc) icon_path = argv[i + 1];
    }

    int result = 0;
    if (icon_path != NULL) {
        result = make_psp_icon(icon_path);
    } else if (autotest) {
        result = run_autotest(target, shots_dir);
    } else {
        float acc = 0;
        while (!WindowShouldClose()) {
            audio_update();
            const float frame_dt = minf(GetFrameTime(), 0.1f);
            g.anim_t += frame_dt;

            input.left = IsKeyDown(KEY_LEFT);
            input.right = IsKeyDown(KEY_RIGHT);
            input.up = IsKeyDown(KEY_UP);
            input.down = IsKeyDown(KEY_DOWN);
            input.fire = IsKeyDown(KEY_Z);
            const bool start_pressed = IsKeyPressed(KEY_Z) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_R);
            if (game_frame_flow(frame_dt, start_pressed)) acc = 0;

            // Fixed timestep keeps every run identical.
            acc += frame_dt;
            while (acc >= DT) {
                acc -= DT;
                game_tick();
            }

            // Render the game at its logical resolution.
            BeginTextureMode(target);
            ClearBackground(BLACK);
            Camera2D cam = { 0 };
            cam.zoom = 1;
            cam.offset = (Vector2){ sinf(g.anim_t * 83) * g.shake * 0.5f, cosf(g.anim_t * 71) * g.shake * 0.5f };
            BeginMode2D(cam);
            draw_world();
            EndMode2D();
            if (g.flash_white > 0) DrawRectangle(0, 0, W, H, with_alpha(COL_WHITE, g.flash_white * 0.6f));
            if (g.state != STATE_TITLE) draw_hud(14);
            if (g.state == STATE_PLAYING) draw_banner();
            if (g.state == STATE_DEAD) draw_end_card(false, "Press Z or ENTER to restart");
            if (g.state == STATE_VICTORY) draw_end_card(true, "Press Z or ENTER to restart");
            EndTextureMode();

            // Letterbox to the window.
            const float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
            const float scale = minf(sw / W, sh / H);
            const float dw = W * scale, dh = H * scale;
            BeginDrawing();
            ClearBackground(BLACK);
            DrawTexturePro(target.texture, (Rectangle){ 0, 0, W, -H }, (Rectangle){ (sw - dw) / 2, (sh - dh) / 2, dw, dh },
                           (Vector2){ 0, 0 }, 0, WHITE);
            EndDrawing();
        }
    }

    UnloadRenderTexture(target);
    unload_sprites();
    audio_shutdown();
    CloseWindow();
    return result;
}
