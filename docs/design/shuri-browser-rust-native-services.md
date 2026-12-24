# Shuri browser Rust native services

Status: implementation plan. The modules below are proposed; only `marathon-websearch` is confirmed to exist today.

## Existing foundation

The current Rust workspace is `crates/Cargo.toml`. It already uses thin LTO in release builds and has a `marathon-websearch` crate with `dom_query`, `dom_smoothie`, `ureq`, `tiny_http`, `serde`, `serde_json`, `libloading` and `marathon-rt`.

`marathon-websearch` provides search/content extraction and optional WPE-related integration. It is not the page renderer. Keep its existing public behavior stable while extracting any browser-owned service APIs.

## Proposed crate boundaries

Create crates only when there is a concrete caller and tested responsibility. Avoid a crate-per-struct architecture.

### `marathon-browser-core`

- Backend-neutral browser domain types and state machines.
- Tab/session identity, navigation state, load lifecycle and capability reporting.
- Typed errors and cancellation semantics.
- No Qt, Chromium, WPE or JavaScript-engine dependencies.

### `marathon-browser-storage`

- Versioned persistence for bookmarks, history metadata, sessions and recently closed tabs.
- Atomic writes, migrations, corruption recovery and bounded retention.
- Private-mode storage is memory-only and must not create persistent records.
- Never persist cookies or page credentials here; the engine profile owns them.

### `marathon-browser-downloads`

- Download job metadata, destination policy, progress, cancellation and completion state.
- Safe filename normalization, path traversal protection and collision handling.
- The engine owns the actual HTTP request and transfer stream; Rust coordinates policy and metadata without duplicating engine networking.

### `marathon-browser-security`

- URL and scheme policy, origin-scoped permission decisions, download risk metadata and safe external-protocol routing.
- Typed policy results with deny-by-default behavior.
- No homemade TLS, certificate validation or cookie store.

### Existing `marathon-websearch`

- Keep search providers, HTML extraction and readability.
- Make extraction explicitly separate from normal browser navigation.
- Do not use `ureq` or `dom_query` to pretend to render interactive websites.
- Keep any headless WPE rendering behind an explicit capability and process boundary.

## Native integration

- C++ remains the browser-engine and Qt Quick integration layer.
- Rust services expose narrow C ABI / cxx-compatible interfaces only where the repository already has a supported bridge pattern.
- Do not introduce a second async runtime solely to call a small synchronous helper.
- Avoid repeated JS -> C++ -> Rust -> C++ -> JS hops. Batch operations and return typed snapshots.
- Keep long I/O and parsing work off UI/render threads.
- Define ownership for strings, buffers, callbacks, cancellation tokens and error conversion.
- Do not hold Rust locks while calling Qt, Chromium, WPE or JS callbacks.
- Ensure shutdown cancels outstanding work and joins owned workers before unloading libraries.

## State model

Use explicit enums and structs rather than loosely related booleans:

- Browser session: normal / private / closed.
- Tab lifecycle: created / loading / interactive / background / discarded / crashed / closed.
- Download: queued / in-progress / paused / completed / failed / cancelled.
- Permission: unknown / ask / allow-once / allow-session / deny.
- Engine capability: supported / unsupported / unavailable-with-reason.

Do not make the Rust service the source of truth for engine-owned load state. Rust may store snapshots for UI/history, but the native engine emits authoritative navigation and renderer events.

## Dependencies and quality

- Prefer standard library and already approved workspace dependencies.
- Evaluate crates against QNX support, MSRV, license, maintenance and transitive dependency size before adding them.
- No speculative dependency additions.
- Use `thiserror` only if already accepted by workspace policy or a clear error-model benefit exists; do not add multiple overlapping error crates.
- Use bounded channels/queues and explicit backpressure.
- Validate all deserialized and IPC-supplied data at trust boundaries.
- Keep secrets and page content out of logs.

## Test requirements

- Unit tests for URL policy, state transitions, filename normalization and migrations.
- Property tests for serialization/migration invariants where useful.
- Fuzz targets for URL parsing, IPC payloads and imported browser data.
- Integration tests for private-mode cleanup and interrupted download recovery.
- QNX cross-compilation and on-device lifecycle tests.
- A regression test must accompany every bug fix.
- Benchmarks should measure actual user-visible latency, not only native call throughput.

## Implementation order

1. Inventory current `marathon-websearch` APIs and callers.
2. Add only the browser-core types needed by the engine adapter.
3. Add storage migrations with backward compatibility.
4. Add download coordination around engine-owned transfer callbacks.
5. Add security policy tests before wiring permissions into UI.
6. Integrate with the Qt/C++ host and existing app state.
7. Measure allocations, IPC hops, startup time and memory before optimizing.
