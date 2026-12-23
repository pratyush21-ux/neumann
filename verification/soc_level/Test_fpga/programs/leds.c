// leds.c - smallest C program for the board: LD0-LD7 follow SW0-SW7.
#include "soc.h"

// start.S jumps here on a trap (illegal instruction, bus error, interrupt)
uint32_t c_trap(uint32_t cause, uint32_t epc) { (void)epc; SIG_STATUS = 0xBAD0F000u | cause; for (;;) ; }

int main(void)
{
  GPIO_INPUT_EN  = 0x00FFu;                 // gpio 7:0  = SW7..SW0
  GPIO_OUTPUT_EN = 0xFF00u;                 // gpio 15:8 = LD7..LD0
  for (;;) GPIO_OUTPUT_VAL = (GPIO_INPUT_VAL & 0xFFu) << 8;
}
