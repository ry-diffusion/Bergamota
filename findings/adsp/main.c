/* Boot the audio DSP and nothing else (adsp_hw.c from lxsc-zk/polaris-ios26, MIT). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include "adspd.h"

struct adsp_status g_status;
volatile int g_stop_requested;
void adsp_log(const char *fmt, ...)
{
	va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); putchar('\n'); fflush(stdout);
}
int      max98927_init_stereo(void) { return -1; }

int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], "shutdown")) return adsp_pas_shutdown() != 0;
	int link = argc > 1 && !strcmp(argv[1], "link");
	if (!link && (argc < 2 || strcmp(argv[1], "boot"))) { puts("usage: adspboot boot|link|shutdown"); return 2; }
	int r = adsp_pas_boot();
	printf("boot -> %d, smp2p ready %d\n", r, g_status.smp2p_ready);
	if (r || !link) return r != 0;
	r = adsp_glink_bringup(12000);
	printf("glink -> %d, apr open %d\n", r, adsp_apr_is_open()); fflush(stdout);
	for (int i = 0; i < 100; i++) adsp_glink_poll(20);
	return r != 0;
}

static struct hot_audio_shm shm_dummy;
struct hot_audio_shm *g_shm = &shm_dummy;
void adsp_status_write(void) { }
int max98927_set_enable(bool enable) { return 0; }		/* no speaker amp yet (Poco F1: TAS2559) */
int max98927_set_voice_mode(bool voice_call, bool speakerphone) { return 0; }
