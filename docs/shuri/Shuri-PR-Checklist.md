## Shuri Browser • Marathon 2.0 and Rabbit R1

Track implementation across Marathon phones, foldables, dual screens, tablets and compact R1. Check an item only after attaching evidence for each applicable host. Record unsupported capabilities and remaining work separately.

Keep the mountain artwork, editorial clock, shortcuts and bottom address bar. Follow system appearance. Omit the logo and manual theme switch. Use NYC-Tron UI exclusively for Shuri controls across Marathon and R1. Retain native WebEngine, input and session services. Preserve existing sessions, preferences and default handlers.

### UI/UX consistency across all releases

- [ ] Use Shuri UI/UX and relevant design, native engineering, anti-slop, accessibility and performance guidance. Identify the actual references and tools used.
- [ ] Verify NYC-Tron component imports, theme tokens and states on both hosts. Track remaining legacy controls and missing mounts. Do not ship substitute UI.
- [ ] Preserve the logo-free, system-themed start screen. Inspect controls, panels and overlays for inconsistent typography, icons, spacing, redundant decoration, invented data and inactive actions.
- [ ] Compare the same task across device sizes and both appearances. Preserve origin visibility, privacy cues, action order, scroll, focus and drafts across changes of posture.
- [ ] Exercise keyboard, wheel, touch, pointer, assistive technology, larger text, RTL and reduced motion where supported. Verify error recovery and offline behavior.
- [ ] Attach the completed evidence matrix and before/after captures for affected features. Record device versus simulation. Fix and retest regressions. Identify unverified items explicitly.

### 1 · Navigation, reading and Marathon integration

- [ ] **01 · Unified address search** — Search URLs, open tabs, bookmarks, history and archived tabs. Rank open matches first and label Switch, Open or Search. Selecting an open page preserves the tab count and scroll. Local suggestions work offline. Never submit local records to a search service.
- [ ] **02 · Peek** — Hold a link for a temporary preview sized to the current pane with Back, Keep and Open externally. Back preserves the parent history, scroll and drafts. Keep creates one tab. If the engine cannot retain the parent, offer Open in new tab instead. A preview still contacts the destination.
- [ ] **03 · Pinned and inactive tabs** — Pin important pages. Move stale tab records to a searchable archive after an optional interval. Offer Undo for close. Restore after restart. Exclude pinned, private, playing, downloading and unsaved pages. Default to manual archiving when eligibility is unknown.
- [ ] **04 · Reader and Find** — Reflow supported articles into one column. Move through matches or headings with a visible position indicator. Font resizing and orientation preserve the current section. Return to original works. Unsupported sites retain normal browsing and native Find.
- [ ] **05 · Listen** — Play extracted text with platform speech. Step by paragraph in playback controls, with pause, resume and speed. Test interruptions, back, audio focus, missing voice data and a call. No unexpected cloud upload.
- [ ] **06 · Site controls** — Tap the origin to see permissions and available protections. Offer Forget this site only when the engine can limit deletion to the stated scope. Clearly identify affected domains and data before confirmation. Sign in to two independent test sites and confirm the other session survives. Never fall back to clearing everything.
- [ ] **17 · Adaptive split browsing** — Open a link beside the active page. Support swap, resize where continuous, close split and restore pair. No accidental cross-profile split. Back, address, permissions, reload and audio target the correct pane.
- [ ] **18 · Shell integration** — Handle incoming HTTP and HTTPS links through existing routing. Resume from the Marathon live cover and preserve its new-tab action. Verify cold and warm links. Hide private titles, URLs and thumbnails from covers, task previews and recent items.

### 2 · Organization, privacy and wide layouts

- [ ] **07 · Spaces and groups** — Switch between named workspaces in Tabs. Long-press a link to open it directly in an existing group. Moving, renaming and restoring groups preserves tab identity and order. Spaces organize tabs. They share cookies unless separate profiles are implemented and tested.
- [ ] **08 · Suggested groups** — Offer to group related tabs opened from the same parent. Preview members before applying. Use local navigation relationships. Never silently rearrange user groups. One action reverses the change.
- [ ] **09 · Offline reading** — Save a sanitized article and reading position. Show origin, saved date, size and offline state. Open after an airplane-mode restart. No scripts, live forms or remote requests in the snapshot. Respect access restrictions and storage limits.
- [ ] **10 · Translation** — Translate selected text or Reader content. Toggle the original. Start with English and Spanish where supported. Check model availability, offline behavior and failed downloads. Preserve the original. Do not silently fall back to remote processing.
- [ ] **11 · Tracker controls** — Provide per-site protection and an explicit reload-with-exception action if supported. Test a broken sign-in flow and restoring protection. Display only measured blocked requests. Never claim system-wide protection.
- [ ] **12 · Temporary sessions** — Open an isolated private session where the engine can guarantee isolation. Separately offer automatic site cleanup after the last matching tab closes. Test cookies, storage, previews, archive, history, restart and crash recovery. Never describe an ordinary temporary tab as private.
- [ ] **19 · Tab rail and overview** — On wide displays expose pinned pages, groups, recently closed tabs and a searchable overview. Drag links between groups or choose Move. Reorder and undo by touch, keyboard or pointer. Never show an empty second pane solely because the window is wide.
- [ ] **20 · Keyboard and pointer** — Support Ctrl+L, Ctrl+T, Ctrl+W, Ctrl+Shift+T, Ctrl+F and Tab cycling via Ctrl+Tab, plus Escape. Respect host shortcuts, text editing and IME composition. Test focus and shortcut conflicts in both panes and inside form fields.
- [ ] **21 · Local reading handoff** — First ship Copy link and system Share for a selected public URL. For paired-device handoff use an existing authenticated service only if available. Keep private tabs out. Show the receiving device and exact URL before sending. Never sync cookies or form state. No silent background sync.

### 3 · Optional assistance and notes

- [ ] **13 · Ask this page** — Choose Summarize or Ask. Start with three brief points linked to the supporting paragraphs. Show original text on tap. Mark unavailable answers. A changed page invalidates stale answers.
- [ ] **14 · Compare selected tabs** — Select two or three pages and ask a specific question. Show one difference at a time with links to both sources. An unselected fourth tab never enters context. Conflicting claims stay separate. Never fabricate missing prices, dates or citations.
- [ ] **15 · Push-to-talk** — Start with an explicit mic action. Show recording state and an editable transcript before search or Ask. Test denial, cancellation, interruption and noisy inputs. A short press must never start hidden recording. Provide typed fallback.
- [ ] **16 · Research answer** — Offer a separate sourced answer beside ordinary search, inspired by Arc Search’s former Browse for Me. Only use a configured search provider and retrieved evidence. Surface source links and dates. Failed retrieval leaves ordinary search working.
- [ ] **22 · Reading notes** — Save a selected passage with title, URL and a return anchor. Open notes alongside an article on wide layouts or in a sheet on small displays. Test returning after text shifts. If the anchor fails, show the saved excerpt and link. Never persist private selections.

### Review criteria

- Test phone, cover, unfolded, book, dual-screen, tabletop, tablet and R1 layouts. Preserve focused tab, scroll and address selection through resizing, rotation and keyboard transitions.
- Verify preview dismissal and promotion, private-cover redaction, cold and warm deep links, offline restart, renderer eviction and restoration. Report startup and peak memory against baseline.
- Keep Forget this site separate from the existing WebLayer.clearSiteData() action, which targets both profiles. Prove unrelated sessions survive.
- Require explicit scope and consent for remote assistance. Exclude private pages, credentials and forms. Treat web content as untrusted. Keep browsing usable with no AI provider.
- Separate local sharing from paired transfer. Only enable paired transfer with an authenticated service and explicit confirmation of destination and URL.
- Attach builds, test results and captures. Distinguish hardware tests from simulations.
