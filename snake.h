#ifndef SNAKE_H
#define SNAKE_H

#define SNAKE_CELL         10u      // pixels per cell
#define SNAKE_COLS         32u      // 32 * 10 = 320 px
#define SNAKE_ROWS         21u      // 21 * 10 = 210 px
#define SNAKE_FIELD_Y      30u      // first pixel row of the playfield
#define SNAKE_MAX_LEN      (SNAKE_COLS * SNAKE_ROWS)

#define SNAKE_START_LEN     3u

#ifndef SNAKE_START_PERIOD_MS
#define SNAKE_START_PERIOD_MS  200u
#endif
#define SNAKE_SPEEDUP_PCT       80u
#define SNAKE_MIN_PERIOD_MS     60u
#define SNAKE_FOODS_PER_LEVEL    2u

#ifndef SNAKE_OBST_START_LEVEL
#define SNAKE_OBST_START_LEVEL   2u
#endif
#define SNAKE_OBST_PER_LEVEL     1u
#define SNAKE_OBST_MAX          16u
#define SNAKE_OBST_LEN           3u
#define SNAKE_OBST_SAFE_DIST     5u
#define SNAKE_OBST_AHEAD         8u

// Cell contents stored in the occupancy grid
#define CELL_EMPTY  0u
#define CELL_WALL   1u
#define CELL_BODY   2u
#define CELL_FOOD   3u
#define CELL_OBST   4u      // obstacle: kills like a wall

// Colours
#define SNAKE_BG_COLOR    Black
#define SNAKE_WALL_COLOR  DarkGrey
#define SNAKE_BODY_COLOR  Green
#define SNAKE_HEAD_COLOR  Yellow
#define SNAKE_FOOD_COLOR  Red
#define SNAKE_DEAD_COLOR  Magenta
#define SNAKE_OBST_COLOR  Orange

#endif
