// WITCH SHOOTER - shared declarations.
//
// The game lives in a fixed 480x720 logical playfield (W x H) and runs on a
// fixed 60 Hz timestep (DT). No gameplay code uses randomness, so every run
// plays out identically (enemy aimed shots still aim at wherever *you* are).
//
// File map:
//   sim.c          simulation: waves, enemies, boss, bullets, player
//   draw.c         rendering of the world, HUD and cards (480x720 layout)
//   sprites.c      pixel-art sprites built from strings at startup
//   synth.c        music and sound effects synthesized at startup
//   gfx_*.c        drawing primitives (raylib on desktop, batched on PSP)
//   audio_*.c      sound playback (raylib on desktop, own mixer on PSP)
//   main_*.c       platform entry point, input and presentation
#ifndef WS_GAME_H
#define WS_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h"
#include "util.h" // minf/maxf/clampf, Rng, TAU (PI comes from raylib.h)

enum { W = 480, H = 720 };
#define DT (1.0f / 60.0f)

#define PLAYER_R      3.5f     // player hitbox radius (small, shown as a glowing dot)
#define PLAYER_SPEED  255.0f
#define SHOT_SPEED    640.0f
#define SHOT_COOLDOWN 0.085f

#define COL_PURPLE CLITERAL(Color){ 205, 95, 255, 255 }
#define COL_RED    CLITERAL(Color){ 255, 70, 90, 255 }
#define COL_ORANGE CLITERAL(Color){ 255, 150, 40, 255 }
#define COL_CYAN   CLITERAL(Color){ 80, 230, 255, 255 }
#define COL_PINK   CLITERAL(Color){ 255, 110, 200, 255 }
#define COL_YELLOW CLITERAL(Color){ 255, 230, 90, 255 }
#define COL_GREEN  CLITERAL(Color){ 120, 255, 140, 255 }
#define COL_WHITE  CLITERAL(Color){ 245, 245, 255, 255 }

// Fixed capacities. Far above anything a run produces (the full level peaks
// at roughly 150 bullets); appends beyond them are dropped.
#define MAX_SHOTS     256
#define MAX_BULLETS   4096
#define MAX_ENEMIES   256
#define MAX_PARTICLES 4096
#define MAX_SPAWNS    128

//------------------------------------------------------------------------------
// Small math helpers (sim.c)
//------------------------------------------------------------------------------

float   smoothstep(float a, float b, float x);
float   ease_out(float x);
Vector2 lerp_v(Vector2 a, Vector2 b, float k);
float   lerp_f(float a, float b, float k);
float   vlen(Vector2 v);
Vector2 dir_of(float a);
float   angle_to(Vector2 from, Vector2 to);
Color   with_alpha(Color c, float a);

//------------------------------------------------------------------------------
// Game types
//------------------------------------------------------------------------------

typedef enum {
    ENEMY_BAT,
    ENEMY_GHOST,
    ENEMY_PUMPKIN,
    ENEMY_EYE,
    ENEMY_SKULL,
    ENEMY_LANTERN,
} EnemyKind;

// Each movement is a pure function of the enemy's age (except Dive, which
// locks onto the player when it starts its dash).
typedef enum {
    MOVE_LINEAR,    // origin + vel*t, plus sway p[0]*sin(t*p[1])
    MOVE_SNAKE,     // x = ox + p0*sin(p1*t + p2), y = oy + p3*t
    MOVE_DROP_HOLD, // ease into (p0,p1), hover until p2, then fly up and away
    MOVE_ELLIPSE,   // center (p0,p1), angle p2 + p3*t, radii (p4,p5), exit at p6
    MOVE_DIVE,      // ease into (p0,p1), at t=p2 dash at the player with speed p3
    MOVE_ORBIT,     // circle around a shared moving center; see orbit_center
} MoveKind;

typedef enum {
    FIRE_NONE,
    FIRE_AIMED,    // fan of fire_n bullets aimed at the player
    FIRE_RING,     // ring of fire_n bullets, alternating half-step rotation
    FIRE_SPIRAL,   // fire_n arms rotating at fire_spin rad/s
    FIRE_FAN_DOWN, // fan of fire_n bullets pointed straight down
} FireKind;

typedef struct {
    EnemyKind kind;
    MoveKind move;
    FireKind fire;
    Vector2 pos, origin, vel;
    float age;
    float p[8];
    int hp, score;
    float radius;
    float fire_delay, fire_interval, fire_speed, fire_spread, fire_spin;
    int fire_n, shots;
    Color bullet_color;
    int state;
    float flash;
    bool dead;
} Enemy;

typedef struct {
    Vector2 pos, vel;
    float radius;
    Color color;
    float curve, accel, age;
} Bullet;

typedef struct {
    Vector2 pos;
} Shot;

typedef struct {
    Vector2 pos, vel;
    float life, max_life, size;
    Color color;
    bool ring;
} Particle;

typedef struct {
    float t;
    Enemy e;
} Spawn;

typedef enum {
    BOSS_INACTIVE,
    BOSS_ENTER,
    BOSS_FIGHT,
    BOSS_TRANSITION,
    BOSS_DYING,
    BOSS_DEAD,
} BossState;

typedef struct {
    BossState state;
    Vector2 pos;
    int hp, max_hp, phase;
    float t, prev_t, timer;
    float flash;
    float boom_t;
} Boss;

typedef enum {
    STATE_TITLE,
    STATE_PLAYING,
    STATE_DEAD,
    STATE_VICTORY,
} GameState;

typedef struct {
    GameState state;
    Vector2 player;
    bool alive;
    float fire_cd;
    float death_timer;
    float victory_timer;
    Shot shots[MAX_SHOTS];
    int shot_count;
    Bullet bullets[MAX_BULLETS];
    int bullet_count;
    Enemy enemies[MAX_ENEMIES];
    int enemy_count;
    Particle particles[MAX_PARTICLES];
    int particle_count;
    Spawn spawns[MAX_SPAWNS];
    int spawn_count;
    int spawn_idx;
    int wave;
    float wave_t;
    Boss boss;
    bool boss_started;
    int score;
    int hi_score;
    int kills;
    float time;
    float anim_t;
    float shake;
    float flash_white;
    float end_timer;
    int ticks;
    Rng fx_rng;
    bool new_hi;
} Game;

// Player controls, sampled once per displayed frame by the platform layer.
typedef struct {
    bool left, right, up, down, fire;
} PlayerInput;

extern Game g;
extern PlayerInput input;

// Debug: `-autotest` plays the level with an invincible auto-firing witch
// and logs wave timings to stdout.
extern bool autotest;

extern const char *const WAVE_NAMES[8];
extern const char *const STATE_NAMES[4];
extern const char *const BOSS_STATE_NAMES[6];

//------------------------------------------------------------------------------
// Simulation (sim.c)
//------------------------------------------------------------------------------

void reset_game(void);
void update_game(void);
void update_ambient(void);

// Title and end-card flow for one displayed frame. Returns true when a new
// run was started (the caller then resets its timestep accumulator).
bool game_frame_flow(float frame_dt, bool start_pressed);

// One fixed 60 Hz simulation step.
void game_tick(void);

//------------------------------------------------------------------------------
// Sprites (sprites.c)
//------------------------------------------------------------------------------

// A sprite and its all-white hit-flash version. On desktop each has its own
// texture; on the PSP both live in a shared atlas, at src and src_white.
typedef struct {
    Texture2D tex, white;
    Rectangle src, src_white;
    int w, h;
} Sprite;

extern Sprite spr_witch, spr_bat, spr_ghost, spr_pumpkin, spr_eye, spr_skull, spr_boss, spr_bolt;

void load_sprites(void);
void unload_sprites(void);
void draw_sprite(Sprite s, Vector2 pos, float scale, bool flash, Color tint, float rot, float sx, float sy);

//------------------------------------------------------------------------------
// Drawing (draw.c), all in 480x720 playfield coordinates
//------------------------------------------------------------------------------

void draw_background(float t);
void draw_entities(void);
void draw_hud(int boss_label_size);
void draw_banner(void);
void draw_title(const char *move_hint, const char *shoot_hint, const char *start_hint);
void draw_end_card(bool victory, const char *restart_hint);
void text_center(const char *text, float y, int size, Color color);

#endif
