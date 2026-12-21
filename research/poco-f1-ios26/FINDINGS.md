# POCO F1 (beryllium) running iOS 26: field notes

Work in progress. Measured on one phone, so treat single runs as hints, not proof.

## 1. The kernel casts no memory bandwidth vote (main slowness)

The SDM845 memory system stays at a low operating point unless someone votes for bandwidth.
On this build nothing does.

| 64 MB memcpy, one big core | without vote | with MC0 + SH0 vote |
|---|---|---|
| memcpy | 2.6 GB/s | 8.7 GB/s |
| memset | 8.8 GB/s | 14.2 GB/s |

Scrolling in Settings went from about 17 to 21 FPS in busy windows (one run).

The vote: one active-set RPMh request with BCM `MC0` (0x50000) and `SH0` (0x5003c, cmd-db address on this phone),
command `0x6fffffff` (commit, valid, maximum x/y). The idea comes from the Mi 8 (dipper) XNU port, which votes the same BCMs.

`ddrpatch.py` does this as a binary patch of a kernel copy (hooks the first ARC vote of the modem boot and calls
the existing `rh_cmds`). It is an experiment, not the proper fix. The proper fix would be a few lines in `bsd/dev/sweet_rpmh.c`.
Addresses in the script are specific to one kernel build.

**Not stable yet.** With the vote on, the phone stopped answering three times (under load with both GPU drivers,
and once while nearly idle). Without the vote the same stress test passed. Cause unknown; next idea is a lower vote than maximum.
It is also not confirmed whether the screen froze or only the USB link dropped.

## 2. Building the Metal/GPU driver on Linux (no Mac)

Chlorophyll (Mesa Turnip) builds in WSL Ubuntu with clang 21, lld, the iPhoneOS 16.5 SDK and ldid:

- target `arm64-apple-ios18.0 -march=armv8.2-a+crc` (lld cannot emit arm64e authenticated relocations),
  then set cpusubtype to arm64e (0x80000002) on **every** dylib and re-sign.
- pass `-fuse-ld=lld` only when linking, or `-Werror` trips on compile-only steps.
- `install_name_tool` -> `llvm-install-name-tool`; a tiny `xcrun` stand-in script is enough.
- Always check the cpusubtype and `dlopen` the libraries from a test binary **before** injecting them into backboardd.
  A half-relabelled set put the phone into a panic loop. Booting with `sweetgpu=0` plus removing the switch file recovered it.

The locally built driver ran (16 to 17 app launches without a GPU hang without the memory vote). Speed is the same as the CI build.

## 3. Other observations

- Jetsam limits of 6 MB and similar caused constant daemon kill loops; raising limits below 64 MB to 64 MB stopped them.
- `sweetgpufreq=<digit>` is ignored: `PE_parse_boot_argn` stores a number while the code compares characters.
  `sweetgpufreq=51` works as level 3 (414 MHz), but the phone froze twice with it (before the memory vote was found).

## Benchmark

`bench.sh`: fresh Settings, ten scroll swipes, frame timing from the driver log, screenshots to prove the content moved.
It expects the phone on USB networking and the Sweet tools (`sweettouch`, `sweetopen`, `sweetshot`).

## Update 2026-12-16 (late)

- With the memory vote **off**, ten system apps opened one after another with no crash report and no GPU hang (one pass).
  With the vote on, the user saw apps crash while browsing, so treat the vote as unsafe until a lower level is tested.
- Several "crash" reports for Settings and Maps are watchdog stackshots ("failed to terminate gracefully after 5.0s"),
  not crashes. Real aborts seen: speech synthesis (`KonaSynthesizer`) and `MessagesBlastDoorService`.
- Weather, Maps and App Store were empty simply because Wi-Fi was not joined (no auto-join yet) and Location Services were off.
- We found no mention of GPS support in the port's documentation.
- The USB network link does not come back after unplugging the cable; a reboot is needed.

## Update: why apps and the whole UI keep "crashing"

A live log captured while the user was using the phone showed two separate problems:

1. **backboardd aborts after GPU allocations start failing.** The Chlorophyll driver logs `texture refused: Turnip ... would not allocate`
   (even for 8 KB), the kernel returns `0xe00002be` for `SURFACE_BO`, a render pipeline fails to compile (`VkResult -2`), then `SIGABRT`.
   On screen: broken graphics, a spinner, then the lock screen. The system writes no crash report for it (`EXC_CORPSE_NOTIFY` fails).
2. **The HFS+ root is damaged.** `hfs_mark_inconsistent: Runtime corruption detected on iOSRoot` plus a flood of `SWEET HFSINC` messages,
   most likely after repeated hard freezes. It cannot be checked while mounted read-write, so it has to be done from recovery.

## Update: repairing the HFS+ root from a PC does not work (yet)

- The root volume is HFSX placed directly on `userdata` (24 GiB, starts at offset 0 of the partition).
  It can be imaged from TWRP (`adb exec-out dd`) and checked/repaired on a PC with `fsck.hfsplus -f -y`
  (found: 5 bad directory counts, 2 bad free-block counts, 18 overlapped extents, all under /private/var).
- Writing the repaired blocks back (12 of 6144 4 MiB chunks changed) made the next boot panic early:
  `init_featureflags exited -- exit reason namespace 2 (dyld) subcode 0x4`. Putting the original volume-header flags and
  last-mounted-version back did not help. Restoring the original 12 chunks boots normally again.
  So Linux fsck changes something else that launchd's first process needs; not yet isolated.
- The backboardd abort is preceded by Turnip refusing small allocations and `SURFACE_BO -> 0xe00002be`.
  The GPU address space is a fixed 2 GiB with a fixed page-table pool (patch 0237), so exhaustion or a leak of
  GPU buffers in a long-running backboardd is the main suspect. Next: expose iova usage and leaked-BO counts.

## Update: GPU buffer-handle limit and a runaway daemon

- The kernel's Adreno user client keeps a fixed table of **4096 GEM handles per client** (96 bytes each). backboardd reached
  exactly 4096 live buffers (only ~206 MB) and then Turnip started refusing allocations and aborted.
- Binary patch of a kernel copy (27 sites: table alloc/free size, the 10 handle bounds checks, 2 slot-search loops + masks,
  the close loop) raises it to 16384. The patched kernel boots; backboardd then held 4746 buffers without hitting the cap.
  (Proper fix: `GEM_MAX 16384` in the driver source.) A rarer crash (SIGSEGV, NULL) still shows up after ~20 min of app churn.
- `PerfPowerServices` (powerlog) ran at ~99% of one core and flooded the kernel log with filesystem-inconsistency messages;
  it is disabled through `disabled.plist`. The Jesvi-iOS project (Exynos 990) hit the same family of problem (`aggregated`).
- The iOS 26 boot image is now flashed to the boot partition, so a normal power-on starts iOS 26.

## Update: the random full-phone freezes

The kernel log's last line before the phone goes silent is `SWEET GPU: SMMU CB1 FAULT: FSR 0x402 FAR 0x0ba8c4b80`.
Replaying the GEM log (new/close/iova events) shows that address was never inside any buffer (highest address ever mapped was
0x974e3000), so it is not a use-after-free but a wild GPU access (bad descriptor or an out-of-range shader read/write). The
context bank terminates the access, but the command processor does not recover and the whole phone stops answering.
Candidate fix: map every unused page of the 2 GiB GPU window to one scratch page, so wild accesses are harmless.

## Update 2: scratch-page graft, crawl results, open problems

- The freeze fix (back every unused page of the 2 GiB GPU window with one scratch page) was applied as a binary graft
  (`gpu_scratch_hook.c`, `gpu_scratch_graft.py`; code cave in the TEXT_EXEC padding, hook on the dma_alloc(0x404000) call and
  on the unmap store). A 35-app random-tap crawl (~70 min) ran with zero SMMU faults and zero freezes.
- GitHub-hosted macOS runners queue for 15+ minutes and then cancel the job, so the kernel was patched locally instead.
- bluetoothd crashes on start (no controller) and makes Settings > Bluetooth freeze; disabling the job fixes the page.
- Respawn loops (lskdd every ~1.7 s, fairplayd.H2, wifip2pd, seputil) kept launchd busy; disabled via disabled.plist.
- Still open: launchd keeps one A55 core at ~90 %, audiomxd/speech AUSP crash loop, Settings > Date & Time and Location
  Services never open (Preferences idle, no crash), FPS jitter with the GPU fixed at 257 MHz.

## Update: dark lock screen after a UI crash, restart without a button

- An app crash (SIGSEGV of Photos) returns to the home screen; no lock, no dark screen. The user-visible "spinner, lock, dark
  screen that only the power button wakes" happens when **SpringBoard or backboardd** dies: the new instance leaves the kernel
  framebuffer in the display-off state (IOMobileFramebuffer selector 12 RequestPowerChange(0)), and touch does not wake it.
- Fix without a kernel change: `phone-tools/sweetwake.sh` (launchd job + started from the first-boot script) polls the pids of
  backboardd and SpringBoard; on a change it waits for SpringBoard, presses Home, swipes up, presses Home. Verified by killing
  each of them (`kill -9` backboardd, `kill -SEGV` SpringBoard): the display is back on the home screen within ~35 s.
- Five backboardd kills in a row, 55 s apart: no GPU allocation refusals and no leaked GPU memory. The old "icons missing,
  texture refused" state only appeared after hours of use (handle table, not per-crash).
- `bgl-launch` has a crash-loop guard (third backboardd start within 120 s runs plain, CPU rendering). That is expected after
  repeated kills; the GPU comes back on the next start more than two minutes after the previous one.
- `sweetreboot normal|fastboot|recovery` reboots the phone without buttons.
- launchd (PID 1) spends its CPU in libsystem_info / libsystem_malloc / libsystem_c, so a lookup loop (getpwnam-like). The shared
  cache has no .symbols file, so `ipsw dyld a2s` fails; `phone-tools/dscmap.py` maps addresses to dylibs from the cache header.

## Update: Date & Time and Location Services hang = CommCenter without a baseband (fixed)

- Settings' main thread blocked in a synchronous NSXPC call made by CoreLocation; locationd was alive but its service threads
  sat in libARI / libICEClient (the baseband interface) waiting for a baseband that this phone does not have. Result:
  Settings > General > Date & Time and Privacy > Location Services never opened, every other row of Settings went dead.
- Fix: disable `com.apple.CommCenter` and `com.apple.CommCenterMobileHelper` in disabled.plist (like the other daemons), reboot.
  Afterwards Date & Time opens (auto time zone Bratislava), Location Services opens with the toggle on, and the Weather
  widget shows the normal location permission prompt. Nothing else visible broke.
- How the stack was found: the installed `sweetsample` only counted RUNNING threads. A 4-byte patch (the `b.ne` after the
  `thread_info(THREAD_BASIC_INFO)` run_state compare, file offset 0x4544, to NOP) plus `ldid -S` makes it sample waiting
  threads too (that is the `SWEETSAMPLE_ALL=1` mode of the current source). Frames map to dylibs with `phone-tools/dscmap.py`.

## Update: launchd (PID 1) at ~90% of a core, narrowed down but not fixed

- Not caused by: the wake poller (killed it: unchanged), prngseedd/seputil (disabled, unchanged), CommCenter (disabled, unchanged).
- The hot main-thread path is `launchd main loop -> (message handler) -> a helper that fills a struct via a libsystem_info
  lookup (getpw*/getgr*-style, 5 args, buffer 0x1048, size 0x1088)`; below it libsystem_info/malloc/kernel (file reads of
  /etc/master.passwd, 3.8 KB). One lookup is cheap (56-line files), so there must be thousands per second: some event makes
  launchd walk its jobs/users repeatedly. launchd (/sbin/launchd, 602 KB) is stripped; offsets 0x1cda8 (helper), 0x1cd58 (caller).
- Next: find the sender of the triggering Mach messages (kernel-side message counters per pid) or instrument that helper.

## Update: GPU governor is not stable yet; heavy daemons

- `sweetgpufreq=gov sweetgpumax=6` (boot image built from step20 with those args): the governor works (257 -> 414 MHz at 44 % busy)
  but a 20 min app crawl gave 21 SMMU faults, 2 hangs / 2 recoveries and a backboardd SIGSEGV. The fault address was
  FAR 0x173e10580, above the 4 GiB mark, with garbage texture descriptors (SP_FS_TEX_CONST etc.): a bad descriptor or a
  buffer used after release that only shows with the faster GPU. The fixed 257 MHz image had none in ~100 min of crawling,
  so the phone is back on the fixed level. sweetwake brought the UI back after every crash.
- CPU hogs measured per process (10 s): launchd 98 %, dasd 87 %, audiomxd 68 %, modelcatalogd 49 %, icloudmailagent 46 %.
  Disabling modelcatalogd, icloudmailagent, siriinferenced, siriknowledged, siriactionsd, duetexpertd removed all of them
  except launchd (93 %, self-driven) and audiomxd (22 %, its AUSP speech helpers die at start with an uncaught exception).
- HFS: ~1000 `hfs_mark_inconsistent` messages per 90 s from two daemons (pids of contextstored/coreduetd).

## 2026-12-17: launchd 93 % CPU fixed, FPS analysis, GitHub survey

- **launchd PID 1 at ~93 % CPU was audiomxd's `BTAudioHALPlugin.driver`** (reconnect loop to the disabled bluetoothd; each request makes launchd run a getgrouplist lookup over flat /etc/group). Parking the plugin (`mv /System/Library/Audio/Plug-Ins/HAL/BTAudioHALPlugin.driver /var/root/disabled-bin/`) and restarting audiomxd: launchd 93 % -> 3 %. Same cause as the 2026-10-26 note in NOTES.md; the plugin had been restored by the re-flashed rootfs.
- Settings scroll still 13-19 fps (HUD, fixed 257 MHz GPU, CPU at max). backboardd 89 % of one core, of which the `com.apple.coreanimation.display` thread 78 of 104 samples: ~46 % in kernel calls through libdrm (`sweet_call` +0x44cc, `sweet_drm_mmap` area +0x60e4), the rest in libchlorophyll encode. renice -20 on backboardd/SpringBoard and +20 on audiomxd made no measurable difference.
- GitHub survey: gkstmdwn8-afk/beryllium-metal-build (same phone, iPadOS 17.7; Turnip patch: first primary command-buffer BO 256 KiB instead of 16 KiB, because every new BO is a 10-300 ms kernel allocation), UniXNU org (AdrenoMetal/NativeMetal/ArmSmmu4K: render workers at user-interactive QoS, native 4K SMMU kit), Chlorophyll/Crimson, pixel3-ios forks (GL based).

## 2026-12-17 (2): kernel GPU call timing during a Settings scroll (backboardd, ~3 min UI exercise)

Built on an Intel Mac (macOS 12.7, Command Line Tools + theos iPhoneOS16.5 SDK, `clang -arch arm64e -target arm64e-apple-ios16.0`, then `renegade strip --sign`): `sweet_drm.c` with a slow-call log (calls >= 0.3 ms appended to `/private/var/tmp/drm-slow.log` if the file exists). The libdrm that backboardd really loads is `/usr/local/lib/bgmtl/libdrm.2.dylib`, not the crimson one.

| selector | calls | avg | total |
|---|---|---|---|
| 0x47 WAIT_FENCE | 3044 | 13.7 ms | 41.7 s |
| 0x46 GEM_SUBMIT | 4360 | 0.96 ms | 4.2 s |
| 0x09 GEM_CLOSE | 219 | 13.4 ms | 2.9 s |
| 0x42 GEM_NEW | 1841 | 1.1 ms | 2.1 s |
| 0x70 INFO | 17 | 92 ms | 1.6 s |

Reading: the render thread mostly waits for the GPU (about one frame per fence wait) at the fixed 257 MHz level; GEM_NEW is not the bottleneck (1 ms), so the kernel allocation theory from beryllium-metal-build does not apply here. Next: a higher fixed GPU level. `sweetgpufreq=3` in the cmdline (also moved to the front) still reports level 1 / 257 MHz, so the fixed-level parse is not taking effect on the `scr` kernel (gov works).

Pitfall: killing backboardd soon after a start leaves `bgmtl-bb.state alive=0` and the launcher then runs plain (CPU renderer, glass/icons broken) until reboot.

## 2026-12-17 evening
- GPU fixed level 4 (520 MHz) gives no FPS gain (12-18 fps scroll): bottleneck is synchronous GEM_CLOSE/WAIT_FENCE in the display thread; TAOcroatia's BO cache alone did not help either.
- `sweetgpufreq=N` is parsed correctly but the GMU boots at level 1 and only the pm thread raises it; patching the governor flag reads (two ldrb of the `gov` byte -> mov #1) makes boost work without `gov` boot arg.
- sweet-compat kernel (1031/1033/1035/1131/1132) boots, but the USB gadget does not enumerate (Device Descriptor Request Failed); 1034/1037 removed for the next build.
- Brightness: iOS sends nothing the kernel sees; BKSDisplayBrightnessGetCurrent works from a root daemon, kernel patch 1038 adds kern.sweet_backlight (WLED raw 1..4095).

## 12-18 morning

- Kernels with patches 1038 (`kern.sweet_backlight`) and 1039 (numeric `sweetgpufreq=N` was ignored: XNU stores it as an integer) boot with working USB.
- Brightness works from Settings through a small daemon polling `BKSDisplayBrightnessGetCurrent()`; the Control Center slider does not change that value (open).
- Scroll FPS: GPU 257 vs 710 MHz and `sweetddrmax=1` made no visible difference.
- A newer userland GPU driver build (TAOcroatia develop, via CI) did: about 25 FPS display vs about 17 before (few samples, A/B in different appearance modes).
- The driver backboardd loads is chosen in `/usr/local/lib/bergamota-gl/bb26.sh` (`/usr/local/lib/bgmtl` unless `chl2.on` exists).

## 12-18: glass artefacts and where frame time goes

- The grey blobs behind the home screen are `glass_background` draws: `echo glass_background > /private/var/tmp/bgmtl.skip` removes them (survives reboot; dock loses its backdrop). Reproduce: open and close Spotlight.
- `bgmtl.present-early` gave no gain (23 vs 25 fps median while scrolling).
- Driver timing per second while scrolling: encode ~80 ms, submit ~20 ms, GPU wait ~130 ms, "between" (outside the driver) ~760 ms. The GPU driver is not the main bottleneck.

## 12-18: one CPU core busy all the time: `serial=3`

With the boot argument `serial=3` (serial input enabled) the kernel thread `serial_keyboard_poll` spins in `uart_getc` and keeps one core at 100 %, also when the phone is idle. `serial=1` (output only) removes it: idle load went from one core at 100 % to 0-6 % on all cores. Scrolling speed did not change noticeably.

`sweetcores=0xf0 sweetcores_cpu0=0` (user threads on the A75s only) gave no frame-rate gain.

## Icons: blank in Settings, striped on the home screen (2026-12-18)

- Blank Settings icons: `iconservicesagent` had no GPU driver. Adding a weak `LC_LOAD_DYLIB` for `bgmtl-inject.dylib` and the `SweetAdrenoUserClient` IOKit user-client class to its entitlements, then re-signing with ldid, brings them back.
- Its log lines only appear if `bgmtl.log` is writable by `_iconservices` (`chmod 666`).
- Striped icons come from the direct GPU buffer-to-texture copy (`chl_texture_replace_buffer`). Forcing that function to fail (so `bgmtl.m` takes the CPU staging path) fixes Safari, Reminders and Wallet; one thin stripe remains on Notes. Scrolling speed did not change measurably (median 27.9 fps vs. 25-30 before).
- A proper switch in `zz-bgmtl-commit-split.patch` would be better than the binary patch.

Update: with `glass_background` in `bgmtl.skip`, icons rendered by `iconservicesagent` get opaque layer boxes (Find My, Files). Giving the agent its own copy of the inject dylib that reads a different skip file (same-length string patch `bgmtl.skip` -> `bgmtl.skiq`) makes all icons render correctly while the compositor still skips the glass draws (no grey blobs).

## 2026-12-18: Crimson compositor A/B (iOS 26, POCO F1)
- Crimson as compositor removes the grey glass boxes; same ~21 fps as Chlorophyll; Settings renders well.
- Regression: Control Center shows only +, power and battery; no modules. Chlorophyll renders it fully.
- Not fixed by: FD_MESA_DEBUG=sysmem, CA_DISABLE_DIRTY_REGIONS=1, synchronous commits (tested together).
- The compositor log shows no errors or failed pipelines.
- Root cause of the empty Control Center: under Crimson the Vulkan device is reported lost shortly after start, so every later command buffer and texture is refused. The kernel counts no GPU hang (submitted == completed), so the failure looks like a userspace submit error. Turnip safe flags (sysmem,nolrz,noubwc,flushall,syncdraw) do not help.
- Debugging tip: if crimson.log is root-owned 0644, backboardd (user mobile) cannot write to it and Crimson looks silent. chmod 666 it.

## 2026-12-18: grey glass boxes fixed (Chlorophyll compositor, iOS 26)
- Tracing (`/private/var/tmp/bgmtl.trace` -> `bgmtl-trace-<pid>.txt`) showed the boxes are drawn by the `glass_background_*` pipelines.
- Workaround: `echo glass_background > /private/var/tmp/bgmtl.skip` (mode 666) and reboot. Boxes gone; home screen, Control Center, Settings and lock screen render.
- Cost: glass panels lose their frosted fill, outlines stay. Proper shader fix still open.

## 2026-12-18: same scripted scenario on both compositors
| | Chlorophyll | Crimson |
|---|---|---|
| fps while animating (avg / min) | 38.4 / 16.2 | no frames |
| DeviceLost log lines | 0 | 82521 |
| new crash reports | none | none |

Chlorophyll is the one to use until the Crimson DeviceLost is fixed.

## 2026-12-18: better glass workaround
- The boxes come from `variable_blur_vert_lph+glass_background_no_bleed_lph` only. `echo 'variable_blur_vert_lph+glass_background' > /private/var/tmp/bgmtl.skip` removes them and the dock keeps its frosted fill.
- Skipping only the `sdf_filter_vert_lph` variant does not remove the boxes.

## 2026-12-19: grey rounded boxes on the home screen (SDM845 / a630)
- Drawn by `variable_blur_vert_lph+glass_background_no_bleed_lph`: one quad with scissor 0,992,828,800 (and 0,1062,828,730) on an 828x1792 screen.
- It is the dock/search glass losing its shape. The vertex data carries the search pill origin, so the suspect is the SDF texture coordinate (texcoord1).
- Ruled out: sampler address mode (repeat forced to clamp, no change); the 832x256 SDF texture itself is a correct rounded rect.
- Workaround (live, no restart): put `variable_blur_vert_lph+glass_background` in /private/var/tmp/bgmtl.skip.

## 2026-12-19: FIXED grey boxes and striped icons
Root cause: `chl_vk.c` skips immutable (shader constexpr) sampler bindings in `flush_bindings`, but Turnip copies immutable samplers into a push descriptor set only when a write for that binding happens. The sampler stayed all-zero, which on a6xx means wrap REPEAT + nearest.
Fix: `push-inline-sampler.patch` (same directory). Tested on device as a one-instruction binary patch of the skip; boxes and icon stripes gone (regenerate the IconServices cache afterwards).

## 19.12 later: Metal in Maps; state of the sampler fix
* The inline-sampler fix was briefly rolled back (Settings stopped taking taps) and is on again. Settings is also very slow without it, so the cause of that is still unknown.
* Maps gets a Metal device with a copy of the injector (allowlist entry `com.apple.Maps`), an extra LC_LOAD_DYLIB in the app and the GPU IOKit/sandbox entitlements. It renders and the sheet has glass, but the main map area stays black below the status bar, although the sheet backdrop shows the map. `TU_DEBUG=sysmem` and skipping single compositor pipelines (`bgmtl.skip`) do not remove the black area. Open.

## 19.12: black home screen and lock screen = no wallpaper poster (now shows)
* `PRBPosterExtensionDataStore` was at 59 and empty. Fix from NOTES 2026-12-13: `sweetpb26.dylib` linked into PosterBoard, plus Metal in PosterBoard and in MercuryPosterExtension (same method as Maps). The store migrates to 61 and the default `space.dynamic` poster renders, with glass in the dock and on the lock clock.
* Open: the poster itself renders wrong (large white and black patches, dots). After `kill -9` of SpringBoard the home icons stay blank until a reboot.

## Wallpaper: black petals located; driver builds on Linux (WSL)

- Black glass petals in the iOS 26 wallpaper come from space::rasterizeCylinderFragment (MercuryPoster). Skipping that pipeline removes the black.
- Inputs: 256x512 R16Float, two 2048x2048 ASTC (6x6 sRGB, 4x4), MSAA render pass with resolve. Root cause not yet known.
- Chlorophyll builds on Ubuntu (clang 21 + ld64.lld, iPhoneOS16.5 SDK, arm64 then PAC strip); it loads and runs on the phone.

## Update: Linux-built driver runs as system compositor

- The WSL-built libchlorophyll + bgmtl-inject boot fine in backboardd; Settings and its Wi-Fi page render correctly.
- MercuryPoster variant fluidity.one renders acceptably (jagged mesh edges); space.* petals are still black.
- Maps: compositor draws full-screen solid fills before/around the map IOSurface; cause of the black rectangle still open.

## FIXED: black glass petals in the iOS 26 blue wallpaper

- Cause: Mercury uploads ASTC mip chains from a KTX buffer; levels after 0 start 4 bytes off a block boundary. Apple hardware accepts that, the Adreno copy does not, so the glass normal maps were garbage.
- Fix (bgmtl.m, buffer-to-texture copy): if the source offset is not 16-byte aligned and the format is compressed, copy through an aligned scratch buffer.
- Verified on the phone, survives reboot (static variant). The animated variant is still black.

## FIXED: black Maps and black animated wallpaper

- Cause: CoreAnimation detaches some layers to hardware overlay planes, which this display port does not have, so they show black.
- Fix: CA_DISABLE_DETACHED=1 for backboardd (/private/var/tmp/bgmtl-bb.env), then reboot.
- Verified on the phone: Maps renders and pans; MercuryPoster space.dynamic renders.

## 2026-12-20: sound on the bottom speakers
Sources in `audio/`. No firmware is included (`tasfw.h`, the TAS2560 register table taken from the vendor driver, is left out).
- Path: audio DSP booted from userland (`adsp_hw.c`, needs kernel patches 1134/1135 on `ios26-audio`, boot-arg `sweetpmem=1`), GLINK/APR (`adsp_glink.c`, `adsp_q6.c`), CoreAudio HAL plug-in (`audio_plugin.c`).
- Stutter cause 1: the HAL declared its clock algorithm as `'raw '` instead of `'raww'`, so CoreAudio assumed 500 ticks per frame and converged slowly (38.4k instead of 48.1k samples/s). Timestamp period lowered to 4096.
- Stutter cause 2: every child of the dropbear launchd job ran at priority 4 (a 5 ms usleep took about 38 ms). `ProcessType=Interactive` on that job fixes it.
- TAS2560 (0x4d): register 0x14 low bits must be 0 for 16-bit (`tasfull.c`). The earpiece is still silent; muting the TAS2559 did not silence the bottom speakers, so the amp/speaker mapping may be the other way round. Open.
- Microphone: not working, probably needs the RPMh clock `lnbclka2` in the kernel. Open.

## 2026-12-20: speed
- While swiping: display about 23/s, app 33/s, GPU 19-39 % busy, backboardd about 75 % CPU.
- The A55 cluster was capped at 902 MHz by boot-args; `sweetcpufreq_little_max=100` removes the cap but did not cure the stutter.
- `sweetfb_direct=1` does not help on this phone: the display SMMU probes `translate-or-unknown`, so zero-copy stays off (`mode=copy`, `pool_total=0`). The copy costs about 1.6 ms a frame, so it is not the main bottleneck; `backboardd` CPU time is the next thing to profile.
