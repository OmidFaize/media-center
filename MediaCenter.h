#ifndef MEDIACENTER_H
#define MEDIACENTER_H

#include <stdint.h>
#include "cmsis_os.h"

// Key codes
// One key code is posted to the queue for every new joystick press
#define KEY_NONE     0u
#define KEY_UP       1u
#define KEY_DOWN     2u
#define KEY_LEFT     3u
#define KEY_RIGHT    4u
#define KEY_SELECT   5u

// Signal flags
#define SIG_APP_START   0x0001   // menu -> application : start running 
#define SIG_APP_DONE    0x0002   // app -> menu : I have finished
#define SIG_SNAKE_TICK  0x0004   // osTimer callback -> snake : next step

// Menu entries
#define APP_GALLERY   0u
#define APP_AUDIO     1u
#define APP_SNAKE     2u
#define APP_COUNT     3u

// RTX objects
extern osThreadId   tid_input;
extern osThreadId   tid_menu;
extern osThreadId   tid_gallery;
extern osThreadId   tid_audio;
extern osThreadId   tid_snake;

extern osMutexId    lcd_mutex_id;     // protects every GLCD_xxx call
extern osMessageQId key_queue_id;     // joystick events

// Thread functions
void Thread_Input   (void const *argument);   // input.c
void Thread_Menu    (void const *argument);   // menu.c
void Thread_Gallery (void const *argument);   // gallery.c
void Thread_Audio   (void const *argument);   // mp3player.c
void Thread_Snake   (void const *argument);   // snake.c

// Helpers (input.c)
void     Input_Init  (void);                  // joystick hardware init
uint32_t Key_Wait    (uint32_t timeout_ms);   // KEY_NONE on timeout
void     Key_Flush   (void);                  // drop stale key presses

// Helpers (mp3player.c)
void     Pot_Init      (void);                // ADC for the potentiometer
void     Audio_HW_Init (void);                // DAC, TIMER0, USB + NVIC - call before osKernelStart

// Shared state (snake.c)
extern volatile uint32_t snake_best;          // shown on the main menu

#endif
