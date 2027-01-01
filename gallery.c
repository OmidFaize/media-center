#include <stdio.h>
#include "cmsis_os.h"
#include "LED.h"
#include "gfx.h"
#include "images.h"
#include "MediaCenter.h"

#define AREA_Y     27u                     // picture area below the title
#define AREA_H    190u                     // y = 27 .. 216

typedef struct {
  const unsigned char *data;
  uint16_t             w;
  uint16_t             h;
  const char          *caption;
} picture_t;

static const picture_t pictures[] = {
  { IMG_APPLE_DATA,   IMG_APPLE_W,   IMG_APPLE_H,   "Apple"    },
  { IMG_SAUL_DATA,    IMG_SAUL_W,    IMG_SAUL_H,    "Saul"     },
  { IMG_REDBIRD_DATA, IMG_REDBIRD_W, IMG_REDBIRD_H, "Red Bird" },
};
#define PIC_COUNT  (sizeof (pictures) / sizeof (pictures[0]))


volatile uint32_t gallery_index = 0;

static void draw_picture (uint32_t i) {
  char title[32];
  const picture_t *p = &pictures[i];
  uint16_t x = (uint16_t)((LCD_W  - p->w) / 2u);
  uint16_t y = (uint16_t)(AREA_Y + (AREA_H - p->h) / 2u);

  sprintf (title, " %u/%u  %-20s", (unsigned)(i + 1u), (unsigned)PIC_COUNT, p->caption);
  title[20] = '\0';

  gfx_lock ();
  gfx_fill_rect (0, AREA_Y, LCD_W, AREA_H, Black);      // erase old picture 
  gfx_text (0, 0, FONT_BIG, White, DarkBlue, title);
  gfx_bitmap (x, y, p->w, p->h, p->data);
  gfx_unlock ();

  LED_Out (1u << i);                       // LED = picture number
}

static void run_gallery (void) {
  uint32_t i = gallery_index, key;

  gfx_lock ();
  gfx_clear (Black);
  gfx_fill_rect (0, 0, LCD_W, 24, DarkBlue);
  gfx_fill_rect (0, 24, LCD_W, 3, Gold);
  gfx_text_center (28, FONT_SMALL, LightGrey, Black, "<  LEFT / RIGHT: browse     SELECT: menu  >");
  gfx_unlock ();
  draw_picture (i);

  for (;;) {
    key = Key_Wait (osWaitForever);
    if (key == KEY_SELECT) {
      break;                               // back to the main menu
    } else if (key == KEY_RIGHT) {
      i = (i + 1u) % PIC_COUNT;
      draw_picture (i);
    } else if (key == KEY_LEFT) {
      i = (i == 0u) ? (PIC_COUNT - 1u) : (i - 1u);
      draw_picture (i);
    }
    gallery_index = i;                     // remembered for the next visit
  }
  LED_Out (0);
}

void Thread_Gallery (void const *argument) {
  (void)argument;
  for (;;) {
    osSignalWait (SIG_APP_START, osWaitForever);   // wait for the menu
    run_gallery ();
    osSignalSet (tid_menu, SIG_APP_DONE);          // hand control back
  }
}
