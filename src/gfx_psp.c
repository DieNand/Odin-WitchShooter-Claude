// PSP drawing primitives: a small vertex batcher on top of pspgl.
//
// raylib's PSP port draws every quad (and every text glyph) with its own
// glBegin/glEnd through pspgl's immediate mode. pspgl packs those into tiny
// command lists and stalls on the GPU every few quads, which costs about
// 0.3 ms per quad - a bullet-hell frame would take well over 100 ms. Here,
// quads are collected in one vertex array and drawn with a single
// glDrawArrays per texture change instead (hundreds of quads in < 1 ms).
//
// To keep texture changes rare, everything that isn't a sprite or text is
// drawn from one "shape atlas": soft discs and thin rings in five sizes plus
// a white block for flat-coloured shapes. Sprites have their own atlas (see
// sprites.c), and text uses raylib's default font texture.
//
// Geometry follows raylib's own DrawTexturePro, DrawText and DrawLineEx.
// Draws go through the current GL matrices, so BeginMode2D cameras apply;
// call gfx_flush() before changing the camera and before EndDrawing.
#include <GLES/gl.h>

#include <math.h>
#include <stdint.h>

#include "gfx.h"
#include "util.h"

typedef struct {
    float u, v;
    uint32_t color; // RGBA bytes
    float x, y, z;
} Vertex;

enum { MAX_VERTICES = 6 * 1024 };
static Vertex vertices[MAX_VERTICES];
static int vertex_count;
static unsigned int batch_texture;
static float px_scale = 1;

// Shape atlas: 256x256, discs in the top half and rings in the bottom half,
// in cells of 128, 64, 32, 16 and 8 texels, plus an 8x8 white block. Each
// shape stays one texel inside its cell, so bilinear sampling never picks up
// a neighbour; draws enlarge the cell by cell / (cell - 2) to compensate.
enum { ATLAS_SIZE = 256, SHAPE_SIZES = 5 };
static Texture2D shapes;
static float white_u, white_v; // centre of the white block

static int cell_size(int i) { return 128 >> i; }
static int cell_x(int i) { return i == 0 ? 0 : 256 - (256 >> i); } // 0, 128, 192, 224, 240

static uint32_t pack(Color c) { return (uint32_t)c.r | ((uint32_t)c.g << 8) | ((uint32_t)c.b << 16) | ((uint32_t)c.a << 24); }

void gfx_flush(void)
{
    if (vertex_count == 0) return;
    glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, batch_texture);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glEnableClientState(GL_VERTEX_ARRAY);
    glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &vertices[0].u);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), &vertices[0].color);
    glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &vertices[0].x);
    glDrawArrays(GL_TRIANGLES, 0, vertex_count); // pspgl copies the data, so the array is free again
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_CULL_FACE);
    vertex_count = 0;
}

void gfx_set_scale(float px_per_unit) { px_scale = px_per_unit; }

static void use_texture(unsigned int id, int needed)
{
    if (id != batch_texture || vertex_count + needed > MAX_VERTICES) {
        gfx_flush();
        batch_texture = id;
    }
}

static void put(float u, float v, uint32_t c, Vector2 p)
{
    vertices[vertex_count++] = (Vertex){ u, v, c, p.x, p.y, 0 };
}

// Quad from its corners in raylib's order: top-left, bottom-left,
// bottom-right, top-right.
static void quad(unsigned int tex, Vector2 tl, Vector2 bl, Vector2 br, Vector2 tr, float u0, float v0, float u1, float v1,
                 uint32_t c_top, uint32_t c_bottom)
{
    use_texture(tex, 6);
    put(u0, v0, c_top, tl);
    put(u0, v1, c_bottom, bl);
    put(u1, v1, c_bottom, br);
    put(u0, v0, c_top, tl);
    put(u1, v1, c_bottom, br);
    put(u1, v0, c_top, tr);
}

static void flat_quad(Vector2 tl, Vector2 bl, Vector2 br, Vector2 tr, uint32_t c_top, uint32_t c_bottom)
{
    quad(shapes.id, tl, bl, br, tr, white_u, white_v, white_u, white_v, c_top, c_bottom);
}

static void flat_tri(Vector2 a, Vector2 b, Vector2 c, uint32_t col)
{
    use_texture(shapes.id, 3);
    put(white_u, white_v, col, a);
    put(white_u, white_v, col, b);
    put(white_u, white_v, col, c);
}

void gfx_texture(Texture2D tex, Rectangle src, Rectangle dst, Vector2 origin, float rotation, Color tint)
{
    if (tex.id == 0 || tint.a == 0) return;
    Vector2 tl, tr, bl, br;
    if (rotation == 0.0f) {
        const float x = dst.x - origin.x, y = dst.y - origin.y;
        tl = (Vector2){ x, y };
        tr = (Vector2){ x + dst.width, y };
        bl = (Vector2){ x, y + dst.height };
        br = (Vector2){ x + dst.width, y + dst.height };
    } else {
        const float s = sinf(rotation * DEG2RAD), c = cosf(rotation * DEG2RAD);
        const float x = dst.x, y = dst.y, dx = -origin.x, dy = -origin.y;
        tl = (Vector2){ x + dx * c - dy * s, y + dx * s + dy * c };
        tr = (Vector2){ x + (dx + dst.width) * c - dy * s, y + (dx + dst.width) * s + dy * c };
        bl = (Vector2){ x + dx * c - (dy + dst.height) * s, y + dx * s + (dy + dst.height) * c };
        br = (Vector2){ x + (dx + dst.width) * c - (dy + dst.height) * s, y + (dx + dst.width) * s + (dy + dst.height) * c };
    }
    const float w = (float)tex.width, h = (float)tex.height;
    const uint32_t col = pack(tint);
    quad(tex.id, tl, bl, br, tr, src.x / w, src.y / h, (src.x + src.width) / w, (src.y + src.height) / h, col, col);
}

void gfx_rect(Rectangle rec, Color color)
{
    if (color.a == 0) return;
    const uint32_t c = pack(color);
    flat_quad((Vector2){ rec.x, rec.y }, (Vector2){ rec.x, rec.y + rec.height }, (Vector2){ rec.x + rec.width, rec.y + rec.height },
              (Vector2){ rec.x + rec.width, rec.y }, c, c);
}

void gfx_gradient_v(int x, int y, int w, int h, Color top, Color bottom)
{
    const float fx = (float)x, fy = (float)y, fw = (float)w, fh = (float)h;
    flat_quad((Vector2){ fx, fy }, (Vector2){ fx, fy + fh }, (Vector2){ fx + fw, fy + fh }, (Vector2){ fx + fw, fy }, pack(top), pack(bottom));
}

// Shape cell index for something about `px` pixels across: the smallest cell
// whose shape is at least that big.
static int shape_index(float px)
{
    int i = SHAPE_SIZES - 1;
    while (i > 0 && (float)(cell_size(i) - 2) < px) i--;
    return i;
}

static void shape(int row, Vector2 center, float rh, float rv, Color color)
{
    const int i = shape_index(2 * maxf(rh, rv) * px_scale);
    const float n = (float)cell_size(i);
    const float k = n / (n - 2); // the shape is one texel inside its cell
    const Rectangle src = { (float)cell_x(i), (float)(row * 128), n, n };
    gfx_texture(shapes, src, (Rectangle){ center.x, center.y, 2 * rh * k, 2 * rv * k }, (Vector2){ rh * k, rv * k }, 0, color);
}

void gfx_disc(Vector2 center, float radius, Color color)
{
    if (radius <= 0 || color.a == 0) return;
    // Keep tiny discs (distant stars, sparks) at least 1.5 px across and fade
    // them instead, so they don't flicker in and out between pixel centres.
    const float min_px = 1.5f;
    const float d_px = 2 * radius * px_scale;
    if (d_px < min_px) {
        color.a = (unsigned char)((float)color.a * d_px / min_px);
        if (color.a == 0) return;
        radius = min_px / (2 * px_scale);
    }
    shape(0, center, radius, radius, color);
}

void gfx_ellipse(int cx, int cy, float rh, float rv, Color color)
{
    if (rh <= 0 || rv <= 0 || color.a == 0) return;
    shape(0, (Vector2){ (float)cx, (float)cy }, rh, rv, color);
}

void gfx_circle_lines(Vector2 center, float radius, Color color)
{
    if (radius <= 0 || color.a == 0) return;
    shape(1, center, radius, radius, color);
}

void gfx_line(Vector2 a, Vector2 b, float thick, Color color)
{
    thick = maxf(thick, 1.0f / px_scale); // at least one pixel wide
    const Vector2 delta = { b.x - a.x, b.y - a.y };
    const float length = sqrtf(delta.x * delta.x + delta.y * delta.y);
    if (length <= 0 || color.a == 0) return;
    const float scale = thick / (2 * length);
    const Vector2 r = { -scale * delta.y, scale * delta.x };
    const uint32_t c = pack(color);
    flat_quad((Vector2){ a.x - r.x, a.y - r.y }, (Vector2){ a.x + r.x, a.y + r.y }, (Vector2){ b.x + r.x, b.y + r.y },
              (Vector2){ b.x - r.x, b.y - r.y }, c, c);
}

void gfx_text(const char *text, int x, int y, int size, Color color)
{
    const Font font = GetFontDefault();
    if (font.texture.id == 0 || color.a == 0) return;
    if (size < 10) size = 10; // as DrawText: the default font is 10 px
    const float spacing = (float)(size / 10);
    const float scale = (float)size / (float)font.baseSize;
    const float pad = (float)font.glyphPadding;
    float ox = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p != 0; p++) {
        const int i = GetGlyphIndex(font, *p); // the game's text is plain ASCII
        const Rectangle r = font.recs[i];
        if (*p != ' ' && *p != '\t') {
            const Rectangle src = { r.x - pad, r.y - pad, r.width + 2 * pad, r.height + 2 * pad };
            const Rectangle dst = { (float)x + ox + (float)font.glyphs[i].offsetX * scale - pad * scale,
                                    (float)y + (float)font.glyphs[i].offsetY * scale - pad * scale, (r.width + 2 * pad) * scale,
                                    (r.height + 2 * pad) * scale };
            gfx_texture(font.texture, src, dst, (Vector2){ 0, 0 }, 0, color);
        }
        ox += (font.glyphs[i].advanceX == 0 ? r.width * scale : (float)font.glyphs[i].advanceX * scale) + spacing;
    }
}

static Vector2 arc_point(Vector2 c, float r, float deg)
{
    return (Vector2){ c.x + cosf(deg * DEG2RAD) * r, c.y + sinf(deg * DEG2RAD) * r };
}

void gfx_panel(Rectangle rec, float roundness, int segments, float line_thick, Color fill, Color border)
{
    const float r = (rec.width > rec.height ? rec.height : rec.width) * roundness / 2;
    const float t = minf(line_thick, r);
    const Vector2 corner[4] = {
        { rec.x + r, rec.y + r },
        { rec.x + rec.width - r, rec.y + r },
        { rec.x + rec.width - r, rec.y + rec.height - r },
        { rec.x + r, rec.y + rec.height - r },
    };
    const float start[4] = { 180, 270, 0, 90 };

    const uint32_t cf = pack(fill);
    gfx_rect((Rectangle){ rec.x + r, rec.y, rec.width - 2 * r, rec.height }, fill);
    gfx_rect((Rectangle){ rec.x, rec.y + r, r, rec.height - 2 * r }, fill);
    gfx_rect((Rectangle){ rec.x + rec.width - r, rec.y + r, r, rec.height - 2 * r }, fill);
    for (int k = 0; k < 4; k++) {
        for (int s = 0; s < segments; s++) {
            const float a0 = start[k] + 90.0f * (float)s / (float)segments;
            const float a1 = start[k] + 90.0f * (float)(s + 1) / (float)segments;
            flat_tri(corner[k], arc_point(corner[k], r, a1), arc_point(corner[k], r, a0), cf);
        }
    }

    if (t <= 0 || border.a == 0) return;
    const uint32_t cb = pack(border);
    gfx_rect((Rectangle){ rec.x + r, rec.y, rec.width - 2 * r, t }, border);
    gfx_rect((Rectangle){ rec.x + r, rec.y + rec.height - t, rec.width - 2 * r, t }, border);
    gfx_rect((Rectangle){ rec.x, rec.y + r, t, rec.height - 2 * r }, border);
    gfx_rect((Rectangle){ rec.x + rec.width - t, rec.y + r, t, rec.height - 2 * r }, border);
    for (int k = 0; k < 4; k++) {
        for (int s = 0; s < segments; s++) {
            const float a0 = start[k] + 90.0f * (float)s / (float)segments;
            const float a1 = start[k] + 90.0f * (float)(s + 1) / (float)segments;
            const Vector2 o0 = arc_point(corner[k], r, a0), o1 = arc_point(corner[k], r, a1);
            const Vector2 i0 = arc_point(corner[k], r - t, a0), i1 = arc_point(corner[k], r - t, a1);
            flat_tri(o0, i0, i1, cb);
            flat_tri(o0, i1, o1, cb);
        }
    }
}

void gfx_init(void)
{
    Image img = GenImageColor(ATLAS_SIZE, ATLAS_SIZE, BLANK);
    Color *px = (Color *)img.data;
    for (int i = 0; i < SHAPE_SIZES; i++) {
        const int n = cell_size(i), x0 = cell_x(i);
        const float c = (float)n * 0.5f;
        const float rad = c - 1; // one texel inside the cell
        for (int y = 0; y < n; y++) {
            for (int x = 0; x < n; x++) {
                const float dx = (float)x + 0.5f - c, dy = (float)y + 0.5f - c;
                const float d = sqrtf(dx * dx + dy * dy);
                const float disc = clampf(rad - d + 0.5f, 0, 1);
                const float ring = clampf(1 - fabsf(d - (rad - 0.5f)), 0, 1); // about one texel wide
                px[y * ATLAS_SIZE + x0 + x] = (Color){ 255, 255, 255, (unsigned char)(disc * 255 + 0.5f) };
                px[(128 + y) * ATLAS_SIZE + x0 + x] = (Color){ 255, 255, 255, (unsigned char)(ring * 255 + 0.5f) };
            }
        }
    }
    for (int y = 0; y < 8; y++) {
        for (int x = 248; x < 256; x++) px[y * ATLAS_SIZE + x] = WHITE;
    }
    white_u = 252.0f / ATLAS_SIZE;
    white_v = 4.0f / ATLAS_SIZE;
    shapes = LoadTextureFromImage(img);
    SetTextureFilter(shapes, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(shapes, TEXTURE_WRAP_CLAMP);
    UnloadImage(img);
}

void gfx_shutdown(void)
{
    vertex_count = 0;
    UnloadTexture(shapes);
}
