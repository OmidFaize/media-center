#include <string.h>
#include "cmsis_os.h"
#include "GLCD.h"
#include "gfx.h"
#include "MediaCenter.h"

void gfx_lock (void) {
  osMutexWait (lcd_mutex_id, osWaitForever);
}

void gfx_unlock (void) {
  osMutexRelease (lcd_mutex_id);
}

void gfx_clear (uint16_t color) {
  gfx_lock ();
  GLCD_Clear (color);
  gfx_unlock ();
}

void gfx_fill_rect (uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
  if ((w == 0u) || (h == 0u)) return;
  gfx_lock ();
  GLCD_SetTextColor (color);
  GLCD_Bargraph (x, y, w, h, 1024);        
  gfx_unlock ();
}

void gfx_frame_rect (uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t t, uint16_t color) {
  gfx_lock ();                              // mutex is recursive in RTX
  gfx_fill_rect (x,         y,         w, t, color);   // top
  gfx_fill_rect (x,         y + h - t, w, t, color);   // bottom
  gfx_fill_rect (x,         y,         t, h, color);   // left
  gfx_fill_rect (x + w - t, y,         t, h, color);   // right
  gfx_unlock ();
}

void gfx_text (uint16_t line, uint16_t col, uint8_t font,
               uint16_t fg, uint16_t bg, const char *s) {
  gfx_lock ();
  GLCD_SetTextColor (fg);
  GLCD_SetBackColor (bg);
  GLCD_DisplayString (line, col, font, (unsigned char *)s);
  gfx_unlock ();
}

void gfx_text_center (uint16_t line, uint8_t font,
                      uint16_t fg, uint16_t bg, const char *s) {
  uint16_t cols = (font == FONT_BIG) ? (LCD_W / 16u) : (LCD_W / 6u);
  uint16_t len  = (uint16_t)strlen (s);
  uint16_t col  = (len < cols) ? (uint16_t)((cols - len) / 2u) : 0u;
  gfx_text (line, col, font, fg, bg, s);
}

void gfx_bitmap (uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                 const unsigned char *bitmap) {
  gfx_lock ();
  GLCD_Bitmap (x, y, w, h, (unsigned char *)bitmap);
  gfx_unlock ();
}

void gfx_bar (uint16_t x, uint16_t y, uint16_t w, uint16_t h,
              uint16_t fg, uint16_t bg, uint32_t value_0_to_1024) {
  if (value_0_to_1024 > 1024u) value_0_to_1024 = 1024u;
  gfx_lock ();
  GLCD_SetTextColor (fg);
  GLCD_SetBackColor (bg);
  GLCD_Bargraph (x, y, w, h, value_0_to_1024);
  gfx_unlock ();
}
