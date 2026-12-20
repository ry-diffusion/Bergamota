# Control Center brightness slider (POCO F1, iOS 26.6.2), working 2026-12-20

The slider was greyed out because `BKSDisplayBrightnessIsBrightnessLevelControlAvailable()` returned false (the WLED is driven by a userland daemon, so iOS sees no brightness hardware). `brfix/brfix.c`, inserted into `backboardd`, makes `-[BKDisplayBrightnessController isBrightnessLevelControlAvailable]` return true. Verified after reboot: slider is white and dragging it changes the WLED value from 8 to 4095.

Note: our start script inserts the library only for the first two `backboardd` starts of a boot, so test changes after a reboot.
