# Third-party code and material

hirEngine is GPL-3.0-or-later. Its source or its finished file carries parts of these projects:

| What | Where from | License |
|---|---|---|
| Interface, sounds, `libc.prx` and base of the app | [ps5-homebrew-ui](https://github.com/BlackBearRevived/ps5-homebrew-ui), (c) 2026 BlackBearReloaded, with [ps5-opengl](https://github.com/BlackBearRevived/ps5-opengl) (Mesa, MIT) and what is in its [THIRD_PARTY_NOTICES](https://github.com/BlackBearRevived/ps5-homebrew-ui/blob/a8a6346ff37b9da06a9945e7c2237dd2a6ed6c40/THIRD_PARTY_NOTICES.md) | GPL-3.0-or-later |
| `terceiros/inflate.c` and part of `app/main.cpp` | [PS5 Themes](https://github.com/Blaze414/ps5-theme), by Blaze414 | GPL-3.0-or-later |
| `instalar.h`, `entrar.h` and part of `modulo.c` | [Veyra Manager](https://github.com/odevnicolas/veyra-manager) | GPL-3.0-or-later |
| `terceiros/elfldr.c`, `pt.c` | (c) 2024 John Törnblom, through [AniketosHEN](https://github.com/xS3Cx/AniketosHEN) | GPL-3.0-or-later |
| `terceiros/hotpatch.cpp`, `x64_relocator.cpp` | (c) 2026 OnionHEN, through [AniketosHEN](https://github.com/xS3Cx/AniketosHEN) | GPL-3.0 |
| `terceiros/hde64.cpp` and `aniketos/table64.h` | Hacker Disassembler Engine 64, (c) 2008-2009 Vyacheslav Patkov | BSD 2-Clause, below |
| Inter font | [Inter](https://github.com/rsms/inter), (c) 2016 The Inter Project Authors | SIL OFL 1.1 |
| Startup code and libraries of the programs | [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk), ps5-payload-dev | GPL-3.0, with exceptions described in it |

These were also studied, to learn how the console works: ps5debug-NG, MemDBG, [LiveShell](https://github.com/ZiZc3/LiveShell),
[ps5upload](https://github.com/phantomptr/ps5upload) and [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus). The comments in the code
say what came from each.

## Hacker Disassembler Engine 64

```
Hacker Disassembler Engine 64 C
Copyright (c) 2008-2009, Vyacheslav Patkov.
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

 1. Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.
 2. Redistributions in binary form must reproduce the above copyright
    notice, this list of conditions and the following disclaimer in the
    documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE REGENTS OR
CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```
