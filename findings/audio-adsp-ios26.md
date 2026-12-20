# Audio DSP on iOS 26.6.2 (POCO F1), booting and connected 2026-12-20

Branch `ios26-audio`, patch `1135`: `/dev/pmem` and `/dev/rmodem` (read-only modem partition), only with boot-arg `sweetpmem=1`. From lxsc-zk/polaris-ios26 (MIT).

- The reference's pmem bounce buffer is 4 KiB; on a 16 KiB-page kernel any write larger than 4 KiB overran it and reset the SoC. Fixed.
- DSP firmware (`adsp.*`) is copied from the phone's own modem partition through `/dev/rmodem`; none is stored here.
- With `adsp_hw.c` from `polaris-adspd` and `adsp/main.c`: PAS init, mem setup, auth and reset succeed, SMP2P READY/HANDOVER, then GLINK opens `apr_audio_svc` and `IPCRTR`.
- A second DSP boot in the same session (shutdown, then boot) does not come back; boot the phone again.

No sound yet: the Q6 playback path, the TAS2559 amplifier and the iOS audio plugin are still to do.
