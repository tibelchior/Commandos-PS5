# Licences

The port's scripts and title code are under the GNU GPL version 3 (`LICENSE`), except where a row below says otherwise.

## What this repository contains

| Path | Is | Terms |
| --- | --- | --- |
| `build.sh`, `tools/`, `docker/`, `ps5/glue/`, `ps5/*.c`, `ps5/patches/`, `ps5/shim/`, `ps5/stubs/` | Code of this port, much of it carried over from earlier PS5 ports | GPL-3.0, except the rows below |
| `patches/commandos-ps5.patch` | Changes to the recompilation project | MIT, as that project |
| `ps5/glue/perf_panel.h` | Performance panel | MIT, see below |
| `third_party/stb/stb_truetype.h` | [stb](https://github.com/nothings/stb) | Public domain or MIT (text at the end of the file) |
| `third_party/fonts/` | Liberation fonts | SIL Open Font License 1.1 (`third_party/fonts/LICENSE-Liberation`) |

## What is fetched at build time

| Part | Project | Licence |
| --- | --- | --- |
| Recompilation project and win32hle runtime | [Commandos-Ammo-Pack-recompilation](https://github.com/Norther85/Commandos-Ammo-Pack-recompilation-win11-mac), at the commit in `tools/pins.env` | MIT; third-party files in it keep their own notices (`pcrecomp/NOTICE`) |
| SDL2 | libsdl.org | zlib |
| FFmpeg 7.1.1 (decoders only) | ffmpeg.org | LGPL 2.1 or later |
| Vulkan driver | RADV from [PS5_Mesa](https://github.com/mihawk-99/PS5_Mesa), linked by [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) | MIT (Mesa); the stack's tools GPL-3.0 |
| Platform layer and SDK | [PS5_PayloadSDK](https://github.com/mihawk-99/PS5_PayloadSDK) | GPL-3.0 |

## A built title

`eboot.bin`, as built and as released, holds the game's own program translated from `comandos.exe`. That part
belongs to the game's owners and no licence here covers it, nor the game artwork used for the console icon and
background. A release holds no game files. If a rights holder objects, the release is withdrawn.

## Performance panel (outrun2-decomp)

The performance panel (L3+R3), in `ps5/glue/perf_panel.h`, takes its look and its 10-second history from the performance overlay of
[r4dius/outrun2-decomp](https://github.com/r4dius/outrun2-decomp) (commit 260995b) by r4dius and contributors. Its
README releases it under the MIT License and asks that reuse keeps a reference to the project and its contributors.
The `LICENSE` file that README mentions was not in the repository at that commit, so the standard MIT text follows.

Copyright (c) r4dius and contributors (outrun2-decomp)

> Permission is hereby granted, free of charge, to any person obtaining a copy of this
> software and associated documentation files (the "Software"), to deal in the Software
> without restriction, including without limitation the rights to use, copy, modify,
> merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
> permit persons to whom the Software is furnished to do so, subject to the following
> conditions:
>
> The above copyright notice and this permission notice shall be included in all copies
> or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
> INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
> PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
> HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
> CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE
> OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
