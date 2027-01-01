#include "LPC17xx.h"
#include "cmsis_os.h"
#include "KBD.h"
#include "MediaCenter.h"

#define INPUT_PERIOD_MS   20u

static const struct { uint32_t bit; uint32_t key; } key_map[] = {
  { KBD_UP,     KEY_UP     },
  { KBD_DOWN,   KEY_DOWN   },
  { KBD_LEFT,   KEY_LEFT   },
  { KBD_RIGHT,  KEY_RIGHT  },
  { KBD_SELECT, KEY_SELECT },
};
#define KEY_MAP_LEN  (sizeof (key_map) / sizeof (key_map[0]))


volatile uint32_t input_presses = 0;     // total key presses posted
volatile uint32_t input_dropped = 0;     // presses lost because queue full

void Input_Init (void) {
  KBD_Init ();                           // P1.20, P1.23..26 as inputs
}

void Thread_Input (void const *argument) {
  uint32_t raw, last_raw = 0, stable = 0, prev_stable = 0, pressed;
  uint32_t i;

  (void)argument;

  for (;;) {
    raw = get_button ();                 // 1 = pressed (KBD.c inverts)

    if (raw == last_raw) {               // same for 2 samples = debounced 
      stable = raw;
    }
    last_raw = raw;

    pressed     = stable & ~prev_stable; // bits that just became pressed
    prev_stable = stable;

    for (i = 0; i < KEY_MAP_LEN; i++) {
      if (pressed & key_map[i].bit) {
        if (osMessagePut (key_queue_id, key_map[i].key, 0) == osOK) {
          input_presses++;
        } else {
          input_dropped++;
        }
      }
    }

    osDelay (INPUT_PERIOD_MS);           // periodic release, 20 ms
  }
}

// Wait up to timeout_ms for a key  
// Returns KEY_NONE on timeout
uint32_t Key_Wait (uint32_t timeout_ms) {
  osEvent evt = osMessageGet (key_queue_id, timeout_ms);
  if (evt.status == osEventMessage) {
    return evt.value.v;
  }
  return KEY_NONE;
}

// Throws away any presses that are still waiting in the queue
void Key_Flush (void) {
  while (Key_Wait (0) != KEY_NONE) { }
}
