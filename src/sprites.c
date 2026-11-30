// Sprites: pixel art defined as strings, turned into textures at startup.
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "gfx.h"

Sprite spr_witch, spr_bat, spr_ghost, spr_pumpkin, spr_eye, spr_skull, spr_boss, spr_bolt;

static Color pal(char c)
{
    switch (c) {
    case 'k': return (Color){ 20, 12, 28, 255 };
    case 'p': return (Color){ 92, 44, 140, 255 };
    case 'P': return (Color){ 165, 100, 220, 255 };
    case 'G': return (Color){ 60, 150, 70, 255 };
    case 'y': return (Color){ 255, 222, 90, 255 };
    case 'o': return (Color){ 245, 140, 40, 255 };
    case 'O': return (Color){ 175, 80, 20, 255 };
    case 'w': return (Color){ 240, 240, 250, 255 };
    case 'E': return (Color){ 170, 170, 195, 255 };
    case 'e': return (Color){ 110, 105, 130, 255 };
    case 'r': return (Color){ 230, 40, 70, 255 };
    case 'b': return (Color){ 110, 65, 35, 255 };
    case 'B': return (Color){ 180, 120, 60, 255 };
    case 'c': return (Color){ 100, 220, 255, 255 };
    case 's': return (Color){ 250, 214, 178, 255 };
    default: return (Color){ 0, 0, 0, 0 };
    }
}

static const char *const WITCH_ROWS[] = {
    "......kk........",
    ".....kPpk.......",
    ".....kPppk......",
    "....kPpppk......",
    "....kPppppk.....",
    "..kkkkyyyykkkk..",
    ".kpppppppppppppk",
    "..kkrsssssssrkk.",
    "...krskssksrk...",
    "...krssssssrk...",
    "....kpPPPPpk....",
    "BBBkpppPPpppkBBo",
    "bbbbkppppppkyoyo",
    "....kkpppkkkoyoy",
    ".....kk..kk...o.",
    "................",
};

static const char *const BAT_ROWS[] = {
    "kk....k..k....kk",
    "kPk...kkkk...kPk",
    "kPPk.kPrrPk.kPPk",
    "kPPPkPPPPPPkPPPk",
    "kPPPPPPppPPPPPPk",
    ".kPPkkPwwPkkPPk.",
    "..kk..kwwk..kk..",
};

static const char *const GHOST_ROWS[] = {
    "....kkkkkk....",
    "..kkwwwwwwkk..",
    ".kwwwwwwwwwwk.",
    ".kwwwwwwwwwwk.",
    "kwwkkwwwwkkwwk",
    "kwwkkwwwwkkwwk",
    "kwwwwwwwwwwwwk",
    "kwwwwkkkkwwwwk",
    "kwwwwkrrkwwwwk",
    "kwwwwwkkwwwwwk",
    "kwwwwwwwwwwwwk",
    "kcwwwwwwwwwwck",
    "kwwkwwkkwwkwwk",
    ".kk.kk..kk.kk.",
};

static const char *const PUMPKIN_ROWS[] = {
    ".......Gk.......",
    "......kGGk......",
    "...kkkkkkkkkk...",
    "..kooOooooOook..",
    ".kooOooooooOook.",
    "kooykyooooykyook",
    "kooyyyooooyyyook",
    "kooOoooyyoooOook",
    "kooyyyyyyyyyyook",
    "kooykyykyykyyook",
    "kooOoyyyyyyoOook",
    ".kooOooooooOook.",
    ".kkooooooooookk.",
    "...kkkkkkkkkk...",
};

static const char *const EYE_ROWS[] = {
    "....kkkkkk....",
    "..kkwwwwwwkk..",
    ".kwwwwwwwwwwk.",
    "kwwwwrrrrwwwwk",
    "kwwwrccccrwwwk",
    "kwwwrckkcrwwwk",
    "kwwwrckkcrwwwk",
    "kwwwrccccrwwwk",
    "kwrwwrrrrwwrwk",
    ".kwrwwwwwwrwk.",
    "..kkwwwwwwkk..",
    "....kkkkkk....",
};

static const char *const SKULL_ROWS[] = {
    "...kkkkkkkk...",
    "..kEEEEEEEEk..",
    ".kEwwwwwwwwEk.",
    "kEwwwwwwwwwwEk",
    "kwwkkkwwkkkwwk",
    "kwkkrkwwkrkkwk",
    "kwwkkkwwkkkwwk",
    "kEwwwwkkwwwwEk",
    ".kEwwwwwwwwEk.",
    "..kwwkwwkwwk..",
    "..kkkkkkkkkk..",
};

// Left half only; mirrored at load time into a 32 px wide sprite.
static const char *const BOSS_HALF_ROWS[] = {
    "k...............",
    "ke..............",
    "kEe.............",
    ".kEe.........k..",
    ".kEEe.......kyk.",
    "..kEEe..k..kyyyk",
    "..kEEEekyk.kyyyy",
    "...kEEEkyyyyyyyy",
    "...kkEEkyryyyryy",
    "....kkkkkkkkkkkk",
    "...kpppppppppppp",
    "..kpPPpppppppppp",
    ".kpPPppppppppppp",
    ".kpPpkkkkkpppppp",
    "kpPppkrrrrkppppp",
    "kpPpkryyyyrkpppp",
    "kpPpkrywwyrkpppp",
    "kpPpkryyyyrkpppp",
    "kpPppkrrrrkppppp",
    "kppppkkkkkpppppp",
    ".kppppppppppppkk",
    ".kpppppppppppkrr",
    "..kppkkkkkkkkkkk",
    "..kpkwkwkwkwkwkw",
    "...kpkrrrrrrrrrr",
    "....kpkwkwkwkwkw",
    ".....kkkkkkkkkkk",
    ".......kpppppppp",
    "........kkkkkkkk",
};

static const char *const BOLT_ROWS[] = {
    "..c..",
    ".cwc.",
    ".cwc.",
    "cwwwc",
    ".cwc.",
    "..c..",
};

#define ROWS(a) a, (int)(sizeof(a) / sizeof(a[0]))

// Draws the sprite (in its colours, or all white for the hit flash) into img
// at (ox, oy).
static void paint_sprite(Image *img, int ox, int oy, const char *const *rows, int h, int w, bool mirror, bool white)
{
    const int fw = mirror ? w * 2 : w;
    for (int y = 0; y < h; y++) {
        const char *r = rows[y];
        const int len = (int)strlen(r);
        for (int x = 0; x < len; x++) {
            const Color c = pal(r[x]);
            if (c.a == 0) continue;
            ImageDrawPixel(img, ox + x, oy + y, white ? WHITE : c);
            if (mirror) ImageDrawPixel(img, ox + fw - 1 - x, oy + y, white ? WHITE : c);
        }
    }
}

static int sprite_width(const char *const *rows, int h)
{
    int w = 0;
    for (int y = 0; y < h; y++) {
        const int len = (int)strlen(rows[y]);
        if (len > w) w = len;
    }
    for (int y = 0; y < h; y++) {
        const int len = (int)strlen(rows[y]);
        if (len != w) fprintf(stderr, "sprite row %d has width %d, expected %d: %s\n", y, len, w, rows[y]);
    }
    return w;
}

#if defined(PLATFORM_PSP)

// On the PSP all sprites (and their white flash versions) share one
// power-of-two atlas texture, so they can be drawn in a single batch.
enum { ATLAS_W = 128, ATLAS_H = 128 };
static Image atlas;
static int atlas_x, atlas_y, atlas_row_h;
static Texture2D atlas_tex;

// Next free spot for a w x h image, left to right in rows, one texel apart.
static Rectangle atlas_place(int w, int h)
{
    if (atlas_x + w > ATLAS_W) {
        atlas_x = 0;
        atlas_y += atlas_row_h + 1;
        atlas_row_h = 0;
    }
    if (atlas_y + h > ATLAS_H) fprintf(stderr, "sprite atlas is full\n");
    const Rectangle r = { (float)atlas_x, (float)atlas_y, (float)w, (float)h };
    atlas_x += w + 1;
    if (h > atlas_row_h) atlas_row_h = h;
    return r;
}

static Sprite make_sprite(const char *const *rows, int h, bool mirror)
{
    const int w = sprite_width(rows, h);
    const int fw = mirror ? w * 2 : w;
    Sprite s = { 0 };
    s.w = fw;
    s.h = h;
    s.src = atlas_place(fw, h);
    s.src_white = atlas_place(fw, h);
    paint_sprite(&atlas, (int)s.src.x, (int)s.src.y, rows, h, w, mirror, false);
    paint_sprite(&atlas, (int)s.src_white.x, (int)s.src_white.y, rows, h, w, mirror, true);
    return s;
}

#else

static Sprite make_sprite(const char *const *rows, int h, bool mirror)
{
    const int w = sprite_width(rows, h);
    const int fw = mirror ? w * 2 : w;
    Image img = GenImageColor(fw, h, BLANK);
    Image wimg = GenImageColor(fw, h, BLANK);
    paint_sprite(&img, 0, 0, rows, h, w, mirror, false);
    paint_sprite(&wimg, 0, 0, rows, h, w, mirror, true);
    Sprite s;
    s.tex = LoadTextureFromImage(img);
    s.white = LoadTextureFromImage(wimg);
    s.src = s.src_white = (Rectangle){ 0, 0, (float)fw, (float)h };
    s.w = fw;
    s.h = h;
    SetTextureFilter(s.tex, TEXTURE_FILTER_POINT);
    SetTextureFilter(s.white, TEXTURE_FILTER_POINT);
    UnloadImage(img);
    UnloadImage(wimg);
    return s;
}

#endif

static Sprite *const ALL_SPRITES[] = { &spr_witch, &spr_bat, &spr_ghost, &spr_pumpkin, &spr_eye, &spr_skull, &spr_boss, &spr_bolt };
#define SPRITE_COUNT ((int)(sizeof(ALL_SPRITES) / sizeof(ALL_SPRITES[0])))

void load_sprites(void)
{
#if defined(PLATFORM_PSP)
    atlas = GenImageColor(ATLAS_W, ATLAS_H, BLANK);
    atlas_x = atlas_y = atlas_row_h = 0;
#endif
    spr_witch = make_sprite(ROWS(WITCH_ROWS), false);
    spr_bat = make_sprite(ROWS(BAT_ROWS), false);
    spr_ghost = make_sprite(ROWS(GHOST_ROWS), false);
    spr_pumpkin = make_sprite(ROWS(PUMPKIN_ROWS), false);
    spr_eye = make_sprite(ROWS(EYE_ROWS), false);
    spr_skull = make_sprite(ROWS(SKULL_ROWS), false);
    spr_boss = make_sprite(ROWS(BOSS_HALF_ROWS), true);
    spr_bolt = make_sprite(ROWS(BOLT_ROWS), false);
#if defined(PLATFORM_PSP)
    atlas_tex = LoadTextureFromImage(atlas);
    SetTextureFilter(atlas_tex, TEXTURE_FILTER_POINT);
    UnloadImage(atlas);
    for (int i = 0; i < SPRITE_COUNT; i++) ALL_SPRITES[i]->tex = ALL_SPRITES[i]->white = atlas_tex;
#endif
}

void unload_sprites(void)
{
#if defined(PLATFORM_PSP)
    UnloadTexture(atlas_tex);
#else
    for (int i = 0; i < SPRITE_COUNT; i++) {
        UnloadTexture(ALL_SPRITES[i]->tex);
        UnloadTexture(ALL_SPRITES[i]->white);
    }
#endif
}

void draw_sprite(Sprite s, Vector2 pos, float scale, bool flash, Color tint, float rot, float sx, float sy)
{
    const float dw = (float)s.w * scale * sx;
    const float dh = (float)s.h * scale * sy;
    gfx_texture(flash ? s.white : s.tex, flash ? s.src_white : s.src, (Rectangle){ pos.x, pos.y, dw, dh }, (Vector2){ dw / 2, dh / 2 },
                rot, tint);
}
