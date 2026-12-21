# Wi-Fi does not rejoin after reboot (POCO F1, iOS 26.6.2), worked around 2026-12-20

The network is saved with auto-join on, but no join request ever reaches the driver after a reboot. `wjoin/wjoin.c` (MobileWiFi private API, entitlement `com.apple.wifi.manager-access`) is started from `sweetwake.sh` at boot and asks `wifid` to join a saved network until one is associated. Verified: reboot, no touch, associated on the fourth 30 s attempt. Why `wifid`'s own auto-join stays idle is still unknown.
