#include <stdio.h>
#include "cmsis_os.h"
#include "LED.h"
#include "gfx.h"
#include "snake.h"
#include "MediaCenter.h"

// RTX timer
static void snake_tick_cb (void const *argument);
osTimerDef (snake_timer, snake_tick_cb);
static osTimerId snake_timer_id;

static void snake_tick_cb (void const *argument) {
  (void)argument;
  osSignalSet (tid_snake, SIG_SNAKE_TICK);
}

// Game state
static uint8_t  grid[SNAKE_ROWS][SNAKE_COLS];
static uint8_t  body_x[SNAKE_MAX_LEN];
static uint8_t  body_y[SNAKE_MAX_LEN];
static uint16_t head_idx, tail_idx, length;
static int8_t   dir_x, dir_y;

static uint32_t turn_buf[2];                     // pending key codes
static uint32_t turn_cnt;

static uint32_t rng_state = 0x1234567u;
static uint32_t obst_count;                      // obstacle blocks placed

/* For the debugger Watch window */
volatile uint32_t snake_score    = 0;
volatile uint32_t snake_best     = 0;
volatile uint32_t snake_level    = 1;
volatile uint32_t snake_period   = SNAKE_START_PERIOD_MS;
volatile uint32_t snake_ticks    = 0;
volatile uint32_t snake_games    = 0;
volatile uint32_t snake_obstacles = 0;

typedef enum { STEP_OK, STEP_DEAD, STEP_WIN } step_t;
typedef enum { PLAY_QUIT, PLAY_DEAD, PLAY_WIN } play_t;

// Helpers
static uint32_t rng_next (void) {
  rng_state ^= rng_state << 13;
  rng_state ^= rng_state >> 17;
  rng_state ^= rng_state << 5;
  return rng_state;
}

static uint16_t cell_px (uint32_t c) { return (uint16_t)(c * SNAKE_CELL); }
static uint16_t cell_py (uint32_t r) { return (uint16_t)(SNAKE_FIELD_Y + r * SNAKE_CELL); }

static void draw_block (uint32_t c, uint32_t r, uint16_t color) {
  gfx_fill_rect ((uint16_t)(cell_px (c) + 1u), (uint16_t)(cell_py (r) + 1u),
                 (uint16_t)(SNAKE_CELL - 2u), (uint16_t)(SNAKE_CELL - 2u), color);
}

static void erase_cell (uint32_t c, uint32_t r) {
  gfx_fill_rect (cell_px (c), cell_py (r), SNAKE_CELL, SNAKE_CELL, SNAKE_BG_COLOR);
}

static uint32_t period_for_level (uint32_t level) {
  uint32_t p = SNAKE_START_PERIOD_MS;
  while (level > 1u) {                           //  x 0.80 per level
    p = (p * SNAKE_SPEEDUP_PCT) / 100u;
    if (p <= SNAKE_MIN_PERIOD_MS) return SNAKE_MIN_PERIOD_MS;
    level--;
  }
  return p;
}

static void draw_status (void) {
  char txt[32];
  sprintf (txt, " Score %-4u Level %-3u", (unsigned)snake_score, (unsigned)snake_level);
  txt[20] = '\0';                                
  gfx_text (0, 0, FONT_BIG, White, DarkBlue, txt);
}

// Put a new apple on a random empty cell
// Returns 0 if the board is full
static int place_food (void) {
  uint32_t tries, c, r, start, i;

  for (tries = 0; tries < 64u; tries++) {        // fast path: random picks
    c = 1u + rng_next () % (SNAKE_COLS - 2u);
    r = 1u + rng_next () % (SNAKE_ROWS - 2u);
    if (grid[r][c] == CELL_EMPTY) {
      grid[r][c] = CELL_FOOD;
      draw_block (c, r, SNAKE_FOOD_COLOR);
      return 1;
    }
  }
  start = rng_next () % SNAKE_MAX_LEN;           // slow path: linear scan
  for (i = 0; i < SNAKE_MAX_LEN; i++) {
    uint32_t k = (start + i) % SNAKE_MAX_LEN;
    c = k % SNAKE_COLS;
    r = k / SNAKE_COLS;
    if (grid[r][c] == CELL_EMPTY) {
      grid[r][c] = CELL_FOOD;
      draw_block (c, r, SNAKE_FOOD_COLOR);
      return 1;
    }
  }
  return 0;
}


static int obst_cell_ok (uint32_t c, uint32_t r) {
  uint32_t hx = body_x[head_idx], hy = body_y[head_idx], dist;
  int32_t  dc, dr, k;

  if ((c < 2u) || (r < 2u) || (c > SNAKE_COLS - 3u) || (r > SNAKE_ROWS - 3u)) return 0;
  if (grid[r][c] != CELL_EMPTY) return 0;
  for (dr = -1; dr <= 1; dr++) {                 
    for (dc = -1; dc <= 1; dc++) {
      uint8_t g = grid[(int32_t)r + dr][(int32_t)c + dc];
      if ((g == CELL_OBST) || (g == CELL_WALL)) return 0;
    }
  }
  dist = ((c > hx) ? c - hx : hx - c) + ((r > hy) ? r - hy : hy - r);
  if (dist < SNAKE_OBST_SAFE_DIST) return 0;
  for (k = 1; k <= (int32_t)SNAKE_OBST_AHEAD; k++) {   
    if (((int32_t)c == (int32_t)hx + dir_x * k) && ((int32_t)r == (int32_t)hy + dir_y * k)) return 0;
  }
  return 1;
}

// Try to place up to SNAKE_OBST_PER_LEVEL new straight blocks
static void add_obstacles (void) {
  uint32_t n, tries, i, c, r, ok;
  int32_t  dx, dy;

  for (n = 0; n < SNAKE_OBST_PER_LEVEL; n++) {
    if (obst_count >= SNAKE_OBST_MAX) return;
    for (tries = 0; tries < 200u; tries++) {
      c  = 2u + rng_next () % (SNAKE_COLS - 4u);
      r  = 2u + rng_next () % (SNAKE_ROWS - 4u);
      dx = (rng_next () & 1u) ? 1 : 0;           // horizontal or vertical
      dy = 1 - dx;
      ok = 1u;
      for (i = 0; (i < SNAKE_OBST_LEN) && ok; i++) {
        ok = (uint32_t)obst_cell_ok (c + (uint32_t)(dx * (int32_t)i),
                                     r + (uint32_t)(dy * (int32_t)i));
      }
      if (ok) {
        for (i = 0; i < SNAKE_OBST_LEN; i++) {
          uint32_t oc = c + (uint32_t)(dx * (int32_t)i);
          uint32_t orow = r + (uint32_t)(dy * (int32_t)i);
          grid[orow][oc] = CELL_OBST;
          draw_block (oc, orow, SNAKE_OBST_COLOR);
        }
        obst_count++;
        snake_obstacles = obst_count;
        break;
      }
    }
  }
}

// Full redraw of the playfield from the grid (new game / after a pause)
static void redraw_field (void) {
  uint32_t r, c;
  uint16_t fy = SNAKE_FIELD_Y, fh = SNAKE_ROWS * SNAKE_CELL;

  gfx_lock ();
  gfx_fill_rect (0, fy, LCD_W, fh, SNAKE_BG_COLOR);
  gfx_fill_rect (0, fy, LCD_W, SNAKE_CELL, SNAKE_WALL_COLOR);                 //  top
  gfx_fill_rect (0, (uint16_t)(fy + fh - SNAKE_CELL), LCD_W, SNAKE_CELL,
                 SNAKE_WALL_COLOR);                                            // bottom 
  gfx_fill_rect (0, fy, SNAKE_CELL, fh, SNAKE_WALL_COLOR);                    // left
  gfx_fill_rect ((uint16_t)(LCD_W - SNAKE_CELL), fy, SNAKE_CELL, fh,
                 SNAKE_WALL_COLOR);                                            // right

  for (r = 1; r < SNAKE_ROWS - 1u; r++) {
    for (c = 1; c < SNAKE_COLS - 1u; c++) {
      if (grid[r][c] == CELL_BODY)      draw_block (c, r, SNAKE_BODY_COLOR);
      else if (grid[r][c] == CELL_FOOD) draw_block (c, r, SNAKE_FOOD_COLOR);
      else if (grid[r][c] == CELL_WALL) draw_block (c, r, SNAKE_WALL_COLOR);
      else if (grid[r][c] == CELL_OBST) draw_block (c, r, SNAKE_OBST_COLOR);
    }
  }
  draw_block (body_x[head_idx], body_y[head_idx], SNAKE_HEAD_COLOR);
  gfx_unlock ();
}

static void new_game (void) {
  uint32_t r, c, i;

  rng_state ^= osKernelSysTick () | 1u;          
  if (rng_state == 0u) rng_state = 0x1234567u;

  for (r = 0; r < SNAKE_ROWS; r++) {
    for (c = 0; c < SNAKE_COLS; c++) {
      grid[r][c] = ((r == 0u) || (c == 0u) || (r == SNAKE_ROWS - 1u) ||
                    (c == SNAKE_COLS - 1u)) ? CELL_WALL : CELL_EMPTY;
    }
  }

  // snake starts in the middle, moving right, tail -> head = left -> right
  length   = 0;
  tail_idx = 0;
  for (i = 0; i < SNAKE_START_LEN; i++) {
    head_idx = (uint16_t)i;
    body_x[i] = (uint8_t)(SNAKE_COLS / 2u - SNAKE_START_LEN + i);
    body_y[i] = (uint8_t)(SNAKE_ROWS / 2u);
    grid[body_y[i]][body_x[i]] = CELL_BODY;
    length++;
  }
  dir_x = 1; dir_y = 0;
  turn_cnt = 0;
  obst_count = 0;
  snake_obstacles = 0;

  snake_score  = 0;
  snake_level  = 1;
  snake_period = period_for_level (1);
  snake_games++;

  gfx_lock ();
  gfx_clear (Black);
  draw_status ();
  gfx_fill_rect (0, 24, LCD_W, 3, Gold);
  redraw_field ();
  place_food ();
  gfx_unlock ();
  LED_Out (0);
}

// Remembers a steering key
// Ignores it if it is the current direction or a 180 degree reversal of the last accepted direction
static void queue_turn (uint32_t key) {
  int8_t lx = dir_x, ly = dir_y, nx = 0, ny = 0;

  switch (key) {
    case KEY_UP:    ny = -1; break;
    case KEY_DOWN:  ny =  1; break;
    case KEY_LEFT:  nx = -1; break;
    case KEY_RIGHT: nx =  1; break;
    default: return;
  }
  if (turn_cnt > 0u) {                           
    switch (turn_buf[turn_cnt - 1u]) {
      case KEY_UP:    lx =  0; ly = -1; break;
      case KEY_DOWN:  lx =  0; ly =  1; break;
      case KEY_LEFT:  lx = -1; ly =  0; break;
      default:        lx =  1; ly =  0; break;
    }
  }
  if ((nx == lx && ny == ly) || (nx == -lx && ny == -ly)) return;
  if (turn_cnt < 2u) turn_buf[turn_cnt++] = key;
}

static void apply_turn (void) {
  if (turn_cnt == 0u) return;
  switch (turn_buf[0]) {
    case KEY_UP:    dir_x =  0; dir_y = -1; break;
    case KEY_DOWN:  dir_x =  0; dir_y =  1; break;
    case KEY_LEFT:  dir_x = -1; dir_y =  0; break;
    case KEY_RIGHT: dir_x =  1; dir_y =  0; break;
    default: break;
  }
  turn_buf[0] = turn_buf[1];
  turn_cnt--;
}

// Advance the snake one cell
// Only the old tail and the new head change
static step_t step (void) {
  uint32_t hx = body_x[head_idx], hy = body_y[head_idx];
  uint32_t nx, ny;
  uint8_t  target;
  int      grow;

  apply_turn ();
  nx = (uint32_t)((int32_t)hx + dir_x);
  ny = (uint32_t)((int32_t)hy + dir_y);
  target = grid[ny][nx];                         // walls keep nx/ny in range
  grow   = (target == CELL_FOOD);

  if (!grow) {                                   // tail moves away first, so chasing your own tail is allowed
    uint32_t tx = body_x[tail_idx];              
    uint32_t ty = body_y[tail_idx];              
    grid[ty][tx] = CELL_EMPTY;
    erase_cell (tx, ty);
    tail_idx = (uint16_t)((tail_idx + 1u) % SNAKE_MAX_LEN);
    length--;
  }

  if ((grid[ny][nx] == CELL_WALL) || (grid[ny][nx] == CELL_BODY) ||
      (grid[ny][nx] == CELL_OBST)) {
    draw_block (hx, hy, SNAKE_DEAD_COLOR);       // show where it crashed
    return STEP_DEAD;
  }

  draw_block (hx, hy, SNAKE_BODY_COLOR);         // old head becomes body
  head_idx = (uint16_t)((head_idx + 1u) % SNAKE_MAX_LEN);
  body_x[head_idx] = (uint8_t)nx;
  body_y[head_idx] = (uint8_t)ny;
  grid[ny][nx] = CELL_BODY;
  length++;
  draw_block (nx, ny, SNAKE_HEAD_COLOR);

  if (grow) {
    snake_score++;
    LED_Out (snake_score & 0xFFu);               // score in binary on LEDs
    if ((snake_score % SNAKE_FOODS_PER_LEVEL) == 0u) {
      snake_level++;
      snake_period = period_for_level (snake_level);
      /* RTX 4: osTimerStart() on a RUNNING periodic timer only changes the
         next expiry - the reload value stays the old period.  Stopping it
         first makes osTimerStart() load the new period as the reload.     */
      osTimerStop  (snake_timer_id);
      osTimerStart (snake_timer_id, snake_period);   // speed up
      if (snake_level >= SNAKE_OBST_START_LEVEL) {
        add_obstacles ();                        // more obstacles
      }
    }
    draw_status ();
    if (!place_food ()) return STEP_WIN;         // board completely full
  }
  return STEP_OK;
}

// Overlays
#define BOX_X   40u
#define BOX_Y   88u
#define BOX_W  240u
#define BOX_H   72u

static void draw_box (const char *title, const char *line1, const char *line2) {
  gfx_lock ();
  gfx_fill_rect (BOX_X, BOX_Y, BOX_W, BOX_H, DarkBlue);
  gfx_frame_rect (BOX_X, BOX_Y, BOX_W, BOX_H, 2, Gold);
  gfx_text_center (4,  FONT_BIG,   Yellow,    DarkBlue, title);   // y = 96
  gfx_text_center (16, FONT_SMALL, White,     DarkBlue, line1);   // y = 128
  gfx_text_center (18, FONT_SMALL, LightGrey, DarkBlue, line2);   // y = 144
  gfx_unlock ();
}

// Wait for SELECT (returns 1) or LEFT (returns 0) and other keys are ignored
static int wait_select_or_left (void) {
  uint32_t key;
  for (;;) {
    key = Key_Wait (osWaitForever);
    if (key == KEY_SELECT) return 1;
    if (key == KEY_LEFT)   return 0;
  }
}

// Returns 1 = resume, 0 = quit to menu
static int pause_screen (void) {
  int resume;
  draw_box ("PAUSED", "Take a break!", "SELECT: resume    LEFT: quit to menu");
  resume = wait_select_or_left ();
  if (resume) {
    redraw_field ();                             // remove the overlay
  }
  return resume;
}

// Returns 1 = play again, 0 = back to menu
static int game_over_screen (play_t why) {
  char line[48];

  if (snake_score > snake_best) snake_best = snake_score;
  sprintf (line, "Score %u   Best %u   Level %u",
           (unsigned)snake_score, (unsigned)snake_best, (unsigned)snake_level);
  osDelay (600);                                 // let the player see crash
  draw_box ((why == PLAY_WIN) ? "YOU WIN!" : "GAME OVER", line,
            "SELECT: play again    LEFT: menu");
  Key_Flush ();                                  // ignore steering presses
  return wait_select_or_left ();
}

// Game loop
static play_t play (void) {
  uint32_t key;
  step_t   s;
  int      paused;

  osSignalClear (tid_snake, SIG_SNAKE_TICK);
  osTimerStart  (snake_timer_id, snake_period);

  for (;;) {
    osSignalWait (SIG_SNAKE_TICK, osWaitForever);   // periodic release
    snake_ticks++;

    paused = 0;
    while ((key = Key_Wait (0)) != KEY_NONE) {      // non-blocking read
      if (key == KEY_SELECT) {
        osTimerStop (snake_timer_id);
        if (!pause_screen ()) return PLAY_QUIT;
        Key_Flush ();
        osSignalClear (tid_snake, SIG_SNAKE_TICK);
        osTimerStart  (snake_timer_id, snake_period);
        paused = 1;
        break;
      }
      queue_turn (key);
    }
    if (paused) continue;                           // wait one full tick

    s = step ();
    if (s != STEP_OK) {
      osTimerStop (snake_timer_id);
      return (s == STEP_WIN) ? PLAY_WIN : PLAY_DEAD;
    }
  }
}

static void run_snake (void) {
  play_t result;

  for (;;) {
    Key_Flush ();
    new_game ();
    result = play ();
    if (result == PLAY_QUIT) break;
    if (!game_over_screen (result)) break;
  }
  osTimerStop (snake_timer_id);
  LED_Out (0);
}

void Thread_Snake (void const *argument) {
  (void)argument;
  snake_timer_id = osTimerCreate (osTimer (snake_timer), osTimerPeriodic, NULL);

  for (;;) {
    osSignalWait (SIG_APP_START, osWaitForever);
    run_snake ();
    osSignalSet (tid_menu, SIG_APP_DONE);
  }
}
