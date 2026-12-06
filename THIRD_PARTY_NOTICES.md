# Third-party notices

The ESP32 component builds Lua 5.3.6, LVGL, Monocypher and Noto Sans font
subsets. These dependencies are distributed under their own terms, not
the OneStar project license. The pinned versions and hashes are in
`cmake/Dependencies.cmake`.

The downloaded LVGL source archive also contains a SimSun-derived font,
which OneStar disables and does not include in its binaries. Verify its
redistribution rights before distributing that source file.

## Nofrendo NES emulator

The OneSim NES frontend incorporates the Nofrendo core from
`third_party/nofrendo/src`, adapted from the
`Esp32-S3-nes-emulator-by-DSN` source repository.
The core and its modifications are licensed under GNU GPL version 3; its
complete license text is in `third_party/nofrendo/LICENSE`. Distributions
containing the OneSim NES core must comply with GPL-3.0 source and notice
requirements. ROM images are not included.

## Lua 5.3.6

Copyright (c) 1994-2020 Lua.org, PUC-Rio.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.

## LVGL

Copyright (c) 2021 LVGL Kft

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished
to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.

## Monocypher

Monocypher is dual-licensed under BSD-2-Clause or CC0-1.0; the BSD option is
reproduced here.

- Copyright (c) 2017-2023, Loup Vaillant
- Copyright (c) 2017-2019, Michael Savage
- Copyright (c) 2017-2023, Fabio Scotoni
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## Noto Sans SC and Noto Sans JP

The generated subset is licensed under the SIL Open Font License 1.1. Its
copyright notices and license are reproduced in
[`config/OFL-NotoSansSC.txt`](config/OFL-NotoSansSC.txt).

## Font Awesome

The LVGL Montserrat font contains Font Awesome icons.
Copyright (c) Font Awesome. Font Awesome Free font files are licensed under
the SIL Open Font License 1.1, reproduced in
[`config/OFL-NotoSansSC.txt`](config/OFL-NotoSansSC.txt).
Font Awesome brand icons are trademarks of their respective owners.

## Simulator and development tools

OneSim also uses SDL2 and libcurl; Python packaging tools use pyelftools,
Pillow and cryptography. Their respective upstream licenses and any
redistribution requirements must accompany distributions containing them.
