/* Which access to the ADSP carveout resets the SoC? No secure-world calls. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define PA 0x8c500000LL
static void say(const char *s) { puts(s); fflush(stdout); usleep(700000); }
int main(void)
{
	int fd = open("/dev/pmem", O_RDWR);
	if (fd < 0) { perror("pmem"); return 1; }
	static unsigned char z[4096];
	unsigned v = 0;
	say("read 4..."); if (pread(fd, &v, 4, PA) != 4) { perror("read"); return 1; } printf("= %08x\n", v);
	for (long o = 0; o < 30L << 20; o += sizeof z) {	/* find the first 64K that resets the SoC */
		if (!(o % (1 << 20))) { printf("write at +%ld MB\n", o >> 20); fflush(stdout); } usleep(o % (1 << 20) ? 0 : 300000);
		if (pwrite(fd, z, sizeof z, PA + o) != sizeof z) { perror("write"); return 1; }
	}
	say("all writes OK");
	return 0;
}
