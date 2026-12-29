# Guardian 2.0 beta • Third-party notices

Guardian is distributed under the GNU General Public License, version 3 only (GPL-3.0-only). See [LICENSE](LICENSE). The upstream components retain their own notices and licenses. This software comes without warranty.

## PS5 payload SDK

The ELF links startup code and dynamic loading support from [SDK revision dfcd88c5](https://github.com/ps5-payload-dev/sdk/tree/dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0), including code copyright 2023–2026 John Törnblom and copyright 2026 John Törnblom, idlesauce, and sleirsgoevy. These files are GPL-3.0-or-later. The SDK's FreeBSD headers retain their own notices. No console firmware or proprietary system libraries are included.

The linked SDK files `libc/gmtime.c` and `libc/strcasestr.c` use the following MIT notice.

Copyright © 2005-2020 Rich Felker, et al.

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## Mbed TLS 3.6.8

Copyright The Mbed TLS Contributors. The linked library code is offered under Apache-2.0 OR GPL-2.0-or-later. For this distribution we use the GPL option at version 3. See [MBEDTLS-LICENSE.txt](MBEDTLS-LICENSE.txt). The upstream code is unmodified. Guardian supplies its own build configuration.

## Corresponding source

Download [Guardian source and build scripts](https://github.com/p1c4ss0/Guardian-PS5/releases/download/v2.0-beta/Guardian-v2.0-beta-source.zip) and the exact upstream sources below. The SDK archive includes its runtime, library sources, headers, license texts and build scripts.

- [PS5 payload SDK source archive](https://codeload.github.com/ps5-payload-dev/sdk/tar.gz/dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0)
- [Mbed TLS source archive](https://codeload.github.com/Mbed-TLS/mbedtls/tar.gz/refs/tags/v3.6.8)

Build instructions are in [README.md](README.md).
