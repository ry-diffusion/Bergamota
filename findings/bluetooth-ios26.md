# Bluetooth on iOS 26.6.2 (POCO F1), working 2026-12-20

Seen on the phone: Settings > Bluetooth is on, scans and lists a nearby device; `bluetoothd` stays up; idle `launchd` CPU fell from about 90 % to under 1 %. Pairing and audio are not tested.

What was wrong, in order:

1. `audiomxd` retried the XPC service `com.apple.BTAudioHALPlugin.xpc` (owned by `bluetoothd`, disabled) in a tight loop, which kept `launchd` at about 90 % of a core.
2. The kernel ignored `sweetbt=1` unless `sweetwlan=2`, so a Wi-Fi boot (`sweetwlan=5`) had no `com.apple.uart.bluetooth`. Fixed by `xnu/patches-12377/1134-beryllium-bt-with-wifi.patch` (branch `ios26`).
3. The kernel registers that port about 2 minutes after boot. The `bluetoothd` start script now waits for the port instead of sleeping a fixed time.
4. `bluetoothd` asserts on Broadcom-only statistics. Besides the earlier `bcm_vsc.c` length asserts, `_BCM_EnhancedProfilingStatsEventParser` needed one instruction: the `cbz w0` after its prologue replaced with `nop`, so it takes its own "command failed" path (then recompute that page hash in the code signature).
5. The jobs `com.apple.bluetoothd`, `bluetoothaudiod`, `bluetoothuserd` and `BluetoothUIService` are enabled again in launchd's `disabled.plist`.

`bluetoothd` needs `BT_HCI_TRANSPORT=H4BC:POSIX:com.apple.uart.bluetooth,3000000`.
