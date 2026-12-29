# Looperlative Stereo A/B

![Ab Switch pedal](modgui/screenshot-ab-switch.png)

An LV2 pedal for the LoopPad / MOD device that sends one stereo input to one of
two stereo outputs. The output that is not selected is silent.

| | |
|---|---|
| URI | `http://looperlative.com/plugins/ab_switch` |
| Bundle | `ab_switch.lv2` |
| Audio in | 2 (L/R) |
| Audio out | 4 (A L/R, B L/R) |
| Added latency | none |
| License | GPL-3.0 |

## What it does

* **Output** picks A or B. Click the pads on the pedal, or assign the control to
  a footswitch or MIDI controller.
* Switching is a 20 ms crossfade with no jumps or corners in either output's
  gain, including when it is switched back mid-fade. That is what keeps it from
  clicking.
* Once a fade is done the selected output is a bit-exact copy of the input and
  the other is exact zeros.
* The two gains always add up to 1, so if both paths are mixed back together
  later the level stays constant through a switch.
* **Bypass** sends the input to A, whatever Output is set to, with the same
  crossfade. The pads keep showing the Output setting while bypassed.

Only what comes out of this pedal is switched. A delay or reverb after an output
keeps ringing out after you switch away from it.

## Ports

| idx | symbol | |
|---|---|---|
| 0 | `enabled` | `lv2:enabled`, driven by the bypass switch |
| 1 | `select` | 0 = A (default), 1 = B |
| 2-3 | `in_l`, `in_r` | audio in |
| 4-5 | `out_a_l`, `out_a_r` | output A |
| 6-7 | `out_b_l`, `out_b_r` | output B |

## Building

```sh
make                 # native bundle in ab_switch.lv2/
make test            # offline DSP checks
make verify          # lilv check of the native bundle
make images          # regenerate the modgui screenshot and thumbnail

./build-mod.sh                      # cross-build for the device, check, tarball
./build-mod.sh --deploy root@HOST   # ...and install into /data/mod/lv2
```

`build-mod.sh` uses the LoopPad_Unified rootfs toolchain (`LOOPPAD_ROOT`, default
`~/Sources/LoopPad_Unified`). After deploying, restart mod-host before mod-ui:

```sh
ssh root@HOST '/etc/init.d/S65modhost restart && /etc/init.d/S66modui restart'
```

## Building without the LoopPad system tree

`build-mod.sh` makes the version that runs on the LoopPad. It needs the LoopPad
system's own build tree, which is not public. To build for an ordinary Linux
computer you only need a C/C++ compiler and the LV2 headers (`lv2-dev` on Debian
and Ubuntu):

```sh
make
```

### For 64-bit ARM Linux

Ubuntu's own ARM cross-compiler works (tested on Ubuntu 24.04):

```sh
sudo apt install make gcc-aarch64-linux-gnu lv2-dev
make clean
make CC=aarch64-linux-gnu-gcc
```

This replaces any PC build in `ab_switch.lv2/`. Copy that directory to `~/.lv2/`
on the ARM computer. Built on Ubuntu 24.04, the plugin needs glibc 2.17 or newer
there. It has not been tried on a LoopPad; `build-mod.sh` is still the way to
build for that.

## License

Copyright (C) 2026 Robert Amstadt

This program is free software: you can redistribute it and/or modify it under
the terms of version 3 of the GNU General Public License, as published by the
Free Software Foundation. It comes with NO WARRANTY. See [LICENSE](LICENSE).

On the device the pedal uses the footswitch picture that ships with
[MOD Audio's mod-ui](https://github.com/mod-audio/mod-ui). It is not part of
this repository.
