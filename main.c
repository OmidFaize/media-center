/*----------------------------------------------------------------------------
 *   Thread          Priority              Role
 *   -------------   -------------------   ---------------------------------
 *   Thread_Input    osPriorityAboveNormal polls joystick every 20 ms, posts
 *                                         key codes into key_queue
 *   Thread_Menu     osPriorityNormal      main menu, starts/waits for apps
 *   Thread_Gallery  osPriorityNormal      photo gallery          (app 0)
 *   Thread_Audio    osPriorityNormal      MP3 player (USB audio) (app 1)
 *   Thread_Snake    osPriorityNormal      Snake game             (app 2)
 *   osTimerThread   High (RTX internal)   runs the Snake tick callback
 *   TIMER0 / USB    interrupts (no RTX calls) - 32 kHz audio + USB stack
 ----------------------------------------------------------------------------*/
#include "LPC17xx.h"
#include "cmsis_os.h"
#include "GLCD.h"
#include "LED.h"
#include "MediaCenter.h"

// RTX objects
osThreadDef (Thread_Input,   osPriorityAboveNormal, 1, 0);
osThreadDef (Thread_Menu,    osPriorityNormal,      1, 0);
osThreadDef (Thread_Gallery, osPriorityNormal,      1, 0);
osThreadDef (Thread_Audio,   osPriorityNormal,      1, 0);
osThreadDef (Thread_Snake,   osPriorityNormal,      1, 0);

osThreadId tid_input;
osThreadId tid_menu;
osThreadId tid_gallery;
osThreadId tid_audio;
osThreadId tid_snake;

osMutexDef (lcd_mutex);
osMutexId  lcd_mutex_id;

osMessageQDef (key_queue, 16, uint32_t);   // 16 un-read key presses
osMessageQId  key_queue_id;

#define SIG_PARK  0x8000

// Main
int main (void) {


  LED_Init   ();
  LED_Out    (0);
  Input_Init ();                           // joystick
  Pot_Init   ();                           // potentiometer on AD0.2
  Audio_HW_Init ();                        // DAC, TIMER0, USB

  GLCD_Init  ();

  osKernelInitialize ();                   // initialise CMSIS-RTOS (RTX)

  // RTX objects
  lcd_mutex_id = osMutexCreate   (osMutex (lcd_mutex));
  key_queue_id = osMessageCreate (osMessageQ (key_queue), NULL);

  // Threads
  tid_gallery = osThreadCreate (osThread (Thread_Gallery), NULL);
  tid_audio   = osThreadCreate (osThread (Thread_Audio),   NULL);
  tid_snake   = osThreadCreate (osThread (Thread_Snake),   NULL);
  tid_menu    = osThreadCreate (osThread (Thread_Menu),    NULL);
  tid_input   = osThreadCreate (osThread (Thread_Input),   NULL);

  if (!lcd_mutex_id || !key_queue_id || !tid_gallery || !tid_audio ||
      !tid_snake    || !tid_menu     || !tid_input) {

    LED_Out (0xFF);
    for (;;) { }
  }

  osKernelStart ();                        // start thread execution

  // Makes main() just another thread with nothing left to do
  for (;;) {
    osSignalWait (SIG_PARK, osWaitForever);
  }
}
