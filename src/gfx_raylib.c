// Desktop drawing primitives: plain raylib, exactly the calls the original
// game made.
#include "gfx.h"

void gfx_rect(Rectangle rec, Color color) { DrawRectangleRec(rec, color); }
void gfx_gradient_v(int x, int y, int w, int h, Color top, Color bottom) { DrawRectangleGradientV(x, y, w, h, top, bottom); }

void gfx_texture(Texture2D tex, Rectangle src, Rectangle dst, Vector2 origin, float rotation, Color tint)
{
    DrawTexturePro(tex, src, dst, origin, rotation, tint);
}

void gfx_text(const char *text, int x, int y, int size, Color color) { DrawText(text, x, y, size, color); }
void gfx_disc(Vector2 center, float radius, Color color) { DrawCircleV(center, radius, color); }
void gfx_ellipse(int cx, int cy, float rh, float rv, Color color) { DrawEllipse(cx, cy, rh, rv, color); }
void gfx_circle_lines(Vector2 center, float radius, Color color) { DrawCircleLinesV(center, radius, color); }
void gfx_line(Vector2 a, Vector2 b, float thick, Color color) { DrawLineEx(a, b, thick, color); }

void gfx_panel(Rectangle rec, float roundness, int segments, float line_thick, Color fill, Color border)
{
    DrawRectangleRounded(rec, roundness, segments, fill);
    DrawRectangleRoundedLinesEx(rec, roundness, segments, line_thick, border);
}
