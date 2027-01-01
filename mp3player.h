#ifndef MP3PLAYER_H
#define MP3PLAYER_H

#include <stdint.h>

#define POT_INVERT 0

uint32_t Pot_Read    (void);               // raw 12-bit ADC value 0..4095  
uint32_t Pot_Volume  (void);               // volume 0..4095 (after invert)

#endif
