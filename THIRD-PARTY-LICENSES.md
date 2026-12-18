# Third-party licences

acfx is licensed under GPL-3.0 (`LICENSE`). This file records every third-party dependency the repository pins, with its
pin, its licence and where the licence text is, as read from each dependency's own source at the pinned ref (2026-12-18).
Every dependency is fetched by CPM (`cmake/CPM.cmake`, `cmake/dependencies.cmake`); the repository has no git submodules
and vendors no third-party code. Design record `docs/superpowers/specs/2026-12-08-a-type-encoder-acfx-design.md` §8 asks
for this record; it is not legal advice, and §8's legal review stays the operator's.

**Flagged for the operator** (details under "Licence questions" below):
1. libDaisy's ST USB device and host stacks and ST glue files are under ST's SLA0044, which forbids GPL terms: a Daisy
   firmware binary built with them cannot be conveyed under GPL-3.0 as it stands.
2. JUCE 8 is AGPL-3.0 or a commercial licence: the workbench and plugin binaries are effectively AGPL-3.0 combined works
   (GPL-3.0 §13).
3. Teensy Audio Library: `control_ak4558.cpp` and `.h` carry a copyright and no licence grant, and the Teensy build's
   glob compiles them.
4. Teensy cores: most PJRC files add a condition to MIT (PJRC devices in a device list), and `core_cmInstr.h` (reached
   through `arm_math.h`) carries an old ARM licence with no general grant.

## Dependencies

| Dependency | Pin | Licence | Licence text | Used by |
|---|---|---|---|---|
| CPM.cmake | v0.40.5 (cd28d445aeb4cecd9d10d63a55a52bcbdd8bf17e; the bootstrap file's SHA-256 c46b876a… is pinned in `cmake/CPM.cmake`) | MIT | https://github.com/cpm-cmake/CPM.cmake/blob/cd28d445aeb4cecd9d10d63a55a52bcbdd8bf17e/LICENSE | the build only (not linked) |
| DaisySP | 599511b740f8f3a9b8db72a0642aa45b8a23c3a3 | MIT (DaisySP, with Plaits and Soundpipe code under the same file) | https://github.com/electro-smith/DaisySP/blob/599511b740f8f3a9b8db72a0642aa45b8a23c3a3/LICENSE | the core, every target |
| ↳ DaisySP-LGPL (DaisySP's submodule) | c89d380c62620d6fee9105c5035e081c9b7ea843 | LGPL-2.1 | https://github.com/electro-smith/DaisySP-LGPL/blob/c89d380c62620d6fee9105c5035e081c9b7ea843/LICENSE | fetched, never compiled |
| doctest | v2.5.2 (6804767ee637789db8a5cb281381cae98dc36906) | MIT | https://github.com/doctest/doctest/blob/6804767ee637789db8a5cb281381cae98dc36906/LICENSE.txt | host tests |
| nlohmann/json | v3.11.3 (9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03) | MIT (embedding MIT-licensed Hoehrmann UTF-8 decoder and Grisu2, and Hedley) | https://github.com/nlohmann/json/blob/9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03/LICENSE.MIT | host tests and tools |
| dr_wav (dr_libs) | wav-0.14.6 (35b5c392cc15456736c440a68dbe073178bbffe0), dr_wav v0.14.6, 2026-10-31 | Unlicense OR MIT-0 | below; https://github.com/mackron/dr_libs/blob/35b5c392cc15456736c440a68dbe073178bbffe0/dr_wav.h#L8658-L8705 | the `atype` CLI and its tests |
| JUCE | 8.0.14 (2cdfca8feb300fb424002ba2c2751569e5bacb64) | AGPL-3.0 OR the commercial JUCE 8 licence; bundled code below | https://github.com/juce-framework/JUCE/blob/2cdfca8feb300fb424002ba2c2751569e5bacb64/LICENSE.md | the workbench and the plugin |
| clap-juce-extensions | 16e9d4ca7b1e86c76e04584b2c08e85a764bcda8 | MIT | https://github.com/free-audio/clap-juce-extensions/blob/16e9d4ca7b1e86c76e04584b2c08e85a764bcda8/LICENSE.md | the plugin (CLAP) |
| ↳ CLAP SDK 1.2.7 (its submodule) | 29ffcc273be7c7c651f6c9953b99e69700e2387a | MIT | https://github.com/free-audio/clap/blob/29ffcc273be7c7c651f6c9953b99e69700e2387a/LICENSE | the plugin |
| ↳ clap-helpers (its submodule) | a61bcdf0ecc2c8db1e80bfe8bf9cb7e8d9fd2bbc | MIT | https://github.com/free-audio/clap-helpers/blob/a61bcdf0ecc2c8db1e80bfe8bf9cb7e8d9fd2bbc/LICENSE | the plugin |
| libDaisy | c02245d22b38acad3916d9c2f156bcba34fa15af | MIT (its own code); bundled code below, **some SLA0044** | https://github.com/electro-smith/libDaisy/blob/c02245d22b38acad3916d9c2f156bcba34fa15af/LICENSE | the Daisy firmware |
| Teensy cores | a664effb008d1ac8d8f00f3f19b47c0d1ea46e3b | per file, no repository licence: mostly MIT with a PJRC condition; LGPL-2.1-or-later, Apache-2.0, BSD-3-Clause and MIT files; one old ARM licence; some files without a notice | per file, e.g. https://github.com/PaulStoffregen/cores/blob/a664effb008d1ac8d8f00f3f19b47c0d1ea46e3b/teensy4/analog.c#L1-L29 | the Teensy firmware |
| Teensy Audio Library | 3039be2773e86daf1f381a1e8bdc1e6a55ed11f1 | per file, no repository licence: MIT (most with a "development funding notice" to be kept); **two files without a grant** | per file, e.g. https://github.com/PaulStoffregen/Audio/blob/3039be2773e86daf1f381a1e8bdc1e6a55ed11f1/mixer.cpp#L1-L24 | the Teensy firmware |
| TinyUSB | 0.21.0 (dae3f9a366bfcddbf9dcf1b48d7500286a849539) | MIT | https://github.com/hathach/tinyusb/blob/dae3f9a366bfcddbf9dcf1b48d7500286a849539/LICENSE | the Nucleo firmware |
| cmsis_device_f4 | v2.6.11 (0fa0e489e053fa1ca7790bb40b4d76458f64c55d) | Apache-2.0 | https://github.com/STMicroelectronics/cmsis_device_f4/blob/0fa0e489e053fa1ca7790bb40b4d76458f64c55d/LICENSE.md | the Nucleo firmware (headers) |
| CMSIS_5 | 5.9.0 (2b7495b8535bdcb306dac29b9ded4cfb679d7e5c) | Apache-2.0 | https://github.com/ARM-software/CMSIS_5/blob/2b7495b8535bdcb306dac29b9ded4cfb679d7e5c/LICENSE.txt | the Nucleo firmware (`CMSIS/Core/Include`) |

Apache-2.0 code may be combined into a GPL-3.0 program (one way); MIT, MIT-0, the Unlicense, BSD-3-Clause, Zlib and
LGPL-2.1 are GPL-3.0-compatible.

Development-only, never built into a program: the TypeScript research tools' devDependencies
(`tools/a-type-encoder-research/package.json`, `bun.lock`): typescript 5.9.3 (Apache-2.0), @types/bun and bun-types
1.3.8, @types/node 26.6.12, undici-types 8.9.0 (MIT), per the npm registry.

### Bundled in libDaisy (at the submodule commits recorded at c02245d)

| Part | Pin | Licence | Compiled |
|---|---|---|---|
| CMSIS_5 (`Drivers/CMSIS_5`) | 2b7495b | Apache-2.0 | yes |
| cmsis_device_h7 | 6dac8c24d7b38ab20806d27dd7d8285a6433b8f7 | Apache-2.0 (`LICENSE.md`) | yes |
| stm32h7xx_hal_driver (and the patched `stm32h7xx_ll_sdmmc.c`) | 404a70d4c19c124636c78801ff7c0dbc87bc4256 | BSD-3-Clause (`LICENSE.md`) | yes |
| stm32_mw_usb_device | 7b5e6886d2f11ad15d2b46364e8a96984358f639 | **SLA0044 Rev5**, https://github.com/STMicroelectronics/stm32_mw_usb_device/blob/7b5e6886d2f11ad15d2b46364e8a96984358f639/LICENSE.md | yes (core, ctlreq, ioreq, patched CDC) |
| STM32_USB_Host_Library (`Middlewares/ST/`) | vendored | **SLA0044** ("licensed by ST under Ultimate Liberty license SLA0044") | yes (core, MSC, MIDI) |
| ST files in libDaisy's own `src/` (`src/usbd/*`, `src/usbh/usbh_conf.*`, `src/util/usbh_diskio.*`, `src/util/sd_diskio.c`, `src/sys/ffconf.h`) | c02245d | **SLA0044** | yes |
| FatFs R0.12c (`Middlewares/Third_Party/FatFs`) | vendored | ChaN's BSD-style licence (keep the notice); ST glue files BSD-3-Clause | yes |
| ST startup and system files (`core/startup_stm32h750xx.s`, `src/sys/system_stm32h7xx.c`, `src/sys/stm32h7xx_hal_conf.h`) | c02245d | BSD-3-Clause | yes |
| CMSIS-DSP | 3a04f817a4380c00ff51f9bcdc6c4e4bb7a18b80 | Apache-2.0 | no |
| googletest | 9d43b27f7a873596496a2ea70721b3f9eb82df01 | BSD-3-Clause | no (libDaisy's tests) |

### Bundled in JUCE, as its `LICENSE.md` lists them (what the workbench and plugin compile)

zlib and pnglib (Zlib); jpglib (IJG licence: a binary-only distribution must state "this software is based in part on
the work of the Independent JPEG Group"); FLAC and Ogg Vorbis (BSD); HarfBuzz ("Old MIT"); SheenBidi (Apache-2.0); the
VST3 SDK (MIT, Steinberg 2025); AudioUnitSDK (Apache-2.0, macOS only). Not compiled by acfx: ASIO (`JUCE_ASIO` is off) and
AAX (not among the formats).

## Licence questions (for the operator and §8's legal review)

**libDaisy's SLA0044 code: not compatible with GPL-3.0.** SLA0044 clause 4: "This software or any part thereof,
including modifications and/or derivative works of this software, must be used and execute solely and exclusively on
or in combination with a microcontroller or microprocessor device manufactured by or for STMicroelectronics." Clause 5:
"No use, reproduction or redistribution of this software partially or totally may be done in any manner that would
subject this software to any Open Source Terms. 'Open Source Terms' shall mean any open source license which requires as
part of distribution of software that the source code of such software is distributed therewith … such as for example
GNU General Public License (GPL) …". The Daisy adapter links libDaisy's `daisy` target, which links the USB device and
host libraries and FatFs; `DaisySeed` holds a `UsbHandle`, so the USB device code very likely ends up in the firmware
(no linked binary was inspected). Options: a GPL-3.0 §7 additional permission for these libraries, a Daisy build without
libDaisy's USB and FatFs parts, or no distribution of Daisy binaries.

**JUCE 8: AGPL-3.0 or commercial.** `LICENSE.md`: "The JUCE Framework modules are dual-licensed under the AGPLv3 and the
commercial JUCE licence." GPL-3.0 §13 allows combining a GPL-3.0 work with an AGPL-3.0 one, and "the special requirements
of the GNU Affero General Public License, section 13, concerning interaction through a network will apply to the
combination as such": the workbench and plugin binaries are, in effect, AGPL-3.0. acfx's `LICENSE` does not say "or
later"; JUCE's says "AGPLv3".

**Teensy Audio Library.** `control_ak4558.cpp` and `control_ak4558.h` say only "Copyright 2015, Michele Perla", with no
licence grant (all rights reserved); the Teensy build's `*.cpp` glob compiles them. Excluding them from the glob would
remove the question. `data_bandlimit_step.c` has no notice at all. The MIT files require that "the above copyright
notice, development funding notice, and this permission notice shall be included in all copies"; the request to buy
Teensy hardware is not a condition.

**Teensy cores.** About 80 PJRC files add to MIT: "2. If the Software is incorporated into a build system that allows
selection among a list of target devices, then similar target devices manufactured by PJRC.COM must be included in the
list of target devices and selectable in the same manner." This is arguably a further restriction under GPL-3.0 §10;
it is narrow and probably not triggered by acfx's build. `core_cmInstr.h` (included through `arm_math.h`, which the
compiled `delay.c` includes): "ARM Limited (ARM) is supplying this software for use with Cortex-M processor based
microcontrollers. This file can be freely distributed within development tools that are supporting such ARM based
processors." It has no general grant to modify or redistribute. 23 files carry no notice.

## dr_wav's licence text

The text, as it stands at the end of `dr_wav.h` (v0.14.6):

```text
This software is available as a choice of the following licenses. Choose
whichever you prefer.

===============================================================================
ALTERNATIVE 1 - Public Domain (www.unlicense.org)
===============================================================================
This is free and unencumbered software released into the public domain.

Anyone is free to copy, modify, publish, use, compile, sell, or distribute this
software, either in source code form or as a compiled binary, for any purpose,
commercial or non-commercial, and by any means.

In jurisdictions that recognize copyright laws, the author or authors of this
software dedicate any and all copyright interest in the software to the public
domain. We make this dedication for the benefit of the public at large and to
the detriment of our heirs and successors. We intend this dedication to be an
overt act of relinquishment in perpetuity of all present and future rights to
this software under copyright law.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

For more information, please refer to <http://unlicense.org/>

===============================================================================
ALTERNATIVE 2 - MIT No Attribution
===============================================================================
Copyright 2023 David Reid

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
