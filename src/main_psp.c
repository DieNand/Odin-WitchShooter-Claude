// PSP entry point.
//
// The 480x720 portrait playfield has to fit the PSP's 480x272 landscape
// screen, so there are three screen layouts, cycled with SELECT:
//   - Normal: the playfield scaled to the screen height (181x272) in the
//     middle, with score, wave and boss info in side panels.
//   - Vertical (D-pad at the bottom / D-pad at the top): the picture is
//     rotated so the PSP can be held upright; the playfield is 272x408.
//
// Controls: D-pad or analog stick move, Cross or Square shoot (hold),
// START or Cross start and restart, SELECT changes the layout, HOME quits.
//
// Drawing goes through the batched primitives in gfx_psp.c. raylib's PSP port
// has no render textures, so the playfield is drawn straight to the screen
// through a Camera2D that scales it (and rotates it for the vertical
// layouts). eglSwapBuffers waits for vblank, so frames are paced by the
// display and the simulation runs one fixed step per vblank.
#include <pspdisplay.h>
#include <pspkernel.h>
#include <psppower.h>

#include <math.h>

#include "raylib.h"

#include "audio.h"
#include "game.h"
#include "gfx.h"

PSP_MODULE_INFO("Witch Shooter", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024); // all free memory except 1 MB for the system and threads

enum { SCREEN_W = 480, SCREEN_H = 272 };

// Normal layout: 720 playfield units -> 272 pixels, centred horizontally.
#define NORMAL_SCALE ((float)SCREEN_H / H)
#define NORMAL_X0 ((SCREEN_W - W * NORMAL_SCALE) / 2)
#define NORMAL_X1 (NORMAL_X0 + W * NORMAL_SCALE)

// Vertical layouts: 480 playfield units -> 272 pixels across the short side,
// leaving a band of TATE_BAND pixels at either end of the long side.
#define TATE_SCALE ((float)SCREEN_H / W)
#define TATE_BAND ((SCREEN_W - H * TATE_SCALE) / 2)

#define STICK_THRESHOLD 0.5f

typedef enum {
    LAYOUT_NORMAL,
    LAYOUT_DPAD_BOTTOM, // PSP turned anticlockwise
    LAYOUT_DPAD_TOP,    // PSP turned clockwise
    LAYOUT_COUNT,
} Layout;

static Layout layout = LAYOUT_NORMAL;

static const Color PANEL_BG = { 16, 9, 34, 255 };
static const Color PANEL_EDGE = { 92, 44, 140, 255 };
static const Color DIM = { 245, 245, 255, 150 };

//------------------------------------------------------------------------------
// Layouts
//------------------------------------------------------------------------------

// Maps playfield units to the screen for the current layout, shifted by the
// screen-shake offset.
static Camera2D playfield_camera(Vector2 shake)
{
    Camera2D cam = { 0 };
    cam.target = (Vector2){ -shake.x, -shake.y };
    switch (layout) {
    case LAYOUT_NORMAL:
        cam.offset = (Vector2){ NORMAL_X0, 0 };
        cam.zoom = NORMAL_SCALE;
        break;
    case LAYOUT_DPAD_BOTTOM: // the screen's right edge is the top of the playfield
        cam.offset = (Vector2){ SCREEN_W - TATE_BAND, 0 };
        cam.rotation = 90;
        cam.zoom = TATE_SCALE;
        break;
    case LAYOUT_DPAD_TOP: // the screen's left edge is the top of the playfield
        cam.offset = (Vector2){ TATE_BAND, SCREEN_H };
        cam.rotation = -90;
        cam.zoom = TATE_SCALE;
        break;
    default:
        break;
    }
    return cam;
}

static void begin_playfield(Vector2 shake)
{
    gfx_flush();
    BeginMode2D(playfield_camera(shake));
    gfx_set_scale(layout == LAYOUT_NORMAL ? NORMAL_SCALE : TATE_SCALE);
}

static void end_playfield(void)
{
    gfx_flush();
    EndMode2D();
    gfx_set_scale(1);
}

//------------------------------------------------------------------------------
// Screen-space text for the normal layout
//------------------------------------------------------------------------------

static void ui_text(const char *text, float x, float y, int size, Color color)
{
    const int shadow = size >= 20 ? 2 : 1;
    gfx_text(text, (int)x + shadow, (int)y + shadow, size, (Color){ 0, 0, 0, color.a });
    gfx_text(text, (int)x, (int)y, size, color);
}

static void ui_text_center(const char *text, float cx, float y, int size, Color color)
{
    ui_text(text, cx - (float)(MeasureText(text, size) / 2), y, size, color);
}

static void ui_text_right(const char *text, float rx, float y, int size, Color color)
{
    ui_text(text, rx - (float)MeasureText(text, size), y, size, color);
}

static bool blink_on(void) { return (int)(g.anim_t * 2) % 2 == 0; }

//------------------------------------------------------------------------------
// Normal layout
//------------------------------------------------------------------------------

static void draw_title_normal(void)
{
    // The sky at 1:1, so the top of it (with the moon) fills the screen.
    draw_background(g.anim_t);
    gfx_rect((Rectangle){ 0, 0, SCREEN_W, SCREEN_H }, (Color){ 0, 0, 0, 90 });

    // The witch, silhouetted against the moon.
    draw_sprite(spr_witch, (Vector2){ 372, 118 + sinf(g.anim_t * 3) * 5 }, 5, false, WHITE, 0, 1, 1);

    const float cx = 170;
    ui_text_center("WITCH", cx, 24, 40, COL_PURPLE);
    ui_text_center("SHOOTER", cx, 68, 40, COL_YELLOW);

    const float lx = 146, rx = 156;
    const char *keys[4] = { "D-PAD / STICK", "CROSS / SQUARE", "START", "SELECT" };
    const char *acts[4] = { "move", "shoot (hold)", "start", "rotate screen" };
    for (int i = 0; i < 4; i++) {
        ui_text_right(keys[i], lx, 124 + 15 * (float)i, 10, COL_YELLOW);
        ui_text(acts[i], rx, 124 + 15 * (float)i, 10, COL_WHITE);
    }
    ui_text_center("One hit and you're hexed.", cx, 192, 10, with_alpha(COL_PINK, 0.9f));
    if (blink_on()) ui_text_center("PRESS START", cx, 226, 20, COL_YELLOW);
}

static void draw_boss_bar(float x, float y, float w, float h)
{
    const Boss *b = &g.boss;
    float frac = (float)b->hp / (float)b->max_hp;
    if (b->state == BOSS_ENTER) frac *= ease_out(b->timer / 3);
    gfx_rect((Rectangle){ x - 1, y - 1, w + 2, h + 2 }, (Color){ 0, 0, 0, 200 });
    gfx_rect((Rectangle){ x, y, w * frac, h }, b->phase == 3 ? COL_RED : COL_PURPLE);
    for (int k = 1; k < 3; k++) gfx_rect((Rectangle){ x + w * (float)k / 3 - 1, y, 2, h }, (Color){ 0, 0, 0, 200 });
}

static void draw_panels_normal(void)
{
    gfx_rect((Rectangle){ 0, 0, NORMAL_X0, SCREEN_H }, PANEL_BG);
    gfx_rect((Rectangle){ NORMAL_X1, 0, SCREEN_W - NORMAL_X1, SCREEN_H }, PANEL_BG);
    gfx_rect((Rectangle){ NORMAL_X0 - 2, 0, 2, SCREEN_H }, PANEL_EDGE);
    gfx_rect((Rectangle){ NORMAL_X1, 0, 2, SCREEN_H }, PANEL_EDGE);

    const float rx = NORMAL_X1 + 14;
    const float rcx = (NORMAL_X1 + SCREEN_W) / 2;
    const BossState bs = g.boss.state;
    const bool boss_bar = bs == BOSS_ENTER || bs == BOSS_FIGHT || bs == BOSS_TRANSITION || bs == BOSS_DYING;
    if (boss_bar) draw_boss_bar(rx, 28, SCREEN_W - 14 - rx, 10);

    // Left panel: score, best and wave.
    const float lx = 14;
    ui_text("SCORE", lx, 14, 10, DIM);
    ui_text(TextFormat("%07d", g.score), lx, 26, 20, COL_WHITE);
    ui_text("HI", lx, 58, 10, DIM);
    ui_text(TextFormat("%07d", g.hi_score > g.score ? g.hi_score : g.score), lx, 70, 20, COL_YELLOW);
    if (g.wave <= 6) {
        ui_text(TextFormat("WAVE %d/6", g.wave), lx, 108, 20, COL_WHITE);
        ui_text(WAVE_NAMES[g.wave], lx, 132, 10, DIM);
    } else {
        ui_text("BOSS", lx, 108, 20, COL_RED);
        ui_text("MALGRAVE", lx, 132, 10, DIM);
    }

    // Right panel: boss name, title and controls.
    if (boss_bar) ui_text("MALGRAVE", rx, 14, 10, with_alpha(COL_WHITE, 0.8f));
    ui_text_center("WITCH", rcx, 142, 20, COL_PURPLE);
    ui_text_center("SHOOTER", rcx, 164, 20, COL_YELLOW);
    ui_text_center("CROSS  shoot", rcx, 226, 10, DIM);
    ui_text_center("SELECT  rotate", rcx, 242, 10, DIM);
}

static void draw_banner_normal(void)
{
    if (g.wave_t >= 0 || !g.alive) return;
    const float cx = (NORMAL_X0 + NORMAL_X1) / 2;
    if (g.wave <= 6) {
        const float el = 2.2f + g.wave_t;
        const float a = minf(1, el * 3) * minf(1, -g.wave_t * 3);
        ui_text_center(TextFormat("WAVE %d", g.wave), cx, 104, 20, with_alpha(COL_YELLOW, a));
        ui_text_center(WAVE_NAMES[g.wave], cx, 130, 10, with_alpha(COL_WHITE, a));
    } else {
        const float a = (int)(g.wave_t * 6) % 2 == 0 ? 1.0f : 0.35f;
        gfx_rect((Rectangle){ NORMAL_X0, 98, NORMAL_X1 - NORMAL_X0, 50 }, with_alpha((Color){ 120, 0, 20, 255 }, 0.45f));
        ui_text_center("WARNING!", cx, 104, 20, with_alpha(COL_RED, a));
        ui_text_center(WAVE_NAMES[7], cx, 130, 10, COL_WHITE);
    }
}

static void draw_end_card_normal(bool victory)
{
    const float a = minf(1, g.end_timer * 2);
    const float cx = SCREEN_W / 2.0f;
    gfx_rect((Rectangle){ 0, 0, SCREEN_W, SCREEN_H }, with_alpha((Color){ 0, 0, 0, 255 }, 0.55f * a));
    gfx_panel((Rectangle){ 90, 34, 300, 204 }, 0.08f, 8, 2, with_alpha((Color){ 28, 14, 44, 255 }, 0.95f * a),
              with_alpha(victory ? COL_YELLOW : COL_PINK, a));

    if (victory) {
        ui_text_center("VICTORY!", cx, 48, 30, with_alpha(COL_YELLOW, a));
        ui_text_center("The Hex Lord is vanquished.", cx, 86, 10, with_alpha(COL_WHITE, a));
    } else {
        ui_text_center("YOU WERE HEXED", cx, 52, 20, with_alpha(COL_PINK, a));
        const char *reached = g.wave <= 6 ? TextFormat("Fell on wave %d: %s", g.wave, WAVE_NAMES[g.wave]) : "Fell to Malgrave, the Hex Lord";
        ui_text_center(reached, cx, 86, 10, with_alpha(COL_WHITE, a));
    }
    ui_text_center(TextFormat("SCORE  %d", g.score), cx, 108, 20, with_alpha(COL_WHITE, a));
    ui_text_center(TextFormat("BEST   %d", g.hi_score), cx, 136, 10, with_alpha(COL_YELLOW, a));
    if (g.new_hi) ui_text_center("NEW HIGH SCORE!", cx, 154, 10, with_alpha(COL_CYAN, a));
    ui_text_center(TextFormat("Enemies defeated: %d", g.kills), cx, 174, 10, with_alpha(COL_WHITE, a * 0.8f));
    if (g.end_timer > 1.0f && blink_on()) ui_text_center("PRESS START TO RESTART", cx, 206, 10, COL_YELLOW);
}

static void draw_normal(Vector2 shake)
{
    if (g.state == STATE_TITLE) {
        draw_title_normal();
        return;
    }
    begin_playfield(shake);
    draw_background(g.anim_t);
    draw_entities();
    end_playfield();
    if (g.flash_white > 0) {
        gfx_rect((Rectangle){ NORMAL_X0, 0, NORMAL_X1 - NORMAL_X0, SCREEN_H }, with_alpha(COL_WHITE, g.flash_white * 0.6f));
    }
    draw_panels_normal();
    if (g.state == STATE_PLAYING) draw_banner_normal();
    if (g.state == STATE_DEAD) draw_end_card_normal(false);
    if (g.state == STATE_VICTORY) draw_end_card_normal(true);
}

//------------------------------------------------------------------------------
// Vertical layouts: the original 480x720 layout, rotated and scaled
//------------------------------------------------------------------------------

static void draw_vertical(Vector2 shake)
{
    begin_playfield(shake);
    draw_background(g.anim_t);
    if (g.state != STATE_TITLE) draw_entities();
    end_playfield();

    begin_playfield((Vector2){ 0, 0 });
    if (g.state == STATE_TITLE) draw_title("D-PAD  -  move", "CROSS  -  shoot", "PRESS START");
    if (g.flash_white > 0) gfx_rect((Rectangle){ 0, 0, W, H }, with_alpha(COL_WHITE, g.flash_white * 0.6f));
    if (g.state != STATE_TITLE) draw_hud(18);
    if (g.state == STATE_PLAYING) draw_banner();
    if (g.state == STATE_DEAD) draw_end_card(false, "Press START to restart");
    if (g.state == STATE_VICTORY) draw_end_card(true, "Press START to restart");

    // Bands beyond both ends of the playfield, which also hide anything drawn
    // past its edges.
    const float band = TATE_BAND / TATE_SCALE + 2;
    gfx_rect((Rectangle){ -2, -band, W + 4, band }, PANEL_BG);
    gfx_rect((Rectangle){ -2, H, W + 4, band }, PANEL_BG);
    gfx_rect((Rectangle){ -2, -4, W + 4, 4 }, PANEL_EDGE);
    gfx_rect((Rectangle){ -2, H, W + 4, 4 }, PANEL_EDGE);
    text_center("SELECT  -  rotate screen", H + 22, 18, DIM);
    end_playfield();
}

//------------------------------------------------------------------------------
// Main
//------------------------------------------------------------------------------

// Turns physical D-pad directions into playfield directions for the layout.
static void set_directions(bool l, bool r, bool u, bool d)
{
    switch (layout) {
    case LAYOUT_DPAD_BOTTOM:
        input.left = u; input.right = d; input.up = r; input.down = l;
        break;
    case LAYOUT_DPAD_TOP:
        input.left = d; input.right = u; input.up = l; input.down = r;
        break;
    default:
        input.left = l; input.right = r; input.up = u; input.down = d;
        break;
    }
}

static void read_input(bool *start_pressed, bool *select_pressed)
{
    bool l = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT);
    bool r = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
    bool u = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP);
    bool d = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN);
    const float ax = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
    const float ay = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
    if (ax < -STICK_THRESHOLD) l = true;
    if (ax > STICK_THRESHOLD) r = true;
    if (ay < -STICK_THRESHOLD) u = true;
    if (ay > STICK_THRESHOLD) d = true;
    set_directions(l, r, u, d);

    input.fire = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN) || IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT);

    *start_pressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT) || IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    *select_pressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
}

static void draw_frame(void)
{
    BeginDrawing();
    ClearBackground(BLACK);
    const Vector2 shake = { sinf(g.anim_t * 83) * g.shake * 0.5f, cosf(g.anim_t * 71) * g.shake * 0.5f };
    if (layout == LAYOUT_NORMAL) draw_normal(shake);
    else draw_vertical(shake);
    gfx_flush();
    EndDrawing(); // waits for vblank
}

static void draw_loading(void)
{
    BeginDrawing();
    ClearBackground(BLACK);
    draw_sprite(spr_witch, (Vector2){ SCREEN_W / 2.0f, 112 }, 4, false, WHITE, 0, 1, 1);
    ui_text_center("CONJURING THE MUSIC...", SCREEN_W / 2.0f, 160, 10, DIM);
    gfx_flush();
    EndDrawing();
}

int main(void)
{
    scePowerSetClockFrequency(333, 333, 166);
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(SCREEN_W, SCREEN_H, "Witch Shooter");

    gfx_init();
    load_sprites();
    draw_loading(); // stays on screen while the audio is synthesized
    audio_init();

    g.state = STATE_TITLE;
    g.fx_rng = (Rng){ 777 };

    unsigned int last_vcount = sceDisplayGetVcount();
    while (!WindowShouldClose()) {
        // One fixed step per vblank since the last frame (a few if a frame
        // ran long, capped at 0.1 s like the desktop loop).
        const unsigned int vcount = sceDisplayGetVcount();
        int steps = (int)(vcount - last_vcount);
        last_vcount = vcount;
        if (steps < 1) steps = 1;
        if (steps > 6) steps = 6;
        const float frame_dt = (float)steps * DT;
        g.anim_t += frame_dt;

        bool start_pressed, select_pressed;
        read_input(&start_pressed, &select_pressed);
        if (select_pressed) layout = (Layout)((layout + 1) % LAYOUT_COUNT);
        game_frame_flow(frame_dt, start_pressed);
        for (int i = 0; i < steps; i++) game_tick();

        draw_frame();
    }

    audio_shutdown();
    unload_sprites();
    gfx_shutdown();
    CloseWindow(); // also exits back to the PSP menu
    return 0;
}
