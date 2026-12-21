// backboardd: send CoreBrightness's display brightness (Control Center, Settings) to kern.sweet_backlight.
// Method from youzjuzi/dipper-xnu (Mi 8): hook -[BrightnessSystem setProperty:forKey:].
#include <objc/runtime.h>
#include <objc/message.h>
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <sys/sysctl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

typedef BOOL (*set_t)(id, SEL, CFTypeRef, CFStringRef);
static set_t orig;

static BOOL hook(id self, SEL cmd, CFTypeRef prop, CFStringRef key)
{
	if (key && prop && CFEqual(key, CFSTR("DisplayBrightness")) && CFGetTypeID(prop) == CFDictionaryGetTypeID()) {
		CFNumberRef n = CFDictionaryGetValue((CFDictionaryRef)prop, CFSTR("Brightness"));
		float b;
		if (n && CFGetTypeID(n) == CFNumberGetTypeID() && CFNumberGetValue(n, kCFNumberFloatType, &b)) {
			b = b < 0 ? 0 : b > 1 ? 1 : b;
			int raw = 8 + (int)(powf(b, 2.2f) * 4087.0f);   // same curve as sweetbright
			sysctlbyname("kern.sweet_backlight", NULL, NULL, &raw, sizeof raw);
		}
	}
	return orig(self, cmd, prop, key);
}

// CoreBrightness crashes on a NULL table if the backlight has no calibration. Values from lxsc-zk/polaris-ios26.
typedef BOOL (*cal_t)(id, SEL, float *);
static cal_t cal_orig;

static BOOL cal_hook(id self, SEL cmd, float *out)
{
	if (cal_orig && cal_orig(self, cmd, out))
		return 1;
	if (!out)
		return 0;
	static const float v[10] = { 100, 25, 100, 625, 155, 2, 625, 155, 2, 625 };
	__builtin_memcpy(out, v, sizeof v);
	FILE *f = fopen("/private/var/tmp/brfix.log", "a"); if (f) { fprintf(f, "calibration\n"); fclose(f); }
	return 1;
}

static void install(void *tries)
{
	Class c = objc_getClass("BrightnessSystem");
	Method m = c ? class_getInstanceMethod(c, sel_registerName("setProperty:forKey:")) : NULL;
	if (m) {
		orig = (set_t)method_setImplementation(m, (IMP)hook);
		{ FILE *f = fopen("/private/var/tmp/brfix.log", "a"); if (f) { fprintf(f, "hooked\n"); fclose(f); } }
	} else if ((long)tries < 60) {
		dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 500000000), dispatch_get_main_queue(), (void *)((long)tries + 1), install);
	}
}

// The panel is driven by sweetbright, so iOS sees no brightness hardware and greys out the Control Center slider.
static BOOL yes(id self, SEL cmd) { (void)self; (void)cmd; return 1; }

__attribute__((constructor)) static void start(void)
{
	unsigned cn = 0; Class *all = objc_copyClassList(&cn);
	for (unsigned i = 0; i < cn; i++) {
		unsigned mn = 0; Method *m = class_copyMethodList(all[i], &mn);
		for (unsigned j = 0; j < mn; j++) {
			const char *sn = sel_getName(method_getName(m[j]));
			if (!__builtin_strcmp(sn, "brightnessLevelControlAvailable") || !__builtin_strcmp(sn, "isBrightnessLevelControlAvailable")) {
				method_setImplementation(m[j], (IMP)yes);
				FILE *f = fopen("/private/var/tmp/brfix.log", "a"); if (f) { fprintf(f, "level control: %s %s\n", class_getName(all[i]), sn); fclose(f); }
			}
		}
		free(m);
	}
	free(all);
	// now, not on the main queue: CoreBrightness asks while backboardd is still starting
	Class n = objc_getClass("CBBacklightNode");
	Method m = n ? class_getInstanceMethod(n, sel_registerName("getBacklightCalibration:")) : NULL;
	if (m)
		cal_orig = (cal_t)method_setImplementation(m, (IMP)cal_hook);
	dispatch_async_f(dispatch_get_main_queue(), (void *)0, install);
}
