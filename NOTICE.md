# Guardian 2.2.2 • Third-party notices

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

## QR Code generator

Project Nayuki QR Code generator 1.8.0 is included in the source archive under the MIT license.

```text
/*
 * QR Code generator library (C)
 *
 * Copyright (c) Project Nayuki. (MIT License)
 * https://www.nayuki.io/page/qr-code-generator-library
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 * - The above copyright notice and this permission notice shall be included in
 *   all copies or substantial portions of the Software.
 * - The Software is provided "as is", without warranty of any kind, express or
 *   implied, including but not limited to the warranties of merchantability,
 *   fitness for a particular purpose and noninfringement. In no event shall the
 *   authors or copyright holders be liable for any claim, damages or other
 *   liability, whether in an action of contract, tort or otherwise, arising from,
 *   out of or in connection with the Software or the use or other dealings in the
 *   Software.
 */
```

## SQLite

The ELF includes the public-domain [SQLite 3.50.4 amalgamation](https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip). The build script pins its archive digest and specifies the compiler flags.

## Corresponding source

Download [Guardian source and build scripts](https://github.com/p1c4ss0/Guardian-PS5/releases/download/v2.2.2/Guardian-v2.2.2-source.zip) and the exact upstream sources below. The SDK archive includes its runtime, library sources, headers, license texts and build scripts.

- [PS5 payload SDK source archive](https://codeload.github.com/ps5-payload-dev/sdk/tar.gz/dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0)
- [Mbed TLS source archive](https://codeload.github.com/Mbed-TLS/mbedtls/tar.gz/refs/tags/v3.6.8)

Build instructions are in [README.md](README.md).
