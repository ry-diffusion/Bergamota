/* Join a saved Wi-Fi network when nothing is associated (wifid's own auto-join never fires here). */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>
typedef const void *T;
static void done(T a, T b, T c, T d, T e) { (void)a; (void)b; (void)c; (void)d; (void)e; CFRunLoopStop(CFRunLoopGetCurrent()); }
int main(void) {
    void *h = dlopen("/System/Library/PrivateFrameworks/MobileWiFi.framework/MobileWiFi", RTLD_NOW);
    T (*create)(CFAllocatorRef, int) = dlsym(h, "WiFiManagerClientCreate");
    CFArrayRef (*devices)(T) = dlsym(h, "WiFiManagerClientCopyDevices");
    CFArrayRef (*networks)(T) = dlsym(h, "WiFiManagerClientCopyNetworks");
    void (*schedule)(T, CFRunLoopRef, CFStringRef) = dlsym(h, "WiFiManagerClientScheduleWithRunLoop");
    T (*current)(T) = dlsym(h, "WiFiDeviceClientCopyCurrentNetwork");
    int (*join)(T, T, void *, void *) = dlsym(h, "WiFiDeviceClientAssociateAsync");
    if (!create || !devices || !networks || !schedule || !current || !join) { puts("api missing"); return 1; }
    T m = create(NULL, 0);
    if (!m) { puts("no manager"); return 1; }
    schedule(m, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    for (int tick = 0; tick < 60; tick++, sleep(10)) {          /* ~10 min after boot, then give up */
        CFArrayRef d = devices(m), n = networks(m);
        if (!d || !CFArrayGetCount(d) || !n || !CFArrayGetCount(n)) { printf("tick %d: devices %ld saved %ld\n", tick, d ? (long)CFArrayGetCount(d) : -1, n ? (long)CFArrayGetCount(n) : -1); fflush(stdout); continue; }
        T dev = CFArrayGetValueAtIndex(d, 0);
        if (current(dev)) { printf("tick %d: associated\n", tick); return 0; }
        long i = tick % CFArrayGetCount(n);
        int r = join(dev, CFArrayGetValueAtIndex(n, i), (void *)done, NULL);
        printf("tick %d: join saved %ld -> %d\n", tick, i, r); fflush(stdout);
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 20, false);
    }
    return 0;
}
