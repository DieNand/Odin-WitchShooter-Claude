// Simulation: wave scripting, enemies, boss, bullets, player.
//
// Everything here is deterministic. Float math is single precision and keeps
// the original evaluation order; random-looking effects come from a seeded
// LCG whose draws are made in a fixed order.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "audio.h"

Game g;
PlayerInput input;
bool autotest;

const char *const WAVE_NAMES[8] = {
    "", "BAT SWARM", "PHANTOM SERPENTS", "PUMPKIN BASTION", "THE WATCHING RING",
    "SKULL RAIN", "WITCHFIRE CAROUSEL", "MALGRAVE, THE HEX LORD",
};
const char *const STATE_NAMES[4] = { "Title", "Playing", "Dead", "Victory" };
const char *const BOSS_STATE_NAMES[6] = { "Inactive", "Enter", "Fight", "Transition", "Dying", "Dead" };

//------------------------------------------------------------------------------
// Small math helpers
//------------------------------------------------------------------------------

float smoothstep(float a, float b, float x)
{
    const float k = clampf((x - a) / (b - a), 0, 1);
    return k * k * (3 - 2 * k);
}

float ease_out(float x)
{
    const float k = clampf(x, 0, 1);
    return 1 - (1 - k) * (1 - k) * (1 - k);
}

Vector2 lerp_v(Vector2 a, Vector2 b, float k) { return (Vector2){ a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k }; }
float lerp_f(float a, float b, float k) { return a + (b - a) * k; }
float vlen(Vector2 v) { return sqrtf(v.x * v.x + v.y * v.y); }
Vector2 dir_of(float a) { return (Vector2){ cosf(a), sinf(a) }; }

float angle_to(Vector2 from, Vector2 to)
{
    // Evaluated in double and rounded, like the original's f32 atan2.
    return (float)atan2((double)(to.y - from.y), (double)(to.x - from.x));
}

Color with_alpha(Color c, float a)
{
    c.a = (unsigned char)(clampf(a, 0, 1) * 255);
    return c;
}

static Vector2 v2(float x, float y) { return (Vector2){ x, y }; }
static Vector2 v2_sub(Vector2 a, Vector2 b) { return (Vector2){ a.x - b.x, a.y - b.y }; }

//------------------------------------------------------------------------------
// Entity lists
//------------------------------------------------------------------------------

static void push_shot(Vector2 pos)
{
    if (g.shot_count < MAX_SHOTS) g.shots[g.shot_count++] = (Shot){ pos };
}

static void push_enemy(const Enemy *e)
{
    if (g.enemy_count < MAX_ENEMIES) g.enemies[g.enemy_count++] = *e;
}

static void push_particle(Particle p)
{
    if (g.particle_count < MAX_PARTICLES) g.particles[g.particle_count++] = p;
}

static void add_spawn(float t, const Enemy *e)
{
    if (g.spawn_count < MAX_SPAWNS) {
        g.spawns[g.spawn_count].t = t;
        g.spawns[g.spawn_count].e = *e;
        g.spawn_count++;
    }
}

//------------------------------------------------------------------------------
// Wave scripting
//------------------------------------------------------------------------------

static Enemy new_enemy(EnemyKind kind, MoveKind move, Vector2 origin)
{
    Enemy e;
    memset(&e, 0, sizeof(e));
    e.kind = kind;
    e.move = move;
    e.origin = origin;
    e.pos = origin;
    switch (kind) {
    case ENEMY_BAT:     e.hp = 1;  e.radius = 16; e.score = 100;  break;
    case ENEMY_GHOST:   e.hp = 2;  e.radius = 18; e.score = 150;  break;
    case ENEMY_PUMPKIN: e.hp = 8;  e.radius = 22; e.score = 400;  break;
    case ENEMY_EYE:     e.hp = 3;  e.radius = 18; e.score = 200;  break;
    case ENEMY_SKULL:   e.hp = 3;  e.radius = 18; e.score = 250;  break;
    case ENEMY_LANTERN: e.hp = 30; e.radius = 30; e.score = 1500; break;
    }
    return e;
}

static void set_p(Enemy *e, float p0, float p1, float p2, float p3, float p4, float p5, float p6, float p7)
{
    e->p[0] = p0; e->p[1] = p1; e->p[2] = p2; e->p[3] = p3;
    e->p[4] = p4; e->p[5] = p5; e->p[6] = p6; e->p[7] = p7;
}

static void set_fire(Enemy *e, FireKind f, int n, float delay, float interval, float speed, Color color, float spread, float spin)
{
    e->fire = f;
    e->fire_n = n;
    e->fire_delay = delay;
    e->fire_interval = interval;
    e->fire_speed = speed;
    e->bullet_color = color;
    e->fire_spread = spread;
    e->fire_spin = spin;
}

// Pumpkin lantern carried by a ring of orbiting bats (wave 6).
static void carousel(float t0, float cx, float swing, float cy, float spin, bool ring_fire)
{
    Enemy l = new_enemy(ENEMY_LANTERN, MOVE_ORBIT, v2(cx, -90));
    set_p(&l, cx, swing, cy, 0, 0, 0, 16, 0);
    if (ring_fire) {
        set_fire(&l, FIRE_RING, 14, 3.2f, 1.0f, 115, COL_YELLOW, 0, 0);
    } else {
        set_fire(&l, FIRE_SPIRAL, 2, 3.2f, 0.11f, 125, COL_PINK, 0, spin);
    }
    add_spawn(t0, &l);
    for (int k = 0; k < 8; k++) {
        Enemy b = new_enemy(ENEMY_BAT, MOVE_ORBIT, v2(cx, -90));
        b.hp = 2;
        set_p(&b, cx, swing, cy, (float)k * TAU / 8, spin > 0 ? 1.5f : -1.5f, 78, 16, 0);
        add_spawn(t0, &b);
    }
}

static void build_wave(int n)
{
    switch (n) {
    case 1:
        // Three gentle rows of bats drifting straight down. No bullets.
        for (int row = 0; row < 3; row++) {
            const int cnt = row % 2 == 0 ? 6 : 5;
            const float x0 = row % 2 == 0 ? 60.0f : 96.0f;
            for (int i = 0; i < cnt; i++) {
                Enemy e = new_enemy(ENEMY_BAT, MOVE_LINEAR, v2(x0 + (float)i * 72, -30));
                e.vel = v2(0, 85);
                e.p[0] = 10;
                e.p[1] = 3;
                add_spawn((float)row * 1.7f, &e);
            }
        }
        break;

    case 2:
        // Ghost trains snaking down, taking aimed potshots.
        for (int i = 0; i < 6; i++) {
            Enemy e = new_enemy(ENEMY_GHOST, MOVE_SNAKE, v2(150, -30));
            set_p(&e, 100, 1.6f, 0, 115, 0, 0, 0, 0);
            set_fire(&e, FIRE_AIMED, 1, 1.0f, 1.8f, 170, COL_PINK, 0, 0);
            add_spawn((float)i * 0.5f, &e);
        }
        for (int i = 0; i < 6; i++) {
            Enemy e = new_enemy(ENEMY_GHOST, MOVE_SNAKE, v2(330, -30));
            set_p(&e, -100, 1.6f, 0, 115, 0, 0, 0, 0);
            set_fire(&e, FIRE_AIMED, 1, 1.0f, 1.8f, 170, COL_PINK, 0, 0);
            add_spawn(3.5f + (float)i * 0.5f, &e);
        }
        for (int i = 0; i < 8; i++) {
            const bool left = i % 2 == 0;
            Enemy e = new_enemy(ENEMY_GHOST, MOVE_SNAKE, v2(left ? 110.0f : 370.0f, -30));
            set_p(&e, left ? 70.0f : -70.0f, 2.2f, 0, 135, 0, 0, 0, 0);
            set_fire(&e, FIRE_AIMED, 1, 0.8f, 1.5f, 180, COL_PINK, 0, 0);
            add_spawn(7.5f + (float)i * 0.4f, &e);
        }
        break;

    case 3: {
        // Pumpkins drop into a V formation and pulse rings of fire while bats cross.
        const Vector2 targets[5] = { { 240, 170 }, { 140, 130 }, { 340, 130 }, { 60, 90 }, { 420, 90 } };
        for (int i = 0; i < 5; i++) {
            const Vector2 tp = targets[i];
            Enemy e = new_enemy(ENEMY_PUMPKIN, MOVE_DROP_HOLD, v2(tp.x, -40));
            e.p[0] = tp.x;
            e.p[1] = tp.y;
            e.p[2] = 12;
            set_fire(&e, FIRE_RING, 10, 2.0f, 2.2f, 105, COL_ORANGE, 0, 0);
            add_spawn((float)i * 0.4f, &e);
        }
        for (int i = 0; i < 5; i++) {
            Enemy e = new_enemy(ENEMY_BAT, MOVE_LINEAR, v2(-20, 40));
            e.vel = v2(160, 70);
            add_spawn(4.5f + (float)i * 0.3f, &e);
        }
        for (int i = 0; i < 5; i++) {
            Enemy e = new_enemy(ENEMY_BAT, MOVE_LINEAR, v2(W + 20, 40));
            e.vel = v2(-160, 70);
            add_spawn(7.5f + (float)i * 0.3f, &e);
        }
        break;
    }

    case 4:
        // Two trains of eyes circling on counter-rotating ellipses.
        for (int i = 0; i < 9; i++) {
            Enemy e = new_enemy(ENEMY_EYE, MOVE_ELLIPSE, v2(240, -200));
            set_p(&e, 240, 230, -PI / 2, 1.1f, 170, 100, 11, 0);
            set_fire(&e, FIRE_AIMED, 1, 2.5f, 3.0f, 185, COL_CYAN, 0, 0);
            add_spawn((float)i * 0.32f, &e);
        }
        for (int i = 0; i < 9; i++) {
            Enemy e = new_enemy(ENEMY_EYE, MOVE_ELLIPSE, v2(240, -200));
            set_p(&e, 240, 270, -PI / 2, -1.15f, 150, 120, 9, 0);
            set_fire(&e, FIRE_FAN_DOWN, 3, 2.0f, 3.2f, 150, COL_GREEN, 0.3f, 0);
            add_spawn(6 + (float)i * 0.32f, &e);
        }
        break;

    case 5: {
        // Skulls take position, shiver, then dive-bomb where you are.
        const float xs[12] = { 80, 400, 160, 320, 240, 60, 420, 200, 280, 240, 120, 360 };
        for (int i = 0; i < 12; i++) {
            const float x = xs[i];
            Enemy e = new_enemy(ENEMY_SKULL, MOVE_DIVE, v2(x, -30));
            e.p[0] = x;
            e.p[1] = 90 + (float)(i % 3) * 35;
            e.p[2] = 1.7f;
            e.p[3] = 430;
            e.bullet_color = COL_RED;
            add_spawn((float)i * 0.85f, &e);
        }
        const struct {
            float t;
            Vector2 pos;
            float vx;
        } flank[4] = {
            { 3, { -30, 70 }, 95 },
            { 7.5f, { W + 30, 120 }, -95 },
            { 11, { -30, 160 }, 110 },
            { 11, { W + 30, 60 }, -110 },
        };
        for (int i = 0; i < 4; i++) {
            Enemy e = new_enemy(ENEMY_GHOST, MOVE_LINEAR, flank[i].pos);
            e.vel = v2(flank[i].vx, 0);
            set_fire(&e, FIRE_FAN_DOWN, 3, 0.8f, 1.3f, 150, COL_PURPLE, 0.35f, 0);
            add_spawn(flank[i].t, &e);
        }
        break;
    }

    case 6:
        carousel(0, 240, 110, 190, 2.3f, false);
        carousel(8, 240, -110, 150, -2.3f, true);
        break;

    default:
        break;
    }
}

static void start_wave(int n)
{
    if (autotest) printf("t=%.2f start wave %d score=%d\n", (double)g.time, n, g.score);
    g.wave = n;
    g.spawn_count = 0;
    g.spawn_idx = 0;
    g.wave_t = -2.2f; // banner time before the first spawn
    if (n <= 6) {
        build_wave(n);
    } else {
        g.wave_t = -3.0f;
        memset(&g.boss, 0, sizeof(g.boss));
        g.boss.state = BOSS_INACTIVE;
        g.boss.hp = 720;
        g.boss.max_hp = 720;
        g.boss.pos = v2(240, -160);
        g.boss_started = false;
        audio_play(SFX_WARNING);
    }
}

void reset_game(void)
{
    g.shot_count = 0;
    g.bullet_count = 0;
    g.enemy_count = 0;
    g.particle_count = 0;
    g.player = v2(240, 620);
    g.alive = true;
    g.fire_cd = 0;
    g.death_timer = 0;
    g.victory_timer = 0;
    g.score = 0;
    g.kills = 0;
    g.time = 0;
    g.shake = 0;
    g.flash_white = 0;
    g.end_timer = 0;
    g.ticks = 0;
    g.new_hi = false;
    g.fx_rng = (Rng){ 777 };
    memset(&g.boss, 0, sizeof(g.boss));
    g.boss_started = false;
    start_wave(1);
    audio_restart_music();
    audio_set_music_volume(0.55f);
    g.state = STATE_PLAYING;
}

//------------------------------------------------------------------------------
// Bullets & effects
//------------------------------------------------------------------------------

static void spawn_bullet(Vector2 pos, float ang, float speed, Color color, float radius, float curve, float accel)
{
    if (g.bullet_count >= MAX_BULLETS) return;
    const Vector2 d = dir_of(ang);
    Bullet *b = &g.bullets[g.bullet_count++];
    memset(b, 0, sizeof(*b));
    b->pos = pos;
    b->vel = v2(d.x * speed, d.y * speed);
    b->radius = radius;
    b->color = color;
    b->curve = curve;
    b->accel = accel;
}

static void fan(Vector2 pos, float base, int n, float spread, float speed, Color color, float radius)
{
    for (int k = 0; k < n; k++) {
        spawn_bullet(pos, base + ((float)k - (float)(n - 1) / 2) * spread, speed, color, radius, 0, 0);
    }
}

static void ring(Vector2 pos, int n, float offset, float speed, Color color, float radius, float curve, float accel)
{
    for (int k = 0; k < n; k++) {
        spawn_bullet(pos, offset + (float)k * TAU / (float)n, speed, color, radius, curve, accel);
    }
}

static float frand(void) { return rng_next(&g.fx_rng); }

static void explode(Vector2 pos, Color color, int n, float speed, float size)
{
    for (int i = 0; i < n; i++) {
        // Four draws per spark, always in this order.
        const float a = frand() * PI;
        const float s = speed * (0.3f + 0.7f * fabsf(frand()));
        const float life = 0.35f + 0.35f * fabsf(frand());
        const float sz = size * (0.6f + 0.6f * fabsf(frand()));
        const Vector2 d = dir_of(a);
        push_particle((Particle){ .pos = pos, .vel = { d.x * s, d.y * s }, .life = life, .max_life = life, .size = sz, .color = color });
    }
    push_particle((Particle){ .pos = pos, .life = 0.35f, .max_life = 0.35f, .size = speed * 0.25f, .color = color, .ring = true });
}

static void clear_bullets_to_score(void)
{
    for (int i = 0; i < g.bullet_count; i++) {
        push_particle((Particle){ .pos = g.bullets[i].pos, .vel = { 0, -60 }, .life = 0.6f, .max_life = 0.6f, .size = 3, .color = COL_YELLOW });
        g.score += 10;
    }
    g.bullet_count = 0;
}

static bool on_screen(Vector2 p, float margin)
{
    return p.x > -margin && p.x < W + margin && p.y > -margin && p.y < H + margin;
}

//------------------------------------------------------------------------------
// Enemies
//------------------------------------------------------------------------------

static Vector2 orbit_center(const Enemy *e, float t)
{
    const float x = e->p[0] + e->p[1] * sinf(maxf(0, t - 3) * 0.55f);
    const float y = -90 + smoothstep(0, 3, t) * (e->p[2] + 90) - smoothstep(e->p[6], e->p[6] + 3, t) * 600;
    return v2(x, y);
}

static void enemy_fire(Enemy *e)
{
    // Enemies never fire from off-screen or from the bottom third of the screen.
    if (!on_screen(e->pos, -8) || e->pos.y > (float)(H * 0.62)) return;
    const Color col = e->bullet_color;
    switch (e->fire) {
    case FIRE_NONE:
        break;
    case FIRE_AIMED:
        fan(e->pos, angle_to(e->pos, g.player), e->fire_n, e->fire_spread, e->fire_speed, col, 6);
        break;
    case FIRE_FAN_DOWN:
        fan(e->pos, PI / 2, e->fire_n, e->fire_spread, e->fire_speed, col, 6);
        break;
    case FIRE_RING:
        ring(e->pos, e->fire_n, (float)(e->shots % 2) * PI / (float)e->fire_n, e->fire_speed, col, 6, 0, 0);
        break;
    case FIRE_SPIRAL:
        ring(e->pos, e->fire_n, e->age * e->fire_spin, e->fire_speed, col, 6, 0, 0);
        break;
    }
}

static void update_enemy(Enemy *e)
{
    e->age += DT;
    e->flash = maxf(0, e->flash - DT);
    const float t = e->age;
    switch (e->move) {
    case MOVE_LINEAR:
        e->pos = v2(e->origin.x + e->vel.x * t, e->origin.y + e->vel.y * t);
        e->pos.x += e->p[0] * sinf(t * e->p[1]);
        break;
    case MOVE_SNAKE:
        e->pos.x = e->origin.x + e->p[0] * sinf(e->p[1] * t + e->p[2]);
        e->pos.y = e->origin.y + e->p[3] * t;
        break;
    case MOVE_DROP_HOLD: {
        const Vector2 target = { e->p[0], e->p[1] };
        const float k = smoothstep(1.2f, 2.2f, t);
        const Vector2 sway = { 6 * sinf(t * 1.7f) * k, 4 * sinf(t * 2.3f) * k };
        if (t < 1.5f) {
            const Vector2 l = lerp_v(e->origin, target, ease_out(t / 1.5f));
            e->pos = v2(l.x + sway.x, l.y + sway.y);
        } else if (t < e->p[2]) {
            e->pos = v2(target.x + sway.x, target.y + sway.y);
        } else {
            const float d = t - e->p[2];
            e->pos = v2(target.x + sway.x, target.y + sway.y + -d * d * 90);
        }
        break;
    }
    case MOVE_ELLIPSE: {
        const float th = e->p[2] + e->p[3] * t;
        e->pos = v2(e->p[0] + e->p[4] * cosf(th), e->p[1] + e->p[5] * sinf(th));
        e->pos.y += -320 * (1 - smoothstep(0, 2, t)) - 600 * smoothstep(e->p[6], e->p[6] + 2.5f, t);
        break;
    }
    case MOVE_DIVE:
        if (e->state == 0) {
            e->pos = lerp_v(e->origin, v2(e->p[0], e->p[1]), ease_out(t / 0.8f));
            if (t >= e->p[2]) {
                e->state = 1;
                const float a = angle_to(e->pos, g.player);
                const Vector2 d = dir_of(a);
                e->vel = v2(d.x * e->p[3], d.y * e->p[3]);
                if (on_screen(e->pos, 0)) fan(e->pos, a, 3, 0.4f, 140, e->bullet_color, 6);
            }
        } else {
            e->pos.x += e->vel.x * DT;
            e->pos.y += e->vel.y * DT;
        }
        break;
    case MOVE_ORBIT: {
        const Vector2 c = orbit_center(e, t);
        float r = e->p[5];
        if (r > 0) r += 18 * sinf(t * 1.6f);
        const float ang = e->p[3] + e->p[4] * t;
        e->pos = v2(c.x + cosf(ang) * r, c.y + sinf(ang) * r);
        break;
    }
    }

    if (e->fire != FIRE_NONE) {
        for (;;) {
            const float next = e->fire_delay + (float)e->shots * e->fire_interval;
            if (e->age < next) break;
            e->shots += 1;
            enemy_fire(e);
        }
    }

    // Leave the play field.
    if (e->age > 2.5f && !on_screen(e->pos, 110)) e->dead = true;
}

static void damage_enemy(Enemy *e)
{
    e->hp -= 1;
    e->flash = 0.06f;
    if (e->hp <= 0) {
        e->dead = true;
        g.score += e->score;
        g.kills += 1;
        Color col = COL_PURPLE;
        switch (e->kind) {
        case ENEMY_BAT:     col = COL_PURPLE; break;
        case ENEMY_GHOST:   col = COL_WHITE; break;
        case ENEMY_PUMPKIN:
        case ENEMY_LANTERN: col = COL_ORANGE; break;
        case ENEMY_EYE:     col = COL_CYAN; break;
        case ENEMY_SKULL:   col = COL_RED; break;
        }
        const bool big = e->kind == ENEMY_LANTERN || e->kind == ENEMY_PUMPKIN;
        explode(e->pos, col, big ? 30 : 16, big ? 260.0f : 180.0f, big ? 5.0f : 4.0f);
        if (big) g.shake = maxf(g.shake, 6);
        audio_play(SFX_EXPLODE);
    } else {
        audio_play(SFX_HIT);
    }
}

//------------------------------------------------------------------------------
// Boss
//------------------------------------------------------------------------------

// Returns true when a periodic event with the given interval/offset happens
// between prev and cur; *index receives the event number.
static bool tick(float prev, float cur, float interval, float offset, int *index)
{
    *index = 0;
    if (cur < offset) return false;
    const int b = (int)floorf((cur - offset) / interval);
    const int a = prev < offset ? -1 : (int)floorf((prev - offset) / interval);
    *index = b;
    return b > a;
}

static Vector2 boss_mouth(void) { return v2(g.boss.pos.x, g.boss.pos.y + 36); }

// Per-tick easing factors, 1 - e^(-DT*rate), evaluated in double and rounded
// the way the original's optimized build folds them.
static float ease_rate(float rate) { return 1.0f - (float)exp((double)(-DT * rate)); }

static void boss_pattern(Boss *b)
{
    const float t = b->t, pt = b->prev_t;
    Vector2 target = { 0, 0 };
    int i;
    switch (b->phase) {
    case 1:
        // Sweeping side to side: rotating rings and aimed fans.
        target = v2(240 + 130 * sinf(t * 0.7f), 140 + 16 * sinf(t * 1.3f));
        if (tick(pt, t, 0.85f, 0.3f, &i)) {
            ring(boss_mouth(), 18, (float)i * 0.17f, 130, COL_PURPLE, 7, 0, 0);
        }
        if (tick(pt, t, 1.7f, 1.0f, &i)) {
            fan(boss_mouth(), angle_to(boss_mouth(), g.player), 5, 0.2f, 215, COL_RED, 6);
        }
        break;
    case 2:
        // Centered: curving spiral galaxy plus aimed hex bolts.
        target = v2(240 + 70 * sinf(t * 0.5f), 165);
        if (tick(pt, t, 0.16f, 0.5f, &i)) {
            ring(boss_mouth(), 3, t * 1.7f, 115, COL_PINK, 6, 0.4f, 0);
            if (i % 2 == 0) ring(boss_mouth(), 3, -t * 1.7f + PI / 3, 115, COL_CYAN, 6, -0.4f, 0);
        }
        if (tick(pt, t, 2.4f, 1.5f, &i)) {
            const float a = angle_to(boss_mouth(), g.player);
            const float speeds[3] = { 190, 230, 270 };
            for (int k = 0; k < 3; k++) spawn_bullet(boss_mouth(), a, speeds[k], COL_YELLOW, 8, 0, 0);
        }
        break;
    case 3:
        // Enraged: fast weave, counter-rotating spirals, fans and accelerating rings.
        target = v2(240 + 150 * sinf(t * 1.05f), 165 + 25 * sinf(t * 2.1f));
        if (tick(pt, t, 0.18f, 0.6f, &i)) {
            ring(boss_mouth(), 3, t * 2.2f, 105, COL_RED, 6, 0, 0);
            ring(boss_mouth(), 3, -t * 2.2f + PI / 3, 105, COL_ORANGE, 6, 0, 0);
        }
        if (tick(pt, t, 2.8f, 1.2f, &i)) {
            fan(boss_mouth(), angle_to(boss_mouth(), g.player), 7, 0.16f, 175, COL_WHITE, 6);
        }
        if (tick(pt, t, 5.0f, 3.0f, &i)) {
            ring(boss_mouth(), 24, (float)i * 0.13f, 40, COL_GREEN, 6, 0, 70);
        }
        g.shake = maxf(g.shake, 1.2f);
        break;
    default:
        break;
    }
    b->pos = lerp_v(b->pos, target, ease_rate(4));
}

static void update_boss(void)
{
    Boss *b = &g.boss;
    b->flash = maxf(0, b->flash - DT);
    switch (b->state) {
    case BOSS_INACTIVE:
    case BOSS_DEAD:
        break;
    case BOSS_ENTER:
        b->timer += DT;
        b->pos = v2(240, lerp_f(-160, 150, ease_out(b->timer / 3)));
        if (b->timer >= 3.2f) {
            b->state = BOSS_FIGHT;
            b->phase = 1;
            b->t = 0;
            b->prev_t = 0;
        }
        break;
    case BOSS_FIGHT: {
        b->prev_t = b->t;
        b->t += DT;
        boss_pattern(b);
        const float frac = (float)b->hp / (float)b->max_hp;
        if ((b->phase == 1 && frac <= 0.66f) || (b->phase == 2 && frac <= 0.33f)) {
            b->state = BOSS_TRANSITION;
            b->timer = 0;
            clear_bullets_to_score();
            audio_play(SFX_PHASE);
            g.shake = 10;
            g.flash_white = 0.6f;
        }
        break;
    }
    case BOSS_TRANSITION:
        b->timer += DT;
        b->flash = (int)(b->timer * 12) % 2 == 0 ? 0.05f : 0.0f;
        b->pos = lerp_v(b->pos, v2(240, 150), ease_rate(3));
        if (b->timer >= 1.8f) {
            b->phase += 1;
            b->state = BOSS_FIGHT;
            b->t = 0;
            b->prev_t = 0;
        }
        break;
    case BOSS_DYING:
        b->timer += DT;
        b->boom_t += DT;
        g.shake = maxf(g.shake, 5);
        if (b->boom_t >= 0.12f) {
            b->boom_t = 0;
            const float ox = frand() * 60;
            const float oy = frand() * 50;
            explode(v2(b->pos.x + ox, b->pos.y + oy), b->timer < 1.5f ? COL_PURPLE : COL_ORANGE, 14, 200, 4);
            audio_play(SFX_EXPLODE);
        }
        if (b->timer >= 3) {
            b->state = BOSS_DEAD;
            explode(b->pos, COL_YELLOW, 80, 420, 6);
            explode(b->pos, COL_PURPLE, 60, 300, 5);
            audio_play(SFX_BIG);
            g.shake = 16;
            g.flash_white = 1;
            g.victory_timer = 2.5f;
        }
        break;
    }
}

static bool boss_hittable(void) { return g.boss.state == BOSS_FIGHT; }

static bool boss_body_contains(Vector2 p, float rx, float ry)
{
    const Vector2 d = v2_sub(p, g.boss.pos);
    return fabsf(d.x) < rx && fabsf(d.y) < ry;
}

static void damage_boss(void)
{
    Boss *b = &g.boss;
    b->hp -= 1;
    b->flash = 0.04f;
    g.score += 10;
    if (g.ticks % 4 == 0) audio_play(SFX_HIT);
    if (b->hp <= 0) {
        b->hp = 0;
        b->state = BOSS_DYING;
        b->timer = 0;
        clear_bullets_to_score();
        for (int i = 0; i < g.enemy_count; i++) {
            explode(g.enemies[i].pos, COL_PURPLE, 10, 150, 4);
            g.enemies[i].dead = true;
        }
        g.score += 20000;
        audio_play(SFX_BIG);
    }
}

//------------------------------------------------------------------------------
// Player
//------------------------------------------------------------------------------

static void kill_player(void)
{
    if (!g.alive || autotest) return;
    g.alive = false;
    g.death_timer = 1.8f;
    explode(g.player, COL_PINK, 40, 300, 5);
    explode(g.player, COL_YELLOW, 25, 180, 4);
    audio_play(SFX_DEATH);
    g.shake = 12;
    audio_set_music_volume(0.2f);
}

static void update_player(void)
{
    Vector2 dir = { 0, 0 };
    if (input.left) dir.x -= 1;
    if (input.right) dir.x += 1;
    if (input.up) dir.y -= 1;
    if (input.down) dir.y += 1;
    if (autotest) {
        float tx = 240;
        if (g.boss.state == BOSS_FIGHT) tx = g.boss.pos.x;
        else if (g.enemy_count > 0) tx = g.enemies[0].pos.x;
        dir = v2(clampf((tx - g.player.x) / 20, -1, 1), 0);
    }
    if (dir.x != 0 && dir.y != 0) {
        dir.x *= 0.7071f;
        dir.y *= 0.7071f;
    }
    g.player.x += dir.x * PLAYER_SPEED * DT;
    g.player.y += dir.y * PLAYER_SPEED * DT;
    g.player.x = clampf(g.player.x, 18, W - 18);
    g.player.y = clampf(g.player.y, 30, H - 24);

    g.fire_cd -= DT;
    if ((input.fire || autotest) && g.fire_cd <= 0) {
        g.fire_cd = SHOT_COOLDOWN;
        push_shot(v2(g.player.x - 9, g.player.y - 18));
        push_shot(v2(g.player.x + 9, g.player.y - 18));
        audio_play(SFX_SHOOT);
    }

    // Sparkly broom trail.
    if (g.ticks % 3 == 0) {
        const float px = 20 + frand() * 3;
        const float vx = frand() * 20;
        const Color c = frand() > 0 ? COL_YELLOW : COL_ORANGE;
        push_particle((Particle){ .pos = { g.player.x + px, g.player.y + 14 }, .vel = { vx, 70 }, .life = 0.4f, .max_life = 0.4f, .size = 2.5f, .color = c });
    }
}

//------------------------------------------------------------------------------
// Simulation step
//------------------------------------------------------------------------------

static void update_particles(void)
{
    for (int i = g.particle_count - 1; i >= 0; i--) {
        Particle *p = &g.particles[i];
        p->life -= DT;
        p->pos.x += p->vel.x * DT;
        p->pos.y += p->vel.y * DT;
        p->vel.x *= 0.96f;
        p->vel.y *= 0.96f;
        if (p->life <= 0) g.particles[i] = g.particles[--g.particle_count]; // unordered remove
    }
}

static void update_bullets(void)
{
    for (int i = g.bullet_count - 1; i >= 0; i--) {
        Bullet *b = &g.bullets[i];
        b->age += DT;
        if (b->curve != 0) {
            const float c = cosf(b->curve * DT), s = sinf(b->curve * DT);
            b->vel = v2(b->vel.x * c - b->vel.y * s, b->vel.x * s + b->vel.y * c);
        }
        if (b->accel != 0) {
            const float sp = vlen(b->vel);
            const float k = (sp + b->accel * DT) / sp;
            b->vel.x *= k;
            b->vel.y *= k;
        }
        b->pos.x += b->vel.x * DT;
        b->pos.y += b->vel.y * DT;
        if (!on_screen(b->pos, 30)) g.bullets[i] = g.bullets[--g.bullet_count]; // unordered remove
    }
}

void update_game(void)
{
    g.ticks += 1;
    g.time += DT;

    if (g.alive) {
        update_player();
    } else {
        g.death_timer -= DT;
        if (g.death_timer <= 0) {
            g.state = STATE_DEAD;
            g.end_timer = 0;
            if (g.score > g.hi_score) {
                g.hi_score = g.score;
                g.new_hi = true;
            }
        }
    }

    // Spawning.
    g.wave_t += DT;
    while (g.spawn_idx < g.spawn_count && g.wave_t >= g.spawns[g.spawn_idx].t) {
        push_enemy(&g.spawns[g.spawn_idx].e);
        g.spawn_idx += 1;
    }
    if (g.wave == 7 && !g.boss_started && g.wave_t >= 0) {
        g.boss_started = true;
        g.boss.state = BOSS_ENTER;
        g.boss.timer = 0;
    }

    // Player shots.
    for (int i = g.shot_count - 1; i >= 0; i--) {
        Shot *s = &g.shots[i];
        s->pos.y -= SHOT_SPEED * DT;
        bool hit = s->pos.y < -20;
        if (!hit) {
            for (int j = 0; j < g.enemy_count; j++) {
                Enemy *e = &g.enemies[j];
                if (e->dead || e->pos.y < -10) continue;
                if (vlen(v2_sub(e->pos, s->pos)) < e->radius + 5) {
                    damage_enemy(e);
                    hit = true;
                    break;
                }
            }
        }
        if (!hit && boss_hittable() && boss_body_contains(s->pos, 54, 50)) {
            damage_boss();
            push_particle((Particle){ .pos = s->pos, .vel = { 0, -40 }, .life = 0.15f, .max_life = 0.15f, .size = 5, .color = COL_CYAN });
            hit = true;
        }
        if (hit) g.shots[i] = g.shots[--g.shot_count]; // unordered remove
    }

    for (int i = 0; i < g.enemy_count; i++) {
        if (!g.enemies[i].dead) update_enemy(&g.enemies[i]);
    }
    update_boss();
    update_bullets();
    update_particles();

    // Collisions with the player.
    if (g.alive) {
        for (int i = 0; i < g.bullet_count; i++) {
            const Bullet *b = &g.bullets[i];
            if (vlen(v2_sub(b->pos, g.player)) < b->radius * 0.75f + PLAYER_R) {
                kill_player();
                break;
            }
        }
        for (int i = 0; i < g.enemy_count; i++) {
            const Enemy *e = &g.enemies[i];
            if (!e->dead && vlen(v2_sub(e->pos, g.player)) < e->radius * 0.65f + PLAYER_R) {
                kill_player();
                break;
            }
        }
        const BossState bs = g.boss.state;
        if ((bs == BOSS_FIGHT || bs == BOSS_TRANSITION || bs == BOSS_ENTER) && boss_body_contains(g.player, 44, 44)) {
            kill_player();
        }
    }

    // Remove dead enemies, keeping the order.
    for (int i = g.enemy_count - 1; i >= 0; i--) {
        if (g.enemies[i].dead) {
            memmove(&g.enemies[i], &g.enemies[i + 1], (size_t)(g.enemy_count - i - 1) * sizeof(Enemy));
            g.enemy_count--;
        }
    }

    // Wave progression.
    if (g.alive && g.wave >= 1 && g.wave <= 6 && g.spawn_idx >= g.spawn_count && g.enemy_count == 0) {
        start_wave(g.wave + 1);
    }

    if (g.victory_timer > 0 && g.alive) {
        g.victory_timer -= DT;
        if (g.victory_timer <= 0) {
            g.state = STATE_VICTORY;
            g.end_timer = 0;
            if (g.score > g.hi_score) {
                g.hi_score = g.score;
                g.new_hi = true;
            }
            audio_set_music_volume(0.25f);
            audio_play(SFX_WIN);
        }
    }
}

// Keeps the world gently moving behind title and end cards.
void update_ambient(void)
{
    g.ticks += 1;
    update_bullets();
    update_particles();
}

bool game_frame_flow(float frame_dt, bool start_pressed)
{
    switch (g.state) {
    case STATE_TITLE:
        if (start_pressed) {
            reset_game();
            return true;
        }
        break;
    case STATE_DEAD:
    case STATE_VICTORY:
        g.end_timer += frame_dt;
        if (g.end_timer > 1.0f && start_pressed) {
            reset_game();
            return true;
        }
        break;
    case STATE_PLAYING:
        break;
    }
    return false;
}

void game_tick(void)
{
    if (g.state == STATE_PLAYING) update_game();
    else update_ambient();
    g.shake = maxf(0, g.shake - DT * 20);
    g.flash_white = maxf(0, g.flash_white - DT * 2);
}
