// Drawing, in 480x720 playfield coordinates.
//
// Everything is drawn through the gfx_* primitives (gfx.h): the original
// raylib calls on desktop, batched vertex arrays on the PSP.
#include <math.h>

#include "game.h"
#include "gfx.h"

static uint32_t hash_u32(uint32_t x)
{
    uint32_t h = x * 2654435761u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h;
}

void draw_background(float t)
{
    gfx_gradient_v(0, 0, W, H, (Color){ 8, 6, 26, 255 }, (Color){ 34, 14, 48, 255 });

    // Stars in three parallax layers.
    static const float speeds[3] = { 12, 30, 60 };
    static const float sizes[3] = { 1, 1.5f, 2 };
    for (int i = 0; i < 110; i++) {
        const uint32_t h = hash_u32((uint32_t)i + 1);
        const int layer = (int)(h % 3);
        const float speed = speeds[layer];
        const float x = (float)(h % W);
        const float y = fmodf((float)((h >> 10) % H) + t * speed, (float)H);
        const float tw = 0.5f + 0.5f * sinf(t * 3 + (float)(h % 100));
        const float size = sizes[layer];
        gfx_disc((Vector2){ x, y }, size, with_alpha(COL_WHITE, 0.3f + 0.5f * tw * (float)(layer + 1) / 3));
    }

    // Moon.
    const Vector2 mp = { 372, 118 };
    gfx_disc(mp, 70, (Color){ 255, 240, 200, 14 });
    gfx_disc(mp, 56, (Color){ 255, 240, 200, 22 });
    gfx_disc(mp, 44, (Color){ 238, 230, 200, 255 });
    gfx_disc((Vector2){ mp.x - 14, mp.y - 10 }, 9, (Color){ 210, 200, 175, 255 });
    gfx_disc((Vector2){ mp.x + 12, mp.y + 14 }, 6, (Color){ 210, 200, 175, 255 });
    gfx_disc((Vector2){ mp.x + 16, mp.y - 16 }, 4, (Color){ 210, 200, 175, 255 });

    // Drifting cloud silhouettes.
    for (int i = 0; i < 5; i++) {
        const uint32_t h = hash_u32((uint32_t)i + 999);
        const float x = (float)(h % W);
        const float y = fmodf((float)((h >> 8) % H) + t * 22, (float)(H + 160)) - 80;
        const Color c = { 48, 24, 70, 150 };
        gfx_ellipse((int)x, (int)y, 70, 18, c);
        gfx_ellipse((int)(x + 40), (int)(y - 10), 46, 16, c);
        gfx_ellipse((int)(x - 44), (int)(y + 4), 40, 12, c);
    }

    // Enraged boss tints the sky.
    if (g.boss.state == BOSS_FIGHT && g.boss.phase == 3) {
        const float a = 0.12f + 0.08f * sinf(t * 6);
        gfx_rect((Rectangle){ 0, 0, W, H }, with_alpha((Color){ 200, 20, 40, 255 }, a));
    }
}

static void draw_enemy(const Enemy *e)
{
    Sprite spr = spr_bat;
    float scale = 3;
    float sx = 1, sy = 1;
    Vector2 off = { 0, 0 };
    Color tint = WHITE;
    float rot = 0;
    switch (e->kind) {
    case ENEMY_BAT:
        spr = spr_bat;
        sy = 1 + 0.35f * sinf(e->age * 16);
        break;
    case ENEMY_GHOST:
        spr = spr_ghost;
        tint.a = (unsigned char)(200 + 55 * sinf(e->age * 5));
        off.y = 3 * sinf(e->age * 4);
        break;
    case ENEMY_PUMPKIN:
        spr = spr_pumpkin;
        rot = 8 * sinf(e->age * 2);
        break;
    case ENEMY_EYE:
        spr = spr_eye;
        sx = 1 + 0.08f * sinf(e->age * 6);
        break;
    case ENEMY_SKULL:
        spr = spr_skull;
        if (e->state == 0 && e->age > 1.0f) {
            off.x = sinf(e->age * 70) * 2.5f;
            tint = (int)(e->age * 14) % 2 == 0 ? (Color){ 255, 140, 140, 255 } : WHITE;
            // Telegraph the dive with a faint line.
            if (e->age > 1.15f) gfx_line(e->pos, g.player, 1.5f, with_alpha(COL_RED, 0.25f));
        } else if (e->state == 1) {
            for (int k = 1; k <= 3; k++) {
                const float f = 0.025f * (float)k;
                const Vector2 p = { e->pos.x - e->vel.x * f, e->pos.y - e->vel.y * f };
                gfx_disc(p, 12 - (float)k * 3, with_alpha(COL_RED, 0.35f - (float)k * 0.08f));
            }
        }
        break;
    case ENEMY_LANTERN: {
        spr = spr_pumpkin;
        scale = 4.5f;
        rot = 6 * sinf(e->age * 1.5f);
        const float glow = 0.25f + 0.1f * sinf(e->age * 8);
        gfx_disc(e->pos, 56, with_alpha(COL_ORANGE, glow * 0.5f));
        gfx_disc(e->pos, 42, with_alpha(COL_YELLOW, glow * 0.5f));
        break;
    }
    }
    draw_sprite(spr, (Vector2){ e->pos.x + off.x, e->pos.y + off.y }, scale, e->flash > 0, tint, rot, sx, sy);
}

static void draw_boss(void)
{
    const Boss *b = &g.boss;
    if (b->state == BOSS_INACTIVE || b->state == BOSS_DEAD) return;
    const float t = g.time;
    Vector2 pos = b->pos;
    if (b->state == BOSS_DYING) {
        pos.x += sinf(t * 90) * 4;
        pos.y += cosf(t * 77) * 3;
    }

    // Aura.
    const Color aura = b->phase == 3 ? COL_RED : COL_PURPLE;
    const float pulse = 0.5f + 0.5f * sinf(t * 4);
    gfx_disc(pos, 92 + pulse * 8, with_alpha(aura, 0.10f));
    gfx_disc(pos, 74 + pulse * 5, with_alpha(aura, 0.14f));

    // Orbiting hex orbs.
    for (int k = 0; k < 4; k++) {
        const float a = t * (b->phase == 3 ? 3.0f : 1.6f) + (float)k * TAU / 4;
        const Vector2 op = { pos.x + cosf(a) * 86, pos.y + (sinf(a) * 30 + 10) };
        gfx_disc(op, 9, with_alpha(aura, 0.4f));
        gfx_disc(op, 5, COL_WHITE);
    }

    Color tint = WHITE;
    if (b->state == BOSS_DYING) tint = (int)(t * 20) % 2 == 0 ? (Color){ 255, 180, 120, 255 } : WHITE;
    draw_sprite(spr_boss, (Vector2){ pos.x, pos.y + sinf(t * 2) * 3 }, 4, b->flash > 0, tint, 0, 1, 1);
}

static void draw_bullets(void)
{
    for (int i = 0; i < g.bullet_count; i++) {
        const Bullet *b = &g.bullets[i];
        gfx_disc(b->pos, b->radius * 1.6f, with_alpha(b->color, 0.25f));
        gfx_disc(b->pos, b->radius, b->color);
        gfx_disc(b->pos, b->radius * 0.5f, COL_WHITE);
    }
}

static void draw_player(void)
{
    if (!g.alive) return;
    const float bob = sinf(g.time * 6) * 1.5f;
    draw_sprite(spr_witch, (Vector2){ g.player.x, g.player.y + bob }, 3, false, WHITE, 0, 1, 1);
    // Visible hitbox.
    gfx_disc(g.player, PLAYER_R + 2, with_alpha(COL_PINK, 0.8f));
    gfx_disc(g.player, PLAYER_R, COL_WHITE);
}

static void draw_particles(void)
{
    for (int i = 0; i < g.particle_count; i++) {
        const Particle *p = &g.particles[i];
        const float k = p->life / p->max_life;
        if (p->ring) {
            const float r = p->size * (1.6f - k);
            gfx_circle_lines(p->pos, r, with_alpha(p->color, k));
            gfx_circle_lines(p->pos, r + 1, with_alpha(p->color, k * 0.6f));
        } else {
            gfx_disc(p->pos, p->size * (0.4f + 0.6f * k), with_alpha(p->color, k));
        }
    }
}

void draw_entities(void)
{
    for (int i = 0; i < g.enemy_count; i++) draw_enemy(&g.enemies[i]);
    draw_boss();
    for (int i = 0; i < g.shot_count; i++) draw_sprite(spr_bolt, g.shots[i].pos, 3, false, WHITE, 0, 1, 1);
    draw_player();
    draw_bullets();
    draw_particles();
}

void text_center(const char *text, float y, int size, Color color)
{
    const int w = MeasureText(text, size);
    const int x = (W - w) / 2;
    gfx_text(text, x + 2, (int)y + 2, size, (Color){ 0, 0, 0, color.a });
    gfx_text(text, x, (int)y, size, color);
}

void draw_hud(int boss_label_size)
{
    gfx_text(TextFormat("SCORE %07d", g.score), 12, 10, 20, COL_WHITE);
    const char *hi = TextFormat("HI %07d", g.hi_score > g.score ? g.hi_score : g.score);
    gfx_text(hi, W - 12 - MeasureText(hi, 20), 10, 20, COL_YELLOW);
    const char *label = g.wave <= 6 ? TextFormat("WAVE %d/6", g.wave) : "BOSS";
    gfx_text(label, 12, H - 26, 18, with_alpha(COL_WHITE, 0.7f));

    const Boss *b = &g.boss;
    if (b->state == BOSS_ENTER || b->state == BOSS_FIGHT || b->state == BOSS_TRANSITION || b->state == BOSS_DYING) {
        const float x = 40, y = 42, w = W - 80, h = 12;
        float frac = (float)b->hp / (float)b->max_hp;
        if (b->state == BOSS_ENTER) frac *= ease_out(b->timer / 3);
        gfx_rect((Rectangle){ x - 2, y - 2, w + 4, h + 4 }, (Color){ 0, 0, 0, 180 });
        gfx_rect((Rectangle){ x, y, w * frac, h }, b->phase == 3 ? COL_RED : COL_PURPLE);
        for (int k = 1; k < 3; k++) gfx_rect((Rectangle){ x + w * (float)k / 3 - 1, y, 2, h }, (Color){ 0, 0, 0, 200 });
        gfx_text("MALGRAVE", (int)x, (int)(y + h + 4), boss_label_size, with_alpha(COL_WHITE, 0.8f));
    }
}

void draw_banner(void)
{
    if (g.wave_t >= 0 || !g.alive) return;
    if (g.wave <= 6) {
        const float total = 2.2f;
        const float el = total + g.wave_t;
        const float a = minf(1, el * 3) * minf(1, -g.wave_t * 3);
        text_center(TextFormat("WAVE %d", g.wave), 280, 48, with_alpha(COL_YELLOW, a));
        text_center(WAVE_NAMES[g.wave], 338, 22, with_alpha(COL_WHITE, a));
    } else {
        const float a = (int)(g.wave_t * 6) % 2 == 0 ? 1.0f : 0.35f;
        gfx_rect((Rectangle){ 0, 270, W, 110 }, with_alpha((Color){ 120, 0, 20, 255 }, 0.45f));
        text_center("WARNING!", 285, 52, with_alpha(COL_RED, a));
        text_center(WAVE_NAMES[7], 345, 22, COL_WHITE);
    }
}

void draw_title(const char *move_hint, const char *shoot_hint, const char *start_hint)
{
    gfx_rect((Rectangle){ 0, 0, W, H }, (Color){ 0, 0, 0, 90 });
    text_center("WITCH", 150, 72, COL_PURPLE);
    text_center("SHOOTER", 222, 72, COL_YELLOW);
    draw_sprite(spr_witch, (Vector2){ 240, 380 + sinf(g.anim_t * 3) * 8 }, 6, false, WHITE, 0, 1, 1);
    text_center(move_hint, 480, 20, COL_WHITE);
    text_center(shoot_hint, 508, 20, COL_WHITE);
    text_center("One hit and you're hexed.", 548, 18, with_alpha(COL_PINK, 0.9f));
    if ((int)(g.anim_t * 2) % 2 == 0) text_center(start_hint, 610, 26, COL_YELLOW);
}

void draw_end_card(bool victory, const char *restart_hint)
{
    const float a = minf(1, g.end_timer * 2);
    gfx_rect((Rectangle){ 0, 0, W, H }, with_alpha((Color){ 0, 0, 0, 255 }, 0.55f * a));
    const Rectangle panel = { 50, 190, W - 100, 330 };
    gfx_panel(panel, 0.08f, 8, 3, with_alpha((Color){ 28, 14, 44, 255 }, 0.95f * a), with_alpha(victory ? COL_YELLOW : COL_PINK, a));

    if (victory) {
        text_center("VICTORY!", 215, 50, with_alpha(COL_YELLOW, a));
        text_center("The Hex Lord is vanquished.", 272, 18, with_alpha(COL_WHITE, a));
    } else {
        text_center("YOU WERE HEXED", 215, 38, with_alpha(COL_PINK, a));
        const char *reached = g.wave <= 6 ? TextFormat("Fell on wave %d: %s", g.wave, WAVE_NAMES[g.wave]) : "Fell to Malgrave, the Hex Lord";
        text_center(reached, 268, 18, with_alpha(COL_WHITE, a));
    }
    text_center(TextFormat("SCORE  %d", g.score), 320, 32, with_alpha(COL_WHITE, a));
    text_center(TextFormat("BEST   %d", g.hi_score), 362, 22, with_alpha(COL_YELLOW, a));
    if (g.new_hi) text_center("NEW HIGH SCORE!", 394, 18, with_alpha(COL_CYAN, a));
    text_center(TextFormat("Enemies defeated: %d", g.kills), 422, 18, with_alpha(COL_WHITE, a * 0.8f));
    if (g.end_timer > 1.0f && (int)(g.anim_t * 2) % 2 == 0) {
        text_center(restart_hint, 470, 20, COL_YELLOW);
    }
}
