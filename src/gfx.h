// Drawing primitives used by the game.
//
// On desktop these are plain raylib calls (gfx_raylib.c). On the PSP they are
// batched into a handful of vertex arrays per frame (gfx_psp.c): raylib's PSP
// port draws every quad and every text glyph separately through pspgl's
// immediate mode, which costs about 0.3 ms each - far too slow for hundreds of
// bullets - while one batch of hundreds of quads costs well under 1 ms.
#ifndef WS_GFX_H
#define WS_GFX_H

#include "raylib.h"

void gfx_rect(Rectangle rec, Color color);                                       // DrawRectangleRec
void gfx_gradient_v(int x, int y, int w, int h, Color top, Color bottom);        // DrawRectangleGradientV
void gfx_texture(Texture2D tex, Rectangle src, Rectangle dst, Vector2 origin, float rotation, Color tint); // DrawTexturePro
void gfx_text(const char *text, int x, int y, int size, Color color);           // DrawText
void gfx_disc(Vector2 center, float radius, Color color);                       // DrawCircleV
void gfx_ellipse(int cx, int cy, float rh, float rv, Color color);              // DrawEllipse
void gfx_circle_lines(Vector2 center, float radius, Color color);               // DrawCircleLinesV
void gfx_line(Vector2 a, Vector2 b, float thick, Color color);                  // DrawLineEx
// Rounded rectangle with its outline drawn inside the edge
// (DrawRectangleRounded + DrawRectangleRoundedLinesEx).
void gfx_panel(Rectangle rec, float roundness, int segments, float line_thick, Color fill, Color border);

#if defined(PLATFORM_PSP)
void gfx_init(void);
void gfx_shutdown(void);
void gfx_flush(void);                 // draw everything batched so far (before camera changes and EndDrawing)
void gfx_set_scale(float px_per_unit); // screen pixels per drawing unit, for sizing discs and thin lines
#endif

#endif
