// mem.c - memory and bus data/address toggles: every data bit and every address bit both ways.
//
// Areas tested (the program itself runs from IRAM below 0x8000_2000; results / stack sit at
// the top of DRAM): IRAM 0x8000_2000..0x8000_3FFF (8 KB), DRAM 0x8001_0100..0x8001_17FF.
//
// Results (RESULT[i], golden/mem.golden):
//  [0] IRAM walking 1 / walking 0 on one word, 64 patterns: mismatches 0
//  [1] DRAM walking 1 / walking 0: mismatches 0
//  [2] IRAM address-in-data (each word = its address, then its inverse): mismatches 0
//  [3] DRAM address-in-data: mismatches 0
//  [4] byte and halfword stores into every lane, read back as words: mismatches 0
//  [5] boot ROM: all 1024 words read (ROM address bits toggle), words past rom.hex read 0: 1
//  [6] unexpected traps 0
#define TEST_NO_C_TRAP
#include "test.h"

static volatile uint32_t bad_trap;
uint32_t c_trap(uint32_t mcause, uint32_t mepc) { bad_trap++; SIG_STATUS = 0xBAD0F000u | (mcause & 0xFFFu); for (;;) ; return mepc; }

#define IRAM_T ((volatile uint32_t *)0x80002000u)
#define IRAM_N (0x2000u / 4)
#define DRAM_T ((volatile uint32_t *)0x80010100u)
#define DRAM_N ((0x80011800u - 0x80010100u) / 4)

static uint32_t walk(volatile uint32_t *p)
{
  uint32_t e = 0;
  for (int b = 0; b < 32; b++) {
    *p = 1u << b;    if (*p != (1u << b)) e++;
    *p = ~(1u << b); if (*p != ~(1u << b)) e++;
  }
  return e;
}

static uint32_t addr_in_data(volatile uint32_t *p, uint32_t n)
{
  uint32_t e = 0;
  for (uint32_t i = 0; i < n; i++) p[i] = (uint32_t)&p[i];
  for (uint32_t i = 0; i < n; i++) if (p[i] != (uint32_t)&p[i]) e++;
  for (uint32_t i = 0; i < n; i++) p[i] = ~(uint32_t)&p[i];
  for (uint32_t i = 0; i < n; i++) if (p[i] != ~(uint32_t)&p[i]) e++;
  return e;
}

static uint32_t lanes(volatile uint32_t *p)
{
  uint32_t e = 0;
  volatile uint8_t *b = (volatile uint8_t *)p;
  volatile uint16_t *h = (volatile uint16_t *)p;
  for (int v = 0; v < 2; v++) {
    uint8_t x = v ? 0x00 : 0xFF;
    *p = v ? 0xFFFFFFFFu : 0;
    for (int i = 0; i < 4; i++) {
      b[i] = x;
      uint32_t exp = v ? ~(0xFFu << (8 * i)) : (0xFFu << (8 * i));
      if (*p != exp) e++;
      b[i] = (uint8_t)~x;
    }
    *p = v ? 0xFFFFFFFFu : 0;
    for (int i = 0; i < 2; i++) {
      h[i] = v ? 0x0000 : 0xFFFF;
      uint32_t exp = v ? ~(0xFFFFu << (16 * i)) : (0xFFFFu << (16 * i));
      if (*p != exp) e++;
      h[i] = v ? 0xFFFF : 0x0000;
    }
  }
  return e;
}

int main(void)
{
  timer_off();
  result(walk(IRAM_T));
  result(walk(DRAM_T));
  result(addr_in_data(IRAM_T, IRAM_N));
  result(addr_in_data(DRAM_T, DRAM_N));
  result(lanes(IRAM_T) + lanes(DRAM_T));
  uint32_t zero_tail = 1, last = 0;
  for (uint32_t i = 0; i < 1024; i++) if (((volatile uint32_t *)BOOTROM_BASE)[i]) last = i;
  for (uint32_t i = last + 1; i < 1024; i++) if (((volatile uint32_t *)BOOTROM_BASE)[i]) zero_tail = 0;
  result(zero_tail && last > 0);
  result(bad_trap);
  return SIG_PASS;
}
