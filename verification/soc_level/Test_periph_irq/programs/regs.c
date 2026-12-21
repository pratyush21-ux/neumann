// regs.c - register sweeps and the less-used modes of the PLIC, CLINT, UART, SPI and SDC.
//
// sweep(): reads the register, writes all ones (the read-back is the mask of bits that exist),
// then 0, 0xA5A5A5A5 and 0x5A5A5A5A, checking each read-back against the mask, and restores
// the first value. So every implemented bit is written and read both ways.
// Interrupts stay off (mstatus.MIE = 0) for the whole program.
//
// Results (RESULT[i], golden/regs.golden):
//  PLIC  [0] sweep mismatches 0   [1] OR of priority masks 0x7   [2] enable ctx0 mask 0x7FFE
//        [3] enable ctx1 mask 0x7FFE  [4] threshold masks (ctx0 | ctx1 << 8) 0x0707
//        [5] priority of source 15 (does not exist) reads 0   [6] claim ctx1 with nothing enabled 0
//  CLINT [7] sweep mismatches 0   [8] mtimecmp/h masks all ones: 1   [9] msip mask 0x1
//        [10] mtime write + read back, high word 0xFFFFFFFF -> 0 both ways: mismatches 0
//  UART  [11] sweep mismatches 0  [12] masks IER | MCR << 8 | SCR << 16 | DLM << 24 = 0xFFFF1F0F
//        [13] internal loopback, 5/6/7/8 data bits x 1/2 stop x 4 parity modes (32 frames): mismatches 0
//        [14] modem lines in loopback: MSR high nibble follows MCR (4 patterns): mismatches 0
//        [15] MSR delta bits seen: 1   [16] overrun: LSR.OE after 17 frames unread: 1
//        [17] break on the external loopback: LSR.BI and FE: 1   [18] FIFO trigger levels set via FCR, IIR FIFO bits 0xC0: 1
//  SPI   [19] sweep mismatches 0  [20] masks sckdiv | sckmode << 16 = 0x00030FFF
//        [21] 16 bytes at sckmode 1, 2, 3 and csmode HOLD / OFF all complete: 1
//  SDC   [22] sweep mismatches 0  [23] SDC frames with fmt.dir = TX (RX FIFO not filled): RX empty 1
//  [24] unexpected traps 0
#define TEST_NO_C_TRAP
#include "test.h"

#define UART(o)  REG8(UART_BASE + (o))
#define PLIC(o)  REG32(PLIC_BASE + (o))
#define SPI_DELAY0 0x28
#define SPI_DELAY1 0x2C

static volatile uint32_t bad_trap;
static uint32_t errs;

uint32_t c_trap(uint32_t mcause, uint32_t mepc) { bad_trap++; SIG_STATUS = 0xBAD0F000u | (mcause & 0xFFFu); for (;;) ; return mepc; }

static uint32_t sweep(volatile uint32_t *r)
{
  uint32_t old = *r, m;
  *r = 0xFFFFFFFFu; m = *r;
  *r = 0;           if (*r != 0) errs++;
  *r = 0xA5A5A5A5u; if (*r != (0xA5A5A5A5u & m)) errs++;
  *r = 0x5A5A5A5Au; if (*r != (0x5A5A5A5Au & m)) errs++;
  *r = old;
  return m;
}
static uint32_t sweep8(volatile uint8_t *r)
{
  uint8_t old = *r, m;
  *r = 0xFF; m = *r;
  *r = 0;    if (*r != 0) errs++;
  *r = 0xA5; if (*r != (0xA5 & m)) errs++;
  *r = 0x5A; if (*r != (0x5A & m)) errs++;
  *r = old;
  return m;
}

// ---------------------------------------------------------------- PLIC
static void test_plic(void)
{
  uint32_t pm = 0;
  errs = 0;
  for (int s = 1; s <= 14; s++) pm |= sweep(&PLIC(4 * s));
  uint32_t e0 = sweep(&PLIC(0x2000)), e1 = sweep(&PLIC(0x2080));
  uint32_t t0 = sweep(&PLIC(0x200000)), t1 = sweep(&PLIC(0x201000));
  result(errs); result(pm); result(e0); result(e1); result(t0 | t1 << 8);
  PLIC(4 * 15) = 7; result(PLIC(4 * 15));            // 0
  result(PLIC(0x201004));                             // 0: context 1 has nothing enabled
  PLIC(0x201004) = 3;                                 // completion of a source not in progress: ignored
}

// ---------------------------------------------------------------- CLINT
static void test_clint(void)
{
  errs = 0;
  uint32_t a = sweep(&CLINT_MTIMECMP), b = sweep(&CLINT_MTIMECMPH);
  timer_off();
  uint32_t m = sweep(&CLINT_MSIP);
  CLINT_MSIP = 0;
  result(errs); result(a == 0xFFFFFFFFu && b == 0xFFFFFFFFu); result(m);
  // mtime: toggle every bit of both words, then put it back near where it was
  uint32_t lo = CLINT_MTIME, e = 0;
  static const uint32_t pat[4] = {0xFFFFFFFFu, 0x00000000u, 0xA5A5A5A5u, 0x5A5A5A5Au};
  for (int i = 0; i < 4; i++) {
    CLINT_MTIMEH = pat[i]; if (CLINT_MTIMEH != pat[i]) e++;
    CLINT_MTIME = pat[i];  if ((CLINT_MTIME - pat[i]) > 16) e++;   // it keeps counting
  }
  CLINT_MTIMEH = 0; CLINT_MTIME = lo + 200;
  result(e);
}

// ---------------------------------------------------------------- UART
static int uart_xfer(uint8_t lcr, uint8_t v)          // one frame through the loop, data checked
{
  UART(3) = lcr;
  while (!(UART(5) & 0x40)) ;                        // transmitter empty
  UART(0) = v;
  uint32_t t = now();
  while (!(UART(5) & 0x01)) if (now() - t > 2000) return 1;
  uint8_t mask = (uint8_t)((1u << (5 + (lcr & 3))) - 1);
  return (UART(0) & mask) != (v & mask);
}

static void test_uart(void)
{
  errs = 0;
  UART(3) = 0x80; uint32_t dlm = sweep8(&UART(1)); UART(3) = 0x00;
  uint32_t ier = sweep8(&UART(1)), mcr = sweep8(&UART(4)), scr = sweep8(&UART(7));
  UART(1) = 0;
  result(errs); result(ier | mcr << 8 | scr << 16 | dlm << 24);

  // fast internal loopback: divisor 1 (both sides use the same clock)
  UART(3) = 0x80; UART(0) = 1; UART(1) = 0; UART(3) = 0x03;
  UART(2) = 0x07; UART(4) = 0x10;                     // FIFOs on + cleared, loopback
  uint32_t e = 0;
  static const uint8_t par[4] = {0x00, 0x08, 0x18, 0x38};   // none, odd, even, stick
  for (int w = 0; w < 4; w++)
    for (int st = 0; st < 2; st++)
      for (int p = 0; p < 4; p++)
        e += uart_xfer((uint8_t)(w | st << 2 | par[p]), (uint8_t)(0x5A ^ (w << 4) ^ p));
  result(e);

  // modem lines: in loopback MSR[7:4] = {DCD, RI, DSR, CTS} = {OUT2, OUT1, DTR, RTS}
  e = 0; uint32_t delta = 0;
  for (int k = 0; k < 4; k++) {
    uint8_t mc = (uint8_t)(0x10 | (k & 1 ? 0x05 : 0x0A));
    UART(4) = mc; delay(4);
    uint8_t msr = UART(6);
    uint8_t exp = (uint8_t)(((mc >> 3 & 1) << 7) | ((mc >> 2 & 1) << 6) | ((mc & 1) << 5) | ((mc >> 1 & 1) << 4));
    if ((msr & 0xF0) != exp) e++;
    delta |= msr & 0x0F;
  }
  result(e); result(delta != 0);

  // overrun: 17 frames, nobody reading, 16-byte RX FIFO
  UART(3) = 0x03; UART(2) = 0x07; UART(4) = 0x10;
  for (int i = 0; i < 17; i++) { while (!(UART(5) & 0x20)) ; UART(0) = (uint8_t)i; }
  delay(17 * 200);
  result((UART(5) >> 1) & 1);
  UART(2) = 0x07;                                     // clear the FIFOs

  // break on the external loopback (uart_rx_i = uart_tx_o): slow divisor so the frame is long
  UART(4) = 0x00; UART(3) = 0x80; UART(0) = 4; UART(3) = 0x03;
  delay(2000);
  UART(3) = 0x43; delay(4 * 32 * 24); UART(3) = 0x03; delay(4 * 32 * 24);   // bit = 32 x divisor clocks
  uint8_t lsr = UART(5);
  result((lsr & 0x18) == 0x18);                       // BI and FE
  (void)UART(0);

  // FIFO trigger levels and DMA mode bit
  uint32_t ok = 1;
  static const uint8_t fcr[4] = {0x01, 0x49, 0x81, 0xC9};
  for (int i = 0; i < 4; i++) { UART(2) = fcr[i]; if ((UART(2) & 0xC0) != 0xC0) ok = 0; }
  result(ok);
  UART(2) = 0x07; UART(3) = 0x80; UART(0) = 27; UART(3) = 0x03;   // back to 115200 8N1
}

// ---------------------------------------------------------------- SPI / SDC
static uint32_t spi_sweep(uint32_t base, uint32_t *masks)
{
  static const uint8_t regs[] = {SPI_SCKDIV, SPI_SCKMODE, SPI_CSID, SPI_CSDEF, SPI_CSMODE,
                                 SPI_DELAY0, SPI_DELAY1, SPI_FMT, SPI_TXMARK, SPI_RXMARK, SPI_IE};
  errs = 0;
  for (unsigned i = 0; i < sizeof regs; i++) masks[i] = sweep(&SPIR(base, regs[i]));
  return errs;
}

static int spi_burst(uint32_t base, int n)            // send n bytes, wait for n RX bytes (or none if dir = TX)
{
  for (int i = 0; i < n; i++) { while ((int32_t)SPIR(base, SPI_TXDATA) < 0) ; SPIR(base, SPI_TXDATA) = (uint32_t)(i * 37); }
  int got = 0; uint32_t t = now();
  while (got < n && now() - t < 20000) if ((int32_t)SPIR(base, SPI_RXDATA) >= 0) got++;
  return got;
}

static void test_spi(void)
{
  uint32_t m[11];
  result(spi_sweep(SPI_BASE, m));
  result(m[0] | m[1] << 16);
  uint32_t ok = 1;
  SPIR(SPI_BASE, SPI_SCKDIV) = 1;
  SPIR(SPI_BASE, SPI_CSID) = 1;                       // CS1: nothing attached, MISO reads the idle line
  for (int mode = 1; mode < 4; mode++) {
    SPIR(SPI_BASE, SPI_SCKMODE) = (uint32_t)mode;
    SPIR(SPI_BASE, SPI_CSMODE) = (mode == 3) ? 3 : 2; // OFF for mode 3, else HOLD
    SPIR(SPI_BASE, SPI_DELAY0) = 0x00020002u; SPIR(SPI_BASE, SPI_DELAY1) = 0x00020001u;
    if (spi_burst(SPI_BASE, 16) != 16) ok = 0;
    SPIR(SPI_BASE, SPI_CSMODE) = 0;
  }
  result(ok);
  SPIR(SPI_BASE, SPI_SCKMODE) = 0; SPIR(SPI_BASE, SPI_CSID) = 0;
  SPIR(SPI_BASE, SPI_DELAY0) = 0x00010001u; SPIR(SPI_BASE, SPI_DELAY1) = 0x00000001u;

  result(spi_sweep(SDC_BASE, m));
  SPIR(SDC_BASE, SPI_SCKDIV) = 0;
  SPIR(SDC_BASE, SPI_FMT) = SPIR(SDC_BASE, SPI_FMT) | 0x8;   // dir = TX: RX FIFO not filled
  spi_burst(SDC_BASE, 8);
  result((int32_t)SPIR(SDC_BASE, SPI_RXDATA) < 0);
  SPIR(SDC_BASE, SPI_FMT) = SPIR(SDC_BASE, SPI_FMT) & ~0x8u;
}

int main(void)
{
  timer_off();
  test_plic();
  test_clint();
  test_uart();
  test_spi();
  result(bad_trap);
  return SIG_PASS;
}
