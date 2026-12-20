#include <unistd.h>
/* Boot the audio DSP and nothing else (adsp_hw.c from lxsc-zk/polaris-ios26, MIT). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include "adspd.h"

struct adsp_status g_status;
volatile int g_stop_requested;
void adsp_log(const char *fmt, ...)
{
	va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); putchar('\n'); fflush(stdout); fsync(1);
}
int      max98927_init_stereo(void) { return -1; }

static struct hot_audio_shm shm_dummy;
struct hot_audio_shm *g_shm = &shm_dummy;
static int shm_map(void)			/* /tmp/hot-audio.shm: rovnake ako v polaris adspd.c */
{
	int fd = open(HOT_AUDIO_SHM_PATH, O_RDWR | O_CREAT, 0666);
	if (fd < 0) return -1;
	fchmod(fd, 0666);
	if (ftruncate(fd, sizeof(struct hot_audio_shm))) return -1;
	struct hot_audio_shm *m = mmap(NULL, sizeof(*m), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	close(fd);
	if (m == MAP_FAILED) return -1;
	memset(m, 0, sizeof(*m));
	m->version = HOT_AUDIO_SHM_VERSION;
	m->volume_q16 = 65536u;
	m->codec_mic_source = 'mc01';
	__atomic_store_n(&m->magic, HOT_AUDIO_SHM_MAGIC, __ATOMIC_RELEASE);
	g_shm = m;
	return 0;
}

static void realtime(void)	/* bez toho iOS uspavanie zdruzuje a zvuk vypadava */
{
	mach_timebase_info_data_t tb; mach_timebase_info(&tb);
	double ms = 1e6 * tb.denom / tb.numer;
	thread_time_constraint_policy_data_t p = { (uint32_t)(5 * ms), (uint32_t)(1.5 * ms), (uint32_t)(5 * ms), 1 };
	printf("rt -> %d %d\n", setpriority(PRIO_PROCESS, 0, -20), thread_policy_set(mach_thread_self(), THREAD_TIME_CONSTRAINT_POLICY, (thread_policy_t)&p, THREAD_TIME_CONSTRAINT_POLICY_COUNT));
}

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
	if (!r) { r = adsp_q6_bringup_playback(); printf("playback -> %d (%s)\n", r, g_status.last_error); fflush(stdout); }
	if (!r) {
		int tas_main(void), tas_rom1_main(void);
		adsp_q6_play_tone_Start(50);
		for (int i = 0; i < 25; i++) { adsp_glink_poll(2); adsp_q6_tick(); usleep(5000); }
		/* zosilnovac nastavuje samostatny proces: pomaly I2C nesmie zastavit DMA prud */
		if (fork() == 0) {
			execl("/usr/local/bin/tasfull", "tasfull", (char *)0);   /* plny firmver oboch zosilnovacov */
			_exit(0);
		}
		if (!shm_map()) puts("shm: hotovo, zvuk z iOS ide do reproduktora");
		fflush(stdout);
		/* bezi natrvalo: prvych 10 minut ton 2 s kazdych 10 s, inak prehrava to, co posle HotAudio.driver */
		realtime();
		for (long n = 0; !g_stop_requested; n++) {
			adsp_glink_poll(2); adsp_q6_tick(); usleep(5000);
			if (n % 200 == 0 && !unlink("/tmp/mic.go")) {	/* mikrofon WCD9340: len na poziadanie, vie zhodit telefon */
				int w = wcd_slim_init(); printf("wcd -> %d\n", w); fflush(stdout); fsync(1);
				if (!w) { printf("capture -> %d\n", adsp_q6_bringup_capture()); fflush(stdout); }
			}
			if (n % 1400 == 700) { printf("beh: frames_played=%llu ton=%d shm w=%u r=%u spk=%u\n", (unsigned long long)g_status.frames_played, adsp_q6_tone_active(), g_shm->write_frames, g_shm->read_frames, g_shm->speaker_running); fflush(stdout); }
		}
		printf("tone active %d\n", adsp_q6_tone_active()); fflush(stdout);
	}
	adsp_q6_teardown();	/* stop the DSP stream before exit frees its DMA buffers */
	for (int i = 0; i < 25; i++) adsp_glink_poll(20);
	return r != 0;
}


void adsp_status_write(void) { }
int max98927_set_enable(bool enable) { return 0; }		/* no speaker amp yet (Poco F1: TAS2559) */
int max98927_set_voice_mode(bool voice_call, bool speakerphone) { return 0; }
