# Third-party notices: marathon-media-core

`marathon-media-core` links the crates below. Ship this file with any
binary or system image that contains the crate.

The crates the library already used before the photo editor (`image`,
`rusqlite`, `walkdir`, `thiserror` and their dependencies) are not listed
here yet.

## Nitro Forge: photo-engine and ignition-core

- `photo-engine` 0.1.0 (`packages/photo/rust`) and `ignition-core` 0.1.0
  (`rust/ignition-core`)
- Source: https://github.com/mikevocalz/nitro-forge at commit
  `e353eff77905209a712443119c1d5ac2f161672f`, pinned in
  `marathon-media-core/Cargo.toml`
- Licence: MIT. The text below is nitro-forge's `LICENSE` at that commit.

```text
MIT License

Copyright (c) 2026 Nitro Forge contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Crates that came in with photo-engine and the SHA-256 hash

Each crate below is offered under the MIT licence (some also under
Apache-2.0 or the Unlicense). Marathon uses them under MIT. The copyright
lines are the ones in each crate's own `LICENSE-MIT`; a crate whose
`LICENSE-MIT` has none is listed without one. The MIT permission text
that follows applies to every crate in this section.

| Crate | Version | Offered under | Copyright |
| --- | --- | --- | --- |
| `serde` | 1.0.229 | MIT OR Apache-2.0 | none stated |
| `serde_core` | 1.0.229 | MIT OR Apache-2.0 | none stated |
| `serde_derive` (build-time macro) | 1.0.229 | MIT OR Apache-2.0 | none stated |
| `serde_json` | 1.0.154 | MIT OR Apache-2.0 | none stated |
| `itoa` | 1.0.18 | MIT OR Apache-2.0 | none stated |
| `zmij` | 1.0.23 | MIT | none stated |
| `memchr` | 2.8.3 | Unlicense OR MIT | Copyright (c) 2015 Andrew Gallant |
| `sha2` | 0.11.1 | MIT OR Apache-2.0 | Copyright (c) 2016-2026 The RustCrypto Project Developers; Copyright (c) 2016 Artyom Pavlov; Copyright (c) 2009-2013 Mozilla Foundation; Copyright (c) 2006-2009 Graydon Hoare |
| `digest` | 0.11.3 | MIT OR Apache-2.0 | Copyright (c) 2017-2025 RustCrypto Developers; Copyright (c) 2017 Artyom Pavlov |
| `block-buffer` | 0.12.1 | MIT OR Apache-2.0 | Copyright (c) 2018-2025 The RustCrypto Project Developers |
| `crypto-common` | 0.2.2 | MIT OR Apache-2.0 | Copyright (c) 2021-2026 RustCrypto Developers |
| `hybrid-array` | 0.4.15 | MIT OR Apache-2.0 | Copyright (c) 2022-2026 The RustCrypto Project Developers |
| `typenum` | 1.20.1 | MIT OR Apache-2.0 | Copyright (c) 2014 Paho Lurie-Gregg |
| `cpufeatures` | 0.3.1 | MIT OR Apache-2.0 | Copyright (c) 2020-2026 The RustCrypto Project Developers |
| `libc` (Linux and macOS only, through `cpufeatures`) | 0.2.191 | MIT OR Apache-2.0 | Copyright (c) The Rust Project Developers |

```text
Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
