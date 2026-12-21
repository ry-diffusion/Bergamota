#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

static int pm_fd = -1;
static uint32_t rd32(uint64_t pa) { uint32_t v = 0; pread(pm_fd, &v, 4, (off_t)pa); return v; }
static void wr32(uint64_t pa, uint32_t v) { pwrite(pm_fd, &v, 4, (off_t)pa); }

#define EAST  0x03500000ULL
#define NORTH 0x03900000ULL
#define SOUTH 0x03d00000ULL
#define SDA 85
#define SCL 86

static void gpio_out(uint64_t tile, unsigned g, int val) { wr32(tile + g * 0x1000ULL + 4, val ? 2 : 0); wr32(tile + g * 0x1000ULL, 0x200); }
static void pin_hi(unsigned g) { wr32(EAST + g * 0x1000ULL, 0x003); }
static void pin_lo(unsigned g) { wr32(EAST + g * 0x1000ULL + 4, 0); wr32(EAST + g * 0x1000ULL, 0x200); }
static int pin_rd(unsigned g) { return (rd32(EAST + g * 0x1000ULL + 4) & 1) ? 1 : 0; }
#include <time.h>
static void dly(void) { uint64_t t = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) + 4000; while (clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) < t) {} }
static void start(void) { pin_hi(SDA); pin_hi(SCL); dly(); pin_lo(SDA); dly(); pin_lo(SCL); dly(); }
static void stop(void)  { pin_lo(SDA); dly(); pin_hi(SCL); dly(); pin_hi(SDA); dly(); }
static int tx(uint8_t b) {
	for (int i = 7; i >= 0; i--) { if ((b >> i) & 1) pin_hi(SDA); else pin_lo(SDA); dly(); pin_hi(SCL); dly(); pin_lo(SCL); }
	pin_hi(SDA); dly(); pin_hi(SCL); dly(); int ack = (pin_rd(SDA) == 0); pin_lo(SCL); dly(); return ack ? 0 : -1;
}
static int wr8(uint8_t a, uint8_t r, uint8_t v) { start(); int rc = tx((a << 1) | 0); if (!rc) rc = tx(r); if (!rc) rc = tx(v); stop(); return rc; }
static int tas_wr(uint8_t a, uint8_t book, uint8_t page, uint8_t reg, uint8_t val) {
	if (wr8(a, 0x00, 0x00)) return -1;
	if (wr8(a, 0x7f, book)) return -1;
	if (wr8(a, 0x00, page)) return -1;
	return wr8(a, reg, val);
}

static uint8_t rx(void) {
	uint8_t v = 0;
	pin_hi(SDA);
	for (int i = 7; i >= 0; i--) { dly(); pin_hi(SCL); dly(); v |= (uint8_t)(pin_rd(SDA) << i); pin_lo(SCL); }
	pin_hi(SDA); dly(); pin_hi(SCL); dly(); pin_lo(SCL); dly();	/* NACK */
	return v;
}
static int rd8(uint8_t a, uint8_t r) {
	start(); if (tx(a << 1) || tx(r)) { stop(); return -1; }
	start(); if (tx((a << 1) | 1)) { stop(); return -1; }
	int v = rx(); stop(); return v;
}
#include "tasfw.h"
/* plny firmver (RAM Mode 48 kHz) pre oba zosilnovace, poradie ako v ovladaci Xiaomi */
static int cb[2] = {-1, -1}, cp[2] = {-1, -1}, bad;
static void sel(uint8_t a, int bk, int pg) {
	int i = a - 0x4c;
	if (cb[i] != bk) { bad += wr8(a, 0x00, 0) != 0; bad += wr8(a, 0x7f, bk) != 0; cb[i] = bk; cp[i] = 0; }
	if (cp[i] != pg) { bad += wr8(a, 0x00, pg) != 0; cp[i] = pg; }
}
static void burst(uint8_t a, uint8_t r, const uint8_t *d, int n) {
	start(); int rc = tx(a << 1); if (!rc) rc = tx(r);
	for (int i = 0; i < n && !rc; i++) rc = tx(d[i]);
	stop(); bad += rc != 0;
}
int main(void) {
	setvbuf(stdout, NULL, _IONBF, 0);
	pm_fd = open("/dev/pmem", O_RDWR);
	if (pm_fd < 0) return 1;
	for (unsigned g = 57; g <= 61; g++) wr32(NORTH + g * 0x1000ULL, 0x0c4);
	gpio_out(SOUTH, 12, 0); gpio_out(EAST, 76, 0); usleep(2000);
	gpio_out(SOUTH, 12, 1); gpio_out(EAST, 76, 1); usleep(10000);
	pin_hi(SDA); pin_hi(SCL); usleep(100);
	printf("nahravam firmver\n");
	for (const uint8_t *p = fw; *p; ) {
		if (*p == 1) { sel(p[1], p[2], p[3]); burst(p[1], p[4], p + 6, p[5]); if (p[4] == 1 && !p[2] && !p[3]) { cb[p[1]-0x4c] = cp[p[1]-0x4c] = -1; usleep(2000); } p += 6 + p[5]; }
		else if (*p == 2) { usleep(p[1] * 1000); p += 2; }
		else { sel(p[1], p[2], p[3]); int v = rd8(p[1], p[4]); if (v < 0) bad++; else bad += wr8(p[1], p[4], v | p[5]) != 0; p += 6; }
	}
	sel(0x4d, 0, 0); { int v = rd8(0x4d, 0x14); bad += v < 0 || wr8(0x4d, 0x14, v & ~3) != 0; }	/* horny zosilnovac: 16-bit, ako v ovladaci */
	printf("hotovo, chyby i2c=%d\n", bad);
	usleep(100000);
	sel(0x4c, 0, 0); printf("2559: 64=%02x 68=%02x 6c=%02x 07=%02x\n", rd8(0x4c,0x64), rd8(0x4c,0x68), rd8(0x4c,0x6c), rd8(0x4c,7));
	sel(0x4d, 0, 0); printf("2560: 2a=%02x 26=%02x 27=%02x 07=%02x\n", rd8(0x4d,0x2a), rd8(0x4d,0x26), rd8(0x4d,0x27), rd8(0x4d,7));
	return 0;
}
