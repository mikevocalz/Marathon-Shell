---
name: marathon-rust-services
description: Design and implement Rust services in Marathon's Cargo workspace, especially browser metadata, persistence, download coordination, URL policy, FFI and QNX integrations.
---

# Marathon Rust services

## Repository-first workflow

- Read `crates/Cargo.toml`, the target crate manifest, workspace lint policy and nearby implementations.
- Pacific's browser services already exist in `apps/pacific/core` (`pacific-core`: profile database, sessions, downloads, site settings, HTTPS-first, tab discard policy) and reach QML through `apps/pacific/app`. Extend them; do not add a crate that repeats one of their modules.
- `crates/marathon-websearch` is Pilot's web search service, and no part of browsing.
- `crates/marathon-browser-core` holds the tab event contract for engine adapters (`docs/design/shuri-browser-rust-native-services.md`).
- Add a crate only when it has a concrete caller, a stable responsibility and meaningful tests.

## Boundaries

- Rust may own tab/session metadata, bookmarks/history, download job metadata, safe filename handling and policy decisions.
- The selected browser engine owns page networking, TLS, cookies, cache, JavaScript, DOM and rendering.
- Do not use `ureq` + `dom_query` as a substitute for interactive browser navigation.
- Do not duplicate WebKit/Chromium cookie jars, TLS validation or HTTP caching.
- Keep Qt, Chromium and WPE implementation details out of backend-neutral Rust domain types.

## Native boundary

- Follow existing C++/Rust bridge patterns in this repository; do not introduce a new FFI framework without a demonstrated need.
- Define ownership for strings, buffers, callbacks, cancellation and errors.
- Keep ABI types explicit and versioned.
- Never hold Rust locks while calling Qt, browser-engine APIs or JS callbacks.
- Keep blocking I/O and parsing off UI/render threads.
- Avoid repeated JS -> C++ -> Rust -> C++ -> JS hops; batch operations and return typed snapshots.

## State and errors

- Use enums/discriminated states instead of loosely related booleans.
- Model cancellation and shutdown explicitly.
- Use bounded channels and queues with backpressure.
- Validate all deserialized and IPC-supplied data at trust boundaries.
- Do not log cookies, credentials, full page content or private browsing URLs.

## Quality gates

- Follow workspace Clippy lints; do not silence warnings without a documented reason.
- Add regression tests for fixes.
- Test migrations, corruption recovery, private-mode cleanup and interrupted downloads.
- Add fuzz/property tests for parsers and trust boundaries when they materially reduce risk.
- Verify QNX cross-compilation and device behavior; host-only tests do not establish QNX compatibility.
- Check dependency MSRV, license, maintenance, transitive size and target support before adding crates.
