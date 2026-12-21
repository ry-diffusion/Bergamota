# iOS 26 on POCO F1: stutter measurement, sound start priority, microphone clock (2026-12-21)

## Sound jitter was a launch-context problem
`adspboot` started from the wake launchd job ran at scheduling priority 4 and the playback loop had gaps of tens of ms.
Starting the whole sound chain from the dropbear launchd job's wrapper (normal priority, `adspboot` at 97) gives a worst loop gap of ~8 ms and no audible stutter.
Pitfall: dropbear is a multi-call binary and only works when argv[0] is exactly `dropbear`; the device PATH has no toybox, call `/usr/local/bin/toybox ln`.

## Bass
A low-shelf biquad (+7 dB at 250 Hz, fs 48 kHz, input x0.75, hard clamp) in the playback loop of `adspboot` gives usable bass on the small speaker.

## UI stutter is the GPU gate waiting for the next vsync tick
Measured over a 7 s synthetic swipe (`kern.sweet_fb` deltas): swaps 224 (32-41 /s) against 55 vsync/s, 76 coalesced, `gpu_holds` 143, copy ~1.7 ms, no latch timeouts.
backboardd used ~0.1 core, nothing else was hot: the CPU is not the limit. Almost every frame found its GPU fence not yet passed when the vsync timer evaluated it,
and was then taken only at the following tick (up to 16.7 ms later), so half of the frames were a frame late.
Patch `xnu/patches-12377/1150-sweet-fb-quickpoll-gate.patch`: while a frame is blocked by the submit/GPU gate the timer fires every ~1 ms as a quick poll
(no vsync notification, no counters) and flushes as soon as the fence has passed; the real tick keeps its schedule. `sweetfb_quickpoll=0` turns it off. Not yet built or measured.

## Microphone (WCD9340)
The codec's 19.2 MHz clock is the PM8998 VRM clock `lnbclka2` (RPMh cmd-db slave 4). The kernel only let `/dev/pmem` vote ARC levels, so the vote failed and the next SLIMbus access hung the SoC.
Kernel patch 1149 allows it; independent of that, `adspboot` can now do the same vote from userland (single ACTIVE-TCS command with write-ack, same sequence as the kernel):
log shows `TCS0 done=1 status=0x10101` and no crash. The next step fails: `WCD9340 enum failed (PGD=0 IFD=0)`, the loop stalls ~2 s and the SoC resets.
The codec supplies/reset sequence is still missing. Debugging a SoC that resets: mirror the log over UDP and use F_FULLFSYNC, otherwise the last lines are lost.
