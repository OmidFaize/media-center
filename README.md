# Embedded Media Center on ARM Cortex-M3

A media center for the Keil MCB1700 (NXP LPC1768), written in C on the Keil RTX real-time kernel. A joystick-driven LCD menu launches three applications: a photo gallery, a USB audio player that turns the board into a speaker for a PC, and a Snake game that gets harder as you score.

The project runs five pre-emptive threads, two interrupt handlers and a USB DMA stream using 13.9 KB of main SRAM. Every feature was tested on the physical board and shown in a live demonstration.

| | |
|---|---|
| **Hardware** | NXP LPC1768 (ARM Cortex-M3, 100 MHz, 512 KB flash, 64 KB SRAM), 320 x 240 LCD, joystick, potentiometer, 8 LEDs, speaker |
| **Peripherals** | GPIO, SPI (SSP1), 12-bit ADC, 10-bit DAC, TIMER0, USB device with DMA, NVIC |
| **RTOS** | Keil RTX 4.82 (CMSIS-RTOS v1): threads, signals, mutex, message queue, software timer |
| **Tools** | C, Keil uVision 5, ARM Compiler 5.06, ULINK2 debugger over SWD |

**Contents:** [Demo](#demo) | [Architecture](#architecture) | [USB audio](#usb-audio-path) | [Snake](#snake-game-loop) | [Debugging](#problems-solved) | [Results](#results) | [Build and run](#build-and-run) | [Source layout](#source-layout)

## Demo

Click any figure to open it at full size.

**Main menu.** Up and down move the highlight, select opens the application, and an LED tracks the highlighted item.

<p align="center">
  <a href="docs/images/06-main-menu.png"><img src="docs/images/06-main-menu.png" alt="Three photos of the board showing the main menu with Photo Gallery, MP3 Player and Snake highlighted in turn"></a>
</p>

**Photo gallery.** Left and right browse three RGB565 bitmaps stored in flash, with wrap-around.

<p align="center">
  <a href="docs/images/07-photo-gallery.png"><img src="docs/images/07-photo-gallery.png" alt="Three photos of the board showing gallery pictures 1/3 Apple, 2/3 Saul and 3/3 Red Bird"></a>
</p>

**Audio player and Snake.** The knob sets the volume. Snake has pause, game-over and replay screens, and keeps a best score.

<p align="center">
  <a href="docs/images/08-audio-player-and-snake.png"><img src="docs/images/08-audio-player-and-snake.png" alt="Three photos of the board showing the audio player volume screen, a Snake game in progress and the Snake game over screen"></a>
</p>

## Architecture

<p align="center">
  <a href="docs/images/01-hardware-block-diagram.png"><img src="docs/images/01-hardware-block-diagram.png" alt="Hardware block diagram: LPC1768 connected to the joystick, LEDs, potentiometer, LCD, speaker, PC and ULINK2 debugger"></a>
</p>

Each application is its own thread. Only one of them owns the screen and the joystick at a time, and the others stay blocked and use no CPU.

<p align="center">
  <a href="docs/images/02-software-architecture.png"><img src="docs/images/02-software-architecture.png" alt="Software architecture diagram: input thread, key queue, menu and application threads, LCD mutex, and the USB and TIMER0 interrupts"></a>
</p>

| Thread | Priority | Woken by | Job |
|---|---|---|---|
| `Thread_Input` | Above normal | Every 20 ms | Debounces the joystick and queues one event per press |
| `Thread_Menu` | Normal | Key event | Draws the menu and launches applications |
| `Thread_Gallery` | Normal | Start signal, key event | Photo gallery |
| `Thread_Audio` | Normal | Start signal, key event or 100 ms timeout | Volume, status screen, USB connect and disconnect |
| `Thread_Snake` | Normal | Start signal, timer tick | Snake game |

**Design decisions**

- **Input has the highest application priority.** It has the shortest period, so a slow screen redraw never delays a joystick reading. This follows the rate-monotonic rule.
- **Key presses go through a message queue, not a signal.** A signal flag cannot count, so two presses during a redraw would merge into one. The queue holds up to 16 in order.
- **Every LCD call takes a mutex.** The LCD driver keeps its colours in global variables and is not thread-safe. The RTX mutex also provides priority inheritance.
- **Interrupt handlers make no RTOS calls.** The audio timing depends only on the hardware timer, not on the scheduler.

The menu hands control to an application and gets it back through two signals. The key queue is emptied on both sides, so a press meant for one screen never reaches the next.

<p align="center">
  <a href="docs/images/03-signal-handshake.png"><img src="docs/images/03-signal-handshake.png" alt="Sequence diagram of the SIG_APP_START and SIG_APP_DONE handshake between the menu and an application thread"></a>
</p>

## USB audio path

When the player opens, the board connects to the PC as a USB speaker. The PC decodes the MP3 or video and streams uncompressed 16-bit, 32 kHz mono samples. The board does not decode MP3 files itself.

<p align="center">
  <a href="docs/images/04-usb-audio-path.png"><img src="docs/images/04-usb-audio-path.png" alt="Audio data path from the PC through the USB endpoint, DMA and ring buffer to the TIMER0 interrupt, DAC and speaker"></a>
</p>

- **Transfer:** DMA copies 32 samples per 1 ms USB frame into a 1024-sample ring buffer.
- **Playback:** a TIMER0 interrupt fires every 31.25 us, scales one sample by the volume and writes it to the DAC. The timer's actual rate is 32,010 Hz, within 0.03% of the 32 kHz target.
- **Clock drift:** the PC and the board run from separate clocks. The handler skips a sample when the buffer is nearly full and repeats one when it is nearly empty.
- **Volume:** the Windows volume setting is multiplied by the knob position. The thread reads the ADC, which keeps the conversion wait out of the 32 kHz interrupt.
- **LEDs:** they act as a level meter while music plays and show the volume otherwise.

## Snake game loop

A periodic RTX timer wakes the thread once per move, and the thread sleeps the rest of the time.

<p align="center">
  <a href="docs/images/05-snake-game-loop.png"><img src="docs/images/05-snake-game-loop.png" alt="Flowchart of the Snake game loop, one pass per timer tick"></a>
</p>

- **Difficulty:** every two apples the move period drops by 20%, from 200 ms to a floor of 60 ms (5 to 16.7 moves per second), and a three-cell obstacle appears at random.
- **Fair obstacles:** a block is always at least five cells from the snake's head, never in the eight cells straight ahead, and never touches a wall or another block.
- **Data structures:** a 32 x 21 grid makes each collision check a single array lookup. The body is a ring buffer, so a move adds a head and removes a tail without shifting anything.
- **Drawing:** a normal move redraws three 10 x 10 pixel cells instead of the whole 320 x 240 screen.
- **Steering:** a two-entry buffer keeps quick double turns in order and ignores reversals.

## Problems solved

| Symptom | Cause | Fix |
|---|---|---|
| Board froze at start-up once USB was added: black LCD, no menu | The supplied USB interrupt handler never cleared its 1 ms frame flag, so it re-entered forever and starved every thread. LED checkpoints in the start-up code narrowed down where it stalled. | Clear `FRAME_INT` in `usbhw.c`, a one-line change |
| Snake levelled up but never got faster | In RTX 4, calling `osTimerStart()` on a running periodic timer changes only the next expiry, then the old period returns | Call `osTimerStop()` first |
| Linker reported undefined `USB_Req...` symbols | The USB stack's `__inline` functions have no external definition under C99 rules | Compile in C90 mode |
| ADC and DAC register names did not match between headers | The supplied header defines aliases at the wrong offsets | Access those registers by absolute address |

## Results

| Measurement | Value |
|---|---|
| Build | 0 errors, 0 warnings |
| Flash | 222.7 KB of 512 KB (43%), of which 193.3 KB is the three pictures |
| Main SRAM | 13.9 KB of 32 KB (43%); the audio buffer sits in the separate USB RAM bank |
| Deepest thread stack (Keil static analysis) | 352 bytes of 1 KB |
| Functional tests on the board | All 9 passed, including repeated switching between applications |

**Current limits:** the best score is held in RAM and clears on reset, pictures are compiled into flash, and audio is mono.

## Build and run

**You need** an MCB1700 board, a ULINK2 (or compatible) debugger, a second USB cable to the PC, and Keil MDK 5 with ARM Compiler 5.06 and the packs `ARM.CMSIS.5.7.0` and `Keil.LPC1700_DFP.2.6.0`.

1. On the board, set the USB jumpers to **DEVICE**, close **VBUS**, and remove the **RST** and **ISP** jumpers.
2. Open `MediaCenter.uvprojx` in uVision, then build (F7) and download (F8).
3. Press **RESET**. The menu appears on the LCD.
4. For audio, open the MP3 Player on the board, select it as the Windows output device, and play anything on the PC.

The project file already holds the required settings: C99 mode off, MicroLIB on, and `DMA.sct` as the scatter file, which reserves USB RAM for the DMA.

| Screen | Controls |
|---|---|
| Menu | Up / Down to move, Select or Right to open |
| Gallery | Left / Right to browse, Select to exit |
| Audio player | Knob for volume (counter-clockwise is louder), Select or Left to exit |
| Snake | Joystick to steer, Select to pause, Left to quit from the pause screen |

## Source layout

About 1,300 lines of C were written for this project, not counting picture data. The low-level drivers and USB stack come from Keil.

| Files | Purpose | Origin |
|---|---|---|
| `main.c`, `MediaCenter.h` | Start-up, RTX objects, shared definitions | Project |
| `input.c` | Joystick thread and key queue | Project |
| `menu.c` | Main menu and application hand-off | Project |
| `gallery.c`, `images.h`, `img_*.c` | Photo gallery and RGB565 picture data | Project |
| `mp3player.c`, `mp3player.h` | Audio thread, TIMER0 interrupt, ADC, DAC, USB connect and disconnect | Project, playback interrupt adapted from Keil USBAudio |
| `snake.c`, `snake.h` | Snake game | Project |
| `gfx.c`, `gfx.h` | Mutex-protected drawing layer | Project |
| `usbhw.c` | USB hardware layer | Keil USBAudio example, one-line fix |
| `usbcore.c`, `usbuser.c`, `usbdesc.c`, `adcuser.c`, USB headers, `DMA.sct` | USB device and audio class stack | Keil USBAudio example, unmodified |
| `GLCD_SPI_LPC1700.c`, `KBD.c`, `LED.c`, fonts | LCD, joystick and LED drivers | Course lab files, unmodified |
| `RTE/` | RTX configuration and device start-up | Keil packs, settings adjusted |

Keil, ARM and course files keep their original copyright and licence terms.