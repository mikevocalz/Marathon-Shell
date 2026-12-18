# Shuri Browser | Marathon 2.0 and Rabbit R1

17 December 2026 • Product and engineering brief

**Product goal** — On every supported screen, a person can find a page, check a link, listen to a passage and return to the original paragraph without managing extra windows or retyping a query.

The following are Shuri proposals. Source numbers refer to the dated review below. Priorities favor cross-device value, input flexibility and independence from hosted services. Verify the current checkout against the source review below. They are not implementation estimates.

## Product scope

One Shuri Browser experience across Marathon 2.0 and the existing R1 app. Marathon is a first-class target. The compact R1 is one configuration. Pair the shared features in 01–16 with the layout and platform work in 17–22. Implement 17 and 18 in the first release. Use the same user-facing actions and test fixtures wherever the runtimes differ.

| Surface | Everyday browsing | Peek and Compare | Critical test |
|---|---|---|---|
| Marathon phone | Bottom address bar, compact dock, swipeable page content and a full-screen tab switcher | Temporary sheet or full-screen preview. Compare by switching between two saved positions. | Back closes the keyboard or top overlay before navigating the page. |
| Foldable cover and open canvas | Phone controls on the cover. Add a collapsible tab rail when content width permits. | On a continuous display let the user resize a split. Keep a single page by default. | Fold and unfold while editing a URL. Preserve the caret and active tab without resubmission. |
| Book posture and dual screen | Use actual safe panes and reported occlusion. Keep primary navigation in a reachable pane. | Page in one pane, preview or second tab in the other. Swap sides and open either alone. | No text, menu, permission prompt or drag handle under the hinge. Folding keeps the focused page and retains its partner. |
| Tabletop | Place content on the upper pane. Use the lower pane for the system keyboard or controls when supported. | Keep reading content visible as input opens. | Preserve draft, scroll position and focus across keyboard show, hide and rotation. |
| Marathon tablet and windowed layouts | Optional vertical tabs, keyboard shortcuts, pointer menus and drag with an accessible Move action. | Two pages side by side or article and notes. Show the focused origin and bind commands to that pane. | Shrink to phone width and expand. Both page positions survive, with no duplicate history. |
| R1 and compact handhelds | Single active page, short lists, wheel focus, touch and system keyboard. No fixed sidebar. | Full-screen Peek. Compare one result at a time. | Physical buttons stay assigned to the host. Avoid double rotation and duplicate input events. |

## The first experience to build

Open a long article and scroll halfway down. Hold a link and choose **Peek**. The preview uses the screen, with the destination domain always visible. Scroll with touch, wheel or keys. Back restores the exact article position. **Keep** promotes the preview to a normal tab. Open the address bar, select the original article, choose **Listen**, and return to it without opening another copy.

Keep the original landscape, clock, shortcuts and bottom dock. No logo or manual theme switch. Use the existing Tabs, More, address and site information surfaces. Every wheel operation needs a touch equivalent. Map hardware buttons only after checking OS ownership. Page mode scrolls, open menus move focus, and the keyboard owns text input. No simultaneous dispatch.

## Release 1 • Find, preview and read

| ID | Feature and source | Shared interaction | Proof of completion |
|---|---|---|---|
| 01 | Unified address search [4, 7] | Search URLs, open tabs, bookmarks, history and archived tabs. Rank open matches first and label Switch, Open or Search. | Selecting an open page preserves the tab count and scroll. Local suggestions work offline. Never submit local records to a search service. |
| 02 | Peek [1] | Hold a link for a temporary preview sized to the current pane with Back, Keep and Open externally. | Back preserves the parent history, scroll and drafts. Keep creates one tab. If the engine cannot retain the parent, offer Open in new tab instead. A preview still contacts the destination. |
| 03 | Pinned and inactive tabs [1, 3, 5] | Pin important pages. Move stale tab records to a searchable archive after an optional interval. Offer Undo for close. | Restore after restart. Exclude pinned, private, playing, downloading and unsaved pages. Default to manual archiving when eligibility is unknown. |
| 04 | Reader and Find [8] | Reflow supported articles into one column. Move through matches or headings with a visible position indicator. | Font resizing and orientation preserve the current section. Return to original works. Unsupported sites retain normal browsing and native Find. |
| 05 | Listen [10] | Play extracted text with platform speech. Step by paragraph in playback controls, with pause, resume and speed. | Test interruptions, back, audio focus, missing voice data and a call. No unexpected cloud upload. |
| 06 | Site controls [6, 11, 17, 18] | Tap the origin to see permissions and available protections. Offer Forget this site only when the engine can limit deletion to the stated scope. | Clearly identify affected domains and data before confirmation. Sign in to two independent test sites and confirm the other session survives. Never fall back to clearing everything. |

**Release order** — First prove 01 and 02 against the actual renderer, then 03. Reader extraction supports 04 and 05. Investigate 06 capability in parallel with the first audit. Security and privacy checks apply to every release.

## Release 2 • Organize and keep

| ID | Feature and source | Shared interaction | Proof of completion |
|---|---|---|---|
| 07 | Spaces and groups [1, 5, 6] | Switch between named workspaces in Tabs. Long-press a link to open it directly in an existing group. | Moving, renaming and restoring groups preserves tab identity and order. Spaces organize tabs. They share cookies unless separate profiles are implemented and tested. |
| 08 | Suggested groups [7] | Offer to group related tabs opened from the same parent. Preview members before applying. | Use local navigation relationships. Never silently rearrange user groups. One action reverses the change. |
| 09 | Offline reading [9] | Save a sanitized article and reading position. Show origin, saved date, size and offline state. | Open after an airplane-mode restart. No scripts, live forms or remote requests in the snapshot. Respect access restrictions and storage limits. |
| 10 | Translation [12, 15] | Translate selected text or Reader content. Toggle the original. Start with English and Spanish where supported. | Check model availability, offline behavior and failed downloads. Preserve the original. Do not silently fall back to remote processing. |
| 11 | Tracker controls [6, 11] | Provide per-site protection and an explicit reload-with-exception action if supported. | Test a broken sign-in flow and restoring protection. Display only measured blocked requests. Never claim system-wide protection. |
| 12 | Temporary sessions [11, 17] | Open an isolated private session where the engine can guarantee isolation. Separately offer automatic site cleanup after the last matching tab closes. | Test cookies, storage, previews, archive, history, restart and crash recovery. Never describe an ordinary temporary tab as private. |

## Release 3 • Ask only when invited

| ID | Feature and source | Shared interaction | Proof of completion |
|---|---|---|---|
| 13 | Ask this page [3, 14, 15] | Choose Summarize or Ask. Start with three brief points linked to the supporting paragraphs. | Show original text on tap. Mark unavailable answers. A changed page invalidates stale answers. |
| 14 | Compare selected tabs [13] | Select two or three pages and ask a specific question. Show one difference at a time with links to both sources. | An unselected fourth tab never enters context. Conflicting claims stay separate. Never fabricate missing prices, dates or citations. |
| 15 | Push-to-talk [13, 16] | Start with an explicit mic action. Show recording state and an editable transcript before search or Ask. | Test denial, cancellation, interruption and noisy inputs. A short press must never start hidden recording. Provide typed fallback. |
| 16 | Research answer [3, 13, 14] | Offer a separate sourced answer beside ordinary search, inspired by Arc Search’s former Browse for Me. | Only use a configured search provider and retrieved evidence. Surface source links and dates. Failed retrieval leaves ordinary search working. |

AI boundaries apply across 13–16. Use explicit selection, minimize transmitted text, disclose the provider and obtain consent before remote processing. Exclude private sessions, account and payment pages, passwords, form contents and hidden text. Treat page content as untrusted evidence. Model output cannot click, purchase, send, grant permissions, alter settings or invoke native actions. Keep credentials out of the app bundle. Do not ship dead controls when services are unavailable.

## Marathon integration and large-screen features

| ID | Pattern and source | Implementation | Proof of completion |
|---|---|---|---|
| 17 | Adaptive split browsing [16, 19] | Open a link beside the active page. Support swap, resize where continuous, close split and restore pair. | No accidental cross-profile split. Back, address, permissions, reload and audio target the correct pane. |
| 18 | Shell integration [23–26] | Handle incoming HTTP and HTTPS links through existing routing. Resume from the Marathon live cover and preserve its new-tab action. | Verify cold and warm links. Hide private titles, URLs and thumbnails from covers, task previews and recent items. |
| 19 | Tab rail and overview [1, 7, 20] | On wide displays expose pinned pages, groups, recently closed tabs and a searchable overview. Drag links between groups or choose Move. | Reorder and undo by touch, keyboard or pointer. Never show an empty second pane solely because the window is wide. |
| 20 | Keyboard and pointer [4, 16, 20] | Support Ctrl+L, Ctrl+T, Ctrl+W, Ctrl+Shift+T, Ctrl+F and Tab cycling via Ctrl+Tab, plus Escape. Respect host shortcuts, text editing and IME composition. | Test focus and shortcut conflicts in both panes and inside form fields. |
| 21 | Local reading handoff [21] | First ship Copy link and system Share for a selected public URL. For paired-device handoff use an existing authenticated service only if available. | Keep private tabs out. Show the receiving device and exact URL before sending. Never sync cookies or form state. No silent background sync. |
| 22 | Reading notes [8, 22] | Save a selected passage with title, URL and a return anchor. Open notes alongside an article on wide layouts or in a sheet on small displays. | Test returning after text shifts. If the anchor fails, show the saved excerpt and link. Never persist private selections. |

Schedule 19, 20 and local 21 with Release 2. Schedule 22 and optional paired transfer with Release 3. Release 1 includes manual side-by-side reading without any AI dependency.

## Existing Marathon implementation to extend

The inspected v2 branch declares the browser in apps/browser/manifest.json. BrowserApp.qml owns startup, tab restoration, history, bookmarks, legacy migration, profile switching, the live cover and deep links [23]. BrowserLogic.js already resolves input and suggests bookmarks and history [24]. MainPage.qml handles editing, scrolling and overlays [25]. WebLayer.qml imports QtWebEngine and defines normal and private profiles [26].

- Extend the existing suggestions with stable tab IDs and archive actions. Keep user defaults, the current maximum-tab setting, search engine and legacy import. Preserve the registered browser ID and user-selected default handler. Check the actual routing on target images because Marathon also documents Pacific [27].
- WebLayer.clearSiteData() currently calls clearCookiesAndCache for the normal and private profiles. It cannot implement Forget this site. Inspect the native data store and test its actual scope. Keep broad cleanup separate and clearly labeled. Omit site-specific erasure if the engine cannot honor it.
- Use Marathon.Silica, Sailfish.Silica and the platform's QML controls on native Marathon surfaces. Use NYC-Tron UI directly in compatible React Native surfaces. Share semantic tokens, command identifiers, behaviors and fixtures across hosts. Do not import React Native packages in QML or install another runtime solely for styling.

## Implementation decisions for the agent

- Audit the existing branch and mark each ID present, partial, absent or unsupported with file paths and tests. Reuse working behavior. Keep engine resources outside persisted UI state. Distinguish saved tab records, suspended renderers and closed tabs. Do not discard state merely because a timer elapsed.
- Check installed NYC-Tron exports and target support first. Prefer SearchBar for unified input, Sheet and ContextMenu for link actions, TronIconButton for the dock, AlertDialog for data deletion, and ProgressBar, EmptyState and ErrorMessage for feedback. Preserve the native renderer, IME and hardware adapter. Use semantic tokens and documented component subpaths.
- On Android WebView inspect actual AndroidX WebKit and engine feature availability [17, 18]. For other engines verify their own contracts. Measure memory with a preview open, audio active and ten saved tabs. Do not keep ten live renderers for a ten-row list. Record baseline and after measurements for launch, peak memory, wheel response and tab restoration.
- Test every supported surface in the matrix, system day/night appearance, network loss, process death and large text. Check that privacy actions never widen their stated scope. Report physical-device, emulator and simulated results separately. Include a short recording of the first experience.
- Defer permanent sidebars, simultaneous split panes and dense tab strips on R1. Preserve them on larger supported targets if already present. Defer full account sync, password vaults, extension marketplaces and autonomous browsing until separate requirements and security reviews exist.

## Evidence and platform distinctions

Arc's official schedule says mobile AI, sign-in and sync stopped on November 23, 2026. Arc is scheduled to sunset December 22. Existing Android installations can continue basic browsing [2]. Use Arc's interaction patterns independently. Peek and Spaces here are desktop precedents [1]. Chrome scopes [4] and Dia voice [16] are desktop examples adapted to a wheel. The mobile examples are labeled below. No vendor service, renderer API or physical device capability is assumed.

1. [Arc desktop and Dia • Spaces, pinned tabs and Peek](https://resources.arc.net/hc/en-us/articles/44413577819159-Arc-Sunset-Frequently-Asked-Questions)
2. [Arc Search • mobile service dates](https://resources.arc.net/hc/en-us/articles/25482329571479-Arc-for-iOS-Android-Arc-Search)
3. [Arc Search Android • historical archive search and summaries](https://resources.arc.net/hc/en-us/articles/27306904379031-Arc-Search-for-Android-Release-Notes)
4. [Chrome desktop • address bar search scopes](https://blog.google/products-and-platforms/products/chrome/search-your-tabs-bookmarks-and-history-in-the-chrome-address-bar/)
5. [Firefox Android • tab groups and inactive tabs](https://support.mozilla.org/en-US/kb/manage-tabs-firefox-android)
6. [Vivaldi 8.3 Android • direct links into a chosen stack and blocking](https://vivaldi.com/blog/vivaldi-on-mobile-8-3/)
7. [Opera Android • automatic grouping and tab search](https://blogs.opera.com/mobile/2026/07/opera-for-android-just-turned-100/)
8. [Safari iPhone • Reader](https://support.apple.com/en-ca/guide/iphone/iphdc30e3b86/27/ios/27)
9. [Safari iPhone • offline reading list](https://support.apple.com/en-gb/guide/iphone/iph1a4721132/ios)
10. [Chrome Android • Listen to this page](https://support.google.com/chrome/answer/14768725?hl=en-001)
11. [Brave Android • per-site deletion and automatic cleanup](https://brave.com/privacy-updates/37-shred-button-android/)
12. [Firefox Android • local translation](https://support.mozilla.org/en-US/kb/android-translation?redirectlocale=en-US&redirectslug=android-translation-redirect-1)
13. [Comet Android • voice and multi-tab summaries](https://www.perplexity.ai/en-GB/hub/blog/comet-for-android-is-here)
14. [Chrome Android • page questions and summaries](https://blog.google/products-and-platforms/products/chrome/gemini-in-chrome-android-auto-browse/)
15. [Samsung Browser • translation and summaries](https://www.samsung.com/us/support/answer/ANS10012964/)
16. [Dia Windows • voice and split view](https://www.diabrowser.com/changelog/windows/2026-12-17)
17. [AndroidX WebKit • profile support](https://developer.android.com/reference/androidx/webkit/ProfileStore)
18. [AndroidX WebKit • site data deletion](https://developer.android.com/reference/androidx/webkit/WebStorageCompat)

19. [Chrome desktop • side-by-side browsing](https://support.google.com/chrome/answer/16971124?hl=en-GB)
20. [Chrome Android tablets • tab switching and drag](https://blog.google/products-and-platforms/products/chrome/a-new-look-and-feel-for-chrome-on-android-tablets/)
21. [Safari • tabs across devices](https://support.apple.com/en-euro/guide/iphone/iph75da30ccf/27/ios/27)
22. [Vivaldi • browser notes](https://help.vivaldi.com/desktop/panels/notes/)
23. [Marathon v2 • BrowserApp.qml](https://github.com/mikevocalz/Marathon-Shell/blob/v2/apps/browser/BrowserApp.qml)
24. [Marathon v2 • BrowserLogic.js](https://github.com/mikevocalz/Marathon-Shell/blob/v2/apps/browser/BrowserLogic.js)
25. [Marathon v2 • MainPage.qml](https://github.com/mikevocalz/Marathon-Shell/blob/v2/apps/browser/pages/MainPage.qml)
26. [Marathon v2 • WebLayer.qml](https://github.com/mikevocalz/Marathon-Shell/blob/v2/apps/browser/components/WebLayer.qml)
27. [Marathon v2 • platform overview](https://github.com/mikevocalz/Marathon-Shell/tree/v2)
28. [Marathon adaptive layout work](https://github.com/mikevocalz/Marathon-Shell/pull/26)
29. [Marathon keyboard and rotation work](https://github.com/mikevocalz/Marathon-Shell/pull/27)
