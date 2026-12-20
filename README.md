<p align="center">
  <img src="tools/identity/beryl.png" width="260" alt="Beryl: iOS 26, Isaac Newton in sunglasses">
</p>

# Beryl

**Apple's iOS 26 on a Xiaomi Poco F1** (`beryllium`, Snapdragon 845, 6 GB). An experimental hobby port.

The phone boots the iOS 26.6.2 userland identifying itself as an iPhone 11 (`iPhone12,1`), on a kernel built from Apple's open-source XNU (xnu-12377) with patches for this hardware.

> [!WARNING]
> Not a usable phone. Installing it **erases Android's user data**, Apple's security model is mostly switched off, and there is root SSH access. Do not put passwords or personal data on it, including your Apple Account.

## What works (tested on the phone, 20 Dec 2026)

| Area | State |
| --- | --- |
| Boot, home screen, apps, icons, widgets | works; occasional freezes, and boot takes several minutes |
| GPU | Adreno 630 through Mesa; visual glitches remain, about 10-25 FPS while swiping |
| Wi-Fi | connects; rejoins after a reboot through a helper (`findings`: `wjoin`) |
| Location, Weather app | works, loads slowly |
| Battery, charging | works |
| Brightness | Settings and the Control Center slider (needs `brfix` from `findings`) |
| Bluetooth | turns on, scans and lists devices; pairing and audio not tested |
| Sound | the two bottom speakers play iOS sounds without stutter (`ios26-audio` kernel); it has to be started from the PC after every boot |
| Earpiece speaker, microphone | not working |
| Cellular / SIM, camera, sensors | not working |
| Storage screen | shows wrong numbers |
| Apple Account / iCloud sign-in | fails |

## Repository

| Branch | Contents |
| --- | --- |
| `ios26` | iOS 26 kernel patches (`xnu/patches-12377`), built by GitHub Actions |
| `ios26-audio` | `ios26` plus the kernel patch for the audio DSP |
| `findings` | notes from the bring-up and the userland audio sources (`research/poco-f1-ios26/`) |
| `develop` | base inherited from Bergamota (iOS 18, `xnu/patches-11215`) |

The folders, tool names (Enxerto boot loader, Renegade patcher, Heartwood kernel) and most of the build instructions come from Bergamota and are kept under their original names. See [Bergamota's README](https://github.com/ry-diffusion/Bergamota#readme) for them; they describe iOS 18 and may not match iOS 26.

## Credits

This is a fork. Most of the work it stands on is other people's:

- [ry-diffusion/Bergamota](https://github.com/ry-diffusion/Bergamota) by Moizes Sousa and contributors: the project this is forked from
- [dipa-studio/ios-sweet](https://github.com/dipa-studio/ios-sweet): the XNU-on-Snapdragon port Bergamota started from
- [TAOcroatia/Bergamota](https://github.com/TAOcroatia/Bergamota): GPU userland sources
- [ry-diffusion/Chlorophyll](https://github.com/ry-diffusion/Chlorophyll): GPU acceleration
- [lxsc-zk/polaris-ios26](https://github.com/lxsc-zk/polaris-ios26): reference for iOS 26 on Snapdragon 845
- [youzjuzi/dipper-xnu](https://github.com/youzjuzi/dipper-xnu): reference for brightness handling

Portrait: after Godfrey Kneller's 1689 painting of Isaac Newton (public domain), halftone by Bergamota, sunglasses added.

## Licence

MIT, see [LICENSE](LICENSE) and [NOTICE](NOTICE). The XNU patches are under the Apple Public Source License 2.0. No Apple iOS files or Qualcomm firmware are included; you supply your own.
