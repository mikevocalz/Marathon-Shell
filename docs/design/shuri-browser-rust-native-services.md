# Shuri browser Rust native services

Status: one crate added (`marathon-browser-core`), built and tested on a development host only. Nothing here has been cross-built for QNX or run on a Rabbit R1.

## What already exists

Pacific, the browser on `main`, already has its Rust services. Read them before adding any.

| Where | What it owns |
| --- | --- |
| `apps/pacific/core` (`pacific-core`, its own Cargo workspace) | Profile database on SQLite (`db`), history and frecency, bookmarks, address-bar suggestions and search engines, the session file (`session`), the live-tab budget and discard policy (`lifecycle`), content blocking, HTTPS-first (`https`), reader mode, download records and safe file names (`downloads`), site settings, clearing private data (`privacy`), the Shoal Keys autofill client. One error type, `pacific_core::Error`, on `thiserror`. |
| `apps/pacific/app` (`shipwright-pacific`, its own Cargo workspace) | The QML plugin `Shipwright.Pacific 1.0` through CXX-Qt 0.10: the `Pacific` singleton, `TabModel`, `SuggestionModel`, `PacificList`. One core thread (`worker.rs`) owns the databases, the session store and the filter engine; results return through `CxxQtThread::queue`. |
| `apps/pacific/webview` (C++) | The page: WPE WebKit in a Qt Quick item, the profile, requests and downloads as the engine reports them. |
| `crates/marathon-websearch` | Pilot's web search service on `127.0.0.1:8089`: DuckDuckGo's HTML results and page text, rendered headless in WPE when a page needs JavaScript. It is a search service for the assistant, and no part of browsing. |

`pacific-core` keeps private tabs in an in-memory database and never writes them to the session file (`apps/pacific/core/src/session.rs`, `apps/pacific/README.md`).

An earlier draft of this document proposed three new crates: `marathon-browser-storage`, `marathon-browser-downloads` and `marathon-browser-security`. Each would have duplicated a `pacific-core` module listed above, so they are dropped. Storage, download and policy work for Shuri goes into `pacific-core`.

## What this change adds

`crates/marathon-browser-core` is the one piece `pacific-core` does not have: the order in which an engine may report events for a tab.

`pacific-core::lifecycle` decides which background tabs to discard. It takes each tab's condition as booleans (`live`, `foreground`), and `TabModel` stores `loading` and `live` the same way. Nothing checks that an engine's reports are consistent, which matters once a second engine adapter has to produce the same reports as the first.

The crate has no dependencies and three types:

- `TabState` is `Open { visibility, renderer }` or `Closed`. `visibility` is foreground or background. `renderer` is idle, loading, discarded or crashed.
- `TabEvent` is what an adapter reports. The events are the ones Pacific's web view already has:

  | `TabEvent` | Pacific web view (`apps/pacific/webview/src`) |
  | --- | --- |
  | `NavigationStarted` | `LoadRequest::Started` |
  | `NavigationSucceeded` | `LoadRequest::Succeeded` |
  | `NavigationFailed` | `LoadRequest::Failed` |
  | `NavigationStopped` | `LoadRequest::Stopped` |
  | `Backgrounded`, `Foregrounded` | `active` changing |
  | `Discarded` | `webProcessTerminated(TerminatedByApi)` |
  | `RendererCrashed` | `webProcessTerminated(Crashed)` or `(ExceededMemoryLimit)` |
  | `RendererRestarted` | `webProcessRunningChanged` to running |
  | `Closed` | the view is destroyed |

- `TabState::apply(event)` returns the next state, or a `TransitionError { from, event }` when the event cannot follow the state. It takes the state by value, so a rejected event changes nothing.

The rules it enforces:

- A navigation ends once, by succeeding, failing or being stopped. Stopping is how a navigation is cancelled. A new navigation supersedes the one in flight.
- Loading and visibility are independent: a tab opened in the background loads there.
- Only a background tab is discarded, as in `pacific-core::lifecycle`. A discarded or crashed tab accepts nothing but a renderer restart or a close.
- A closed tab accepts nothing.

The crate does not hold URLs, titles, cookies or any page data, and has no engine names in it. It issues no commands to an engine: both adapters are C++ and call their engine directly, so a Rust trait for that would have no implementor.

### Not done

Nothing on `main` calls the crate yet. Its first caller is the engine adapter work: the WPE adapter feeds it the events in the table, and `TabModel`'s `loading` and `live` are derived from `TabState`. Until that lands, the crate is tested only by its own unit tests.

## Rules for Rust browser services

- The engine owns DOM, JavaScript, TLS, cookies, cache, storage and page networking. Rust does not duplicate them, and does not use `ureq` or `dom_query` to stand in for navigation.
- C++ is the engine and Qt Quick layer. Rust reaches QML through CXX-Qt, as `apps/pacific/app` does. Do not add a second bridge framework.
- Slow work runs on the core thread or the tokio runtime that `apps/pacific/app` already has. Do not add another runtime to call a synchronous helper.
- Do not hold a Rust lock while calling Qt, the engine or a JS callback.
- Batch calls across the JS, C++ and Rust boundaries and return typed snapshots.
- Shutdown cancels outstanding work and joins the workers a service owns before its library is unloaded.
- The engine's events are authoritative. Rust may keep a snapshot for the UI or for history, and is never the source of truth for load state.
- Use enums for states, bounded queues with backpressure, and validate everything deserialized or received over IPC.
- Keep cookies, credentials, page content and private-tab URLs out of logs.
- Before adding a dependency, check QNX target support, MSRV, licence, maintenance and transitive size.

## Tests

- `marathon-browser-core`: one unit test per rule above, run by `Rust_Crates` in CI.
- `pacific-core` and `shipwright-pacific` keep their own suites (`Rust_PacificCore`, `Rust_PacificApp`).
- A bug fix comes with a regression test.
- Host tests say nothing about QNX. A QNX claim needs a cross-build and a run on a named R1 image.
