#ifndef GFX_H
#define GFX_H

#include <stdint.h>
#include "GLCD.h"

#define LCD_W        320u
#define LCD_H        240u

#define FONT_SMALL   0u
#define FONT_BIG     1u

// Extra colours (RGB565)
#define DarkBlue     0x0010
#define Orange       0xFD20
#define Gold         0xFEA0
#define DarkSlate    0x2945

// Lock/unlock the LCD
void gfx_lock   (void);
void gfx_unlock (void);

// All functions below lock the LCD themselves
void gfx_clear       (uint16_t color);
void gfx_fill_rect   (uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void gfx_frame_rect  (uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t t, uint16_t color);
void gfx_text        (uint16_t line, uint16_t col, uint8_t font,
                      uint16_t fg, uint16_t bg, const char *s);
void gfx_text_center (uint16_t line, uint8_t font,
                      uint16_t fg, uint16_t bg, const char *s);
void gfx_bitmap      (uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                      const unsigned char *bitmap);
void gfx_bar         (uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                      uint16_t fg, uint16_t bg, uint32_t value_0_to_1024);

#endif
