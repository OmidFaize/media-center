#include <stdio.h>
#include "LPC17xx.h"
#include "cmsis_os.h"
#include "LED.h"
#include "gfx.h"

#include "type.h"                          // USBAudio example headers
#include "usb.h"
#include "usbcfg.h"
#include "usbhw.h"
#include "usbcore.h"
#include "usbaudio.h"

#include "mp3player.h"
#include "MediaCenter.h"

// Registers
#define ADC_CR    (*(volatile uint32_t *)0x40034000UL)   // A/D control
#define ADC_GDR   (*(volatile uint32_t *)0x40034004UL)   // A/D global data
#define DAC_CR    (*(volatile uint32_t *)0x4008C000UL)   // D/A converter
#define T0_IR     (*(volatile uint32_t *)0x40004000UL)   // TIMER0 interrupt
#define T0_TCR    (*(volatile uint32_t *)0x40004004UL)   // TIMER0 control
#define T0_MCR    (*(volatile uint32_t *)0x40004014UL)   // TIMER0 match ctl
#define T0_MR0    (*(volatile uint32_t *)0x40004018UL)   // TIMER0 match 0
#define USB_DEVINTEN (*(volatile uint32_t *)0x5000C204UL) // USB dev int en
#define USB_DMAINTEN (*(volatile uint32_t *)0x5000C294UL) // USB DMA int en

#define ADC_SEL_CH2    (1UL << 2)          // AD0.2 = potentiometer
#define ADC_CLKDIV     (4UL << 8)          // 25 MHz / 5 = 5 MHz (< 13 MHz)
#define ADC_PDN        (1UL << 21)         // ADC powered / operational
#define ADC_START_NOW  (1UL << 24)
#define ADC_START_MSK  (7UL << 24)
#define ADC_DONE       (1UL << 31)

#define DAC_MID        0x8000u             // speaker idle (mid-scale)

#define VOL_REFRESH_MS   100u              // how often the screen updates
#define VOL_HYSTERESIS    24u              

// Globals used by the USB stack
uint8_t   Mute;                            // set by the PC (mute control)
uint32_t  Volume;                          // VolCur (PC) x pot level
uint32_t *InfoBuf = (uint32_t *)(DMA_BUF_ADR);            // in USB RAM
short    *DataBuf = (short *)(DMA_BUF_ADR + 4 * P_C);     // in USB RAM
uint16_t  DataOut;                         // sample read index  (TIMER0)
uint16_t  DataIn;                          // sample write index (USB DMA)
uint8_t   DataRun;                         // 1 = audio stream is running

// Thread <-> ISR
static volatile uint32_t pot_level = 0;    // 0..255, written by the thread
static volatile uint32_t vu_level  = 0;    // 0..7, written by TIMER0 ISR


volatile uint32_t audio_pot_raw   = 0;
volatile uint32_t audio_volume    = 0;     // 0..4095
volatile uint32_t audio_isr_count = 0;     // TIMER0 interrupts (32 kHz)
volatile uint32_t audio_sessions  = 0;     // times the player was opened

// Potentiometer
void Pot_Init (void) {
  LPC_SC->PCONP       |=  (1UL << 12);     // power the ADC
  LPC_PINCON->PINSEL1 &= ~(3UL << 18);     // P0.25 ... ... = AD0.2 (function 01)
  LPC_PINCON->PINSEL1 |=  (1UL << 18);      
  ADC_CR = ADC_SEL_CH2 | ADC_CLKDIV | ADC_PDN;
}

uint32_t Pot_Read (void) {
  uint32_t val;

  ADC_CR = (ADC_CR & ~ADC_START_MSK) | ADC_START_NOW;   // start conversion
  do {
    val = ADC_GDR;                         
  } while ((val & ADC_DONE) == 0u);
  ADC_CR &= ~ADC_START_MSK;               
  return (val >> 4) & 0xFFFu;             
}

uint32_t Pot_Volume (void) {
  uint32_t raw = Pot_Read ();
  audio_pot_raw = raw;
#if POT_INVERT
  return 4095u - raw;
#else
  return raw;
#endif
}

// Interrupts
void TIMER0_IRQHandler (void) {
  static uint32_t tick = 0;
  static uint32_t vum  = 0;                // VU meter accumulator
  long     val;
  uint32_t cnt;

  if (DataRun) {                           // audio stream is running
    val = DataBuf[DataOut];                // next sample
    cnt = (DataIn - DataOut) & (B_S - 1);  // samples waiting in the buffer
    if (cnt == (B_S - P_C * P_S)) {        // buffer nearly full: skip one
      DataOut++;
    }
    if (cnt > (P_C * P_S)) {               // enough data: advance
      DataOut++;
    }
    DataOut &= B_S - 1;
    if (val < 0) vum -= val;               // accumulate |sample|
    else         vum += val;
    val  *= (long)Volume;                  // apply volume
    val >>= 16;
    val  += 0x8000;                        // bias to unsigned DAC range
    val  &= 0xFFFF;
  } else {
    val = DAC_MID;
  }
  if (Mute) {
    val = DAC_MID;
  }
  DAC_CR = (uint32_t)val & 0xFFC0u;        // 10-bit DAC value, bits 15..6

  if ((tick++ & 0x03FFu) == 0u) {          // every 1024 samples (32 ms)
    Volume   = (VolCur == 0x8000u) ? 0u : (uint32_t)VolCur * pot_level;
    cnt      = vum >> 20;                  // scale accumulated level
    vum      = 0;
    vu_level = (cnt > 7u) ? 7u : cnt;
  }
  audio_isr_count++;
  T0_IR = 1;                               // clear MR0 interrupt flag
}

// Audio_HW_Init - called ONCE from main() before osKernelStart()
void Audio_HW_Init (void) {
  uint32_t pclk;

  LPC_PINCON->PINSEL1 &= ~(3UL << 20);     // P0.26 ... = AOUT (DAC, function 10)
  LPC_PINCON->PINSEL1 |=  (2UL << 20);     
  DAC_CR = DAC_MID;

  LPC_SC->PCONP |= (1UL << 1);             // power TIMER0
  switch ((LPC_SC->PCLKSEL0 >> 2) & 0x03u) {   // TIMER0 peripheral clock
    case 0x01: pclk = SystemCoreClock;      break;
    case 0x02: pclk = SystemCoreClock / 2u; break;
    case 0x03: pclk = SystemCoreClock / 8u; break;
    default:   pclk = SystemCoreClock / 4u; break;
  }
  T0_TCR = 2u;                             
  T0_MR0 = pclk / DATA_FREQ - 1u;          
  T0_MCR = 3u;                             
  T0_IR  = 0x3Fu;
  T0_TCR = 0u;                             
  NVIC_EnableIRQ (TIMER0_IRQn);

  USB_Init ();                             
}

// USB connect / disconnect
static void usb_connect_safe (uint32_t con) {
  uint32_t dev = USB_DEVINTEN;
  uint32_t dma = USB_DMAINTEN;

  USB_DEVINTEN = 0;
  USB_DMAINTEN = 0;
  USB_Connect (con);
  USB_DMAINTEN = dma;
  USB_DEVINTEN = dev;
}

static void audio_usb_start (void) {
  pot_level = Pot_Volume () >> 4;          // 0..255, like the example
  Volume    = (uint32_t)VolCur * pot_level;
  vu_level  = 0;
  T0_TCR    = 2u;                          // reset counter ... and start the 32 kHz timer
  T0_TCR    = 1u;                          
  usb_connect_safe (TRUE);                 // PC now sees a USB speaker
}

static void audio_usb_stop (void) {
  usb_connect_safe (FALSE);                // PC sees the speaker unplugged
  T0_TCR  = 0u;                            // stop the sample timer
  T0_IR   = 0x3Fu;
  DataRun = 0;
  DAC_CR  = DAC_MID;                       // speaker silent
}

// Screen
#define BAR_X     40u
#define BAR_Y    176u
#define BAR_W    240u
#define BAR_H     18u

static void draw_waves (int active) {
  uint16_t i, c = active ? Gold : DarkGrey;
  gfx_lock ();
  for (i = 0; i < 3; i++) {
    gfx_fill_rect ((uint16_t)(165 + i * 12), (uint16_t)(65 - i * 8), 4,
                   (uint16_t)(40 + i * 16), c);
  }
  gfx_unlock ();
}

static void draw_speaker (uint16_t x, uint16_t y) {
  uint16_t i;
  gfx_lock ();
  gfx_fill_rect (x, (uint16_t)(y + 20), 20, 30, LightGrey);           
  for (i = 0; i < 20; i++) {                                          
    gfx_fill_rect ((uint16_t)(x + 20 + i), (uint16_t)(y + 20 - i), 1,
                   (uint16_t)(30 + 2 * i), LightGrey);
  }
  gfx_unlock ();
}

static void draw_volume (uint32_t vol) {
  char txt[24];
  uint32_t pct = (vol * 100u + 2047u) / 4095u;

  sprintf (txt, "Volume: %3u%%", (unsigned)pct);
  gfx_lock ();
  gfx_text_center (6, FONT_BIG, White, Black, txt);
  gfx_bar (BAR_X, BAR_Y, BAR_W, BAR_H, Green, DarkSlate, (vol * 1024u) / 4095u);
  gfx_unlock ();
}

static void draw_status (int streaming) {
  if (streaming) {
    gfx_text_center (25, FONT_SMALL, Green,  Black, "        Streaming audio from the PC        ");
  } else {
    gfx_text_center (25, FONT_SMALL, Orange, Black, "Play a song on the PC (NXP LPC17xx Speaker)");
  }
  draw_waves (streaming);
}

static void draw_splash (void) {
  gfx_lock ();
  gfx_clear (Black);
  gfx_fill_rect (0, 0, LCD_W, 24, DarkBlue);
  gfx_text_center (0, FONT_BIG, White, DarkBlue, "MP3 PLAYER");
  gfx_fill_rect (0, 24, LCD_W, 3, Gold);
  draw_speaker (115, 50);
  gfx_frame_rect ((uint16_t)(BAR_X - 3), (uint16_t)(BAR_Y - 3),
                  (uint16_t)(BAR_W + 6), (uint16_t)(BAR_H + 6), 1, White);
  gfx_text_center (28, FONT_SMALL, LightGrey, Black, "Turn the pot to set volume   SELECT: menu");
  gfx_unlock ();
}

// Application
static void run_audio (void) {
  uint32_t key, vol, shown, leds;
  int      streaming, shown_streaming;

  audio_sessions++;
  draw_splash ();
  audio_usb_start ();                      // connect on entry

  shown = Pot_Volume ();
  draw_volume (shown);
  shown_streaming = DataRun ? 1 : 0;
  draw_status (shown_streaming);

  for (;;) {
    key = Key_Wait (VOL_REFRESH_MS);       // timeout doubles as 100 ms tick
    if ((key == KEY_SELECT) || (key == KEY_LEFT)) {
      break;
    }

    vol = Pot_Volume ();
    audio_volume = vol;
    pot_level    = vol >> 4;               // hand the new level to the ISR
    if ((vol > shown + VOL_HYSTERESIS) || (shown > vol + VOL_HYSTERESIS) ||
        ((vol == 0u) && (shown != 0u)) || ((vol == 4095u) && (shown != 4095u))) {
      shown = vol;
      draw_volume (shown);
    }

    streaming = DataRun ? 1 : 0;
    if (streaming != shown_streaming) {
      shown_streaming = streaming;
      draw_status (streaming);
    }

    // LEDs: music level (VU meter) while streaming, else the volume
    leds = streaming ? (vu_level + 1u) : ((vol * 9u) / 4096u);
    LED_Out ((1u << leds) - 1u);
  }

  audio_usb_stop ();
  LED_Out (0);
}

void Thread_Audio (void const *argument) {
  (void)argument;
  for (;;) {
    osSignalWait (SIG_APP_START, osWaitForever);
    run_audio ();
    osSignalSet (tid_menu, SIG_APP_DONE);
  }
}
