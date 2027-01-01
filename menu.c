#include <stdio.h>
#include "cmsis_os.h"
#include "LED.h"
#include "gfx.h"
#include "MediaCenter.h"

#define ITEM_X        40u
#define ITEM_W       240u
#define ITEM_H        32u
#define FIRST_LINE     3u        
#define LINE_STEP      2u        

static const char *item_text[APP_COUNT] = {
  " Photo Gallery",              
  " MP3 Player   ",
  " Snake        "
};


volatile uint32_t menu_selection = 0;
volatile uint32_t menu_launches  = 0;

static void draw_item (uint32_t i, uint32_t selected) {
  uint16_t line = (uint16_t)(FIRST_LINE + i * LINE_STEP);
  uint16_t y    = (uint16_t)(line * 24u - 4u);
  uint16_t bg   = selected ? Gold  : DarkSlate;
  uint16_t fg   = selected ? Black : White;

  gfx_lock ();
  gfx_fill_rect (ITEM_X, y, ITEM_W, ITEM_H, bg);
  gfx_text (line, 3, FONT_BIG, fg, bg, item_text[i]);
  gfx_unlock ();
}

static void draw_menu (uint32_t sel) {
  uint32_t i;
  char     best[32];

  gfx_lock ();
  gfx_clear (Black);
  gfx_fill_rect (0, 0, LCD_W, 24, DarkBlue);
  gfx_text_center (0, FONT_BIG, White, DarkBlue, "COE718 MEDIA CENTER");
  gfx_fill_rect (0, 24, LCD_W, 3, Gold);

  for (i = 0; i < APP_COUNT; i++) {
    draw_item (i, i == sel);
  }

  sprintf (best, "Snake best score: %u", (unsigned)snake_best);
  gfx_text_center (26, FONT_SMALL, Gold, Black, best);
  gfx_text_center (28, FONT_SMALL, LightGrey, Black, "UP/DOWN: choose   SELECT or RIGHT: open");
  gfx_unlock ();

  LED_Out (1u << sel);                     // LED shows the highlighted item
}

void Thread_Menu (void const *argument) {
  uint32_t sel = 0, old, key;
  osThreadId app_tid[APP_COUNT];

  (void)argument;

  app_tid[APP_GALLERY] = tid_gallery;
  app_tid[APP_AUDIO]   = tid_audio;
  app_tid[APP_SNAKE]   = tid_snake;

  draw_menu (sel);

  for (;;) {
    key = Key_Wait (osWaitForever);        // block until a joystick press
    old = sel;

    switch (key) {
      case KEY_UP:
        sel = (sel == 0u) ? (APP_COUNT - 1u) : (sel - 1u);
        break;

      case KEY_DOWN:
        sel = (sel + 1u) % APP_COUNT;
        break;

      case KEY_SELECT:
      case KEY_RIGHT:
        menu_launches++;
        Key_Flush ();                      // app starts with an empty queue
        LED_Out (0);
        osSignalSet  (app_tid[sel], SIG_APP_START);   // pass control
        osSignalWait (SIG_APP_DONE, osWaitForever);   // wait to get it back
        Key_Flush ();
        draw_menu (sel);
        break;

      default:
        break;
    }

    if (sel != old) {                      // only redraw the 2 changed rows
      draw_item (old, 0);
      draw_item (sel, 1);
      LED_Out (1u << sel);
    }
    menu_selection = sel;
  }
}
