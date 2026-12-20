.pragma library

const historyLimit = 100;
const suggestionLimit = 8;
const closedTabLimit = 8;
const archivedTabLimit = 32;

const searchEngines = [
    { name: "Google", url: "https://www.google.com/search?q=" },
    { name: "DuckDuckGo", url: "https://duckduckgo.com/?q=" },
    { name: "Bing", url: "https://www.bing.com/search?q=" },
    { name: "Brave Search", url: "https://search.brave.com/search?q=" },
    { name: "Ecosia", url: "https://www.ecosia.org/search?q=" }
];

const homepages = [
    { name: "Google", url: "https://www.google.com" },
    { name: "DuckDuckGo", url: "https://duckduckgo.com" },
    { name: "Bing", url: "https://www.bing.com" },
    { name: "Blank page", url: "about:blank" }
];

function parseList(json) {
    try {
        const v = JSON.parse(json);
        return Array.isArray(v) ? v : [];
    } catch (e) {
        return [];
    }
}

function isWebUrl(url) {
    return /^(https?:\/\/|about:)/i.test(String(url || ""));
}

// http and https look the same once the bar shows only the host.
function schemeBadge(url) {
    const u = String(url || "");
    if (/^https:\/\//i.test(u))
        return "secure";
    if (/^http:\/\//i.test(u))
        return "insecure";
    return "none";
}

// The authority ends at the first / ? or #, so "https://evil.com?x=@paypal.com"
// reads evil.com. The port stays: it is part of where you are.
function displayHost(url) {
    const u = String(url || "");
    const m = u.match(/^[a-zA-Z][a-zA-Z0-9+.-]*:\/\/([^\/?#]+)/);
    if (!m)
        return u;
    return m[1].replace(/^.*@/, "").replace(/^www\./, "");
}

// What the address field's text opens: { url } or { error }.
function resolveInput(text, searchEngineUrl) {
    const input = String(text || "").trim();
    if (!input)
        return { error: "" };
    const scheme = input.toLowerCase().split(":")[0];
    if (/^(javascript|data|file):/i.test(input))
        return { error: qsTr("Browser can't open %1: addresses").arg(scheme) };
    let url = input;
    if (!isWebUrl(input))
        url = looksLikeAddress(input) ? "https://" + input : searchEngineUrl + encodeURIComponent(input);
    if (!isWebUrl(url))
        return { error: qsTr("Browser can't open this address") };
    return { url: url };
}

// Shell routes are not address-bar input. They may only carry an explicit
// HTTP(S) URL; never turn malformed or non-web routes into search queries.
function externalHttpUrl(value) {
    if (typeof value !== "string")
        return "";
    const url = value.trim();
    if (!url || url.length > 4096 || !/^https?:\/\/[^/?#\s]+(?:[/?#][^\s]*)?$/i.test(url))
        return "";
    const authority = url.match(/^https?:\/\/([^/?#]+)/i);
    if (!authority || authority[1].includes("@") || /[\\\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/.test(url))
        return "";
    return url;
}

// Cold launches place the route and JSON parameters in context properties;
// warm launches deliver the same values through Navigation. Accept both the
// URI-as-route form used by scheme handlers and the {url} parameter form.
function routedHttpUrl(route, params) {
    const direct = externalHttpUrl(route);
    if (direct)
        return direct;
    let values = params;
    if (typeof values === "string") {
        try {
            values = JSON.parse(values);
        } catch (_) {
            return "";
        }
    }
    return values && typeof values === "object" ? externalHttpUrl(values.url) : "";
}

// A bare host: has a dot, or is localhost, or carries a port; no spaces.
function looksLikeAddress(text) {
    return /^(localhost|[^\s\/:?#]+\.[^\s\/:?#]+|[^\s\/:?#]+:\d+)(:\d+)?([\/?#]\S*)?$/i.test(String(text || ""));
}

// "" when the text isn't a web address.
function homepageFromInput(text) {
    const url = String(text || "").trim();
    if (/^(https?:\/\/\S+|about:\S+)$/i.test(url))
        return url;
    return looksLikeAddress(url) ? "https://" + url : "";
}

const recentLimit = 6;

// A record can remain in the user's library without appearing in previews.
// Exclude credentials, sign-in links and control characters, including escapes.
function canPreview(url) {
    if (typeof url !== "string" || !/^https?:\/\/[^/?#]+/i.test(url))
        return false;
    // Inspect the original authority before decoding an escaped separator.
    // Never navigate to the decoded copy. It is only used to screen previews.
    let candidate = url;
    for (let depth = 0; depth <= 3; ++depth) {
        if (/[\\\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/.test(candidate) || /^https?:\/\/[^/?#]*@/i.test(candidate))
            return false;
        if (/[/?#;&](?:oauth2?|callback|reset-password|magic-link|token|access_token|id_token|refresh_token|session|jsessionid|password|code|api[_-]?key|authorization|x-amz-signature|x-goog-signature)(?:[=/;?&#]|$)/i.test(candidate))
            return false;
        if (!candidate.includes("%") || (depth && !/%[0-9a-f]{2}/i.test(candidate)))
            return true;
        if (depth === 3)
            return false;
        try {
            candidate = decodeURIComponent(candidate);
        } catch (_) {
            return false;
        }
    }
    return false;
}

// A single public destination can be reopened during this session. Never
// retain credentials, callbacks, searches, fragments or private destinations.
function reopenableUrl(tab, privateMode) {
    return !privateMode && tab && !tab.isCrashed && !tab.loadError && !tab.isLoading &&
        canPreview(tab.url) && !/[?#]/.test(tab.url) ? tab.url : "";
}

function closedTabs(value) {
    const source = Array.isArray(value) ? value : parseList(value);
    const rows = [];
    for (const entry of source) {
        if (!entry || !canPreview(entry.url) || /[?#]/.test(entry.url) || rows.some(row => row.url === entry.url))
            continue;
        const title = String(entry.title || "").replace(/[\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/g, " ").trim().slice(0, 96);
        rows.push({ url: entry.url, title: title, timestamp: Number(entry.timestamp) || 0 });
        if (rows.length === closedTabLimit)
            break;
    }
    return rows;
}

function rememberClosed(closed, tab, now) {
    const rows = closedTabs(closed);
    const url = reopenableUrl(tab, false);
    if (!url)
        return rows;
    const title = String(tab.title || "").replace(/[\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/g, " ").trim().slice(0, 96);
    return [{ url: url, title: title, timestamp: Number(now) || 0 }].concat(rows.filter(row => row.url !== url)).slice(0, closedTabLimit);
}

function removeClosed(closed, index) {
    const rows = closedTabs(closed);
    return index >= 0 && index < rows.length ? rows.filter((_, rowIndex) => rowIndex !== index) : rows;
}

function forgetClosedUrl(closed, url) {
    return closedTabs(closed).filter(row => row.url !== url);
}

function knownInactive(value) {
    // ListModel roles inferred from the -1 unknown sentinel are numeric, while
    // direct owner snapshots are booleans. Only explicit inactive values pass.
    return value === false || value === 0;
}

function archivableTab(tab, privateMode) {
    // Archiving destroys the renderer. Treat missing live page-state signals as
    // unsafe so an unknown form, download or media session can never be lost.
    return !privateMode && tab && tab.isPinned !== true && !tab.isCrashed && !tab.loadError && !tab.isLoading &&
        knownInactive(tab.isPlaying) && knownInactive(tab.isDownloading) && knownInactive(tab.hasUnsavedForm) &&
        canPreview(tab.url);
}

function archivedTabs(value) {
    const source = Array.isArray(value) ? value : parseList(value);
    const rows = [];
    for (const entry of source) {
        if (!entry || !canPreview(entry.url) || rows.some(row => row.url === entry.url))
            continue;
        const title = String(entry.title || "").replace(/[\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/g, " ").trim().slice(0, 96);
        rows.push({ url: entry.url, title: title, timestamp: Number(entry.timestamp) || 0 });
        if (rows.length === archivedTabLimit)
            break;
    }
    return rows;
}

function rememberArchived(archive, tab, now) {
    const rows = archivedTabs(archive);
    if (!archivableTab(tab, false))
        return rows;
    const title = String(tab.title || "").replace(/[\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/g, " ").trim().slice(0, 96);
    return [{ url: tab.url, title: title, timestamp: Number(now) || 0 }].concat(rows.filter(row => row.url !== tab.url)).slice(0, archivedTabLimit);
}

function removeArchived(archive, index) {
    const rows = archivedTabs(archive);
    return index >= 0 && index < rows.length ? rows.filter((_, rowIndex) => rowIndex !== index) : rows;
}

function forgetArchivedUrl(archive, url) {
    return archivedTabs(archive).filter(row => row.url !== url);
}

// Leave room for paging, undo and bulk actions in the 32-row native bridge.
// Resolve presses by stable tab ID, never by the current position in the list.
function tabPanelRows(browser, offset) {
    const rows = [];
    const count = browser.tabs.count;
    const start = Math.max(0, Math.min(offset, Math.floor((count - 1) / 26) * 26));
    if (start > 0)
        rows.push({ action: "offset:" + (start - 26), label: qsTr("Previous tabs") });
    for (let i = start; i < Math.min(start + 26, count); ++i) {
        const tab = browser.tabs.get(i);
        const url = reopenableUrl(tab, browser.isPrivateMode);
        const host = url ? url.match(/^https?:\/\/[^/?#]+/i)[0] : "";
        const title = host ? String(tab.title || "").replace(/[\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/g, " ").trim() : "";
        const pinned = tab.isPinned === true && !!url;
        const label = browser.isPrivateMode ? qsTr("Private tab %1").arg(i + 1)
            : tab.url === "about:blank" ? qsTr("Start page") : title || host || qsTr("Tab %1").arg(i + 1);
        const detail = pinned ? (title ? qsTr("Pinned · %1").arg(host) : qsTr("Pinned")) : title ? host : "";
        rows.push({ action: "switch:" + tab.tabId, tabId: tab.tabId, label: label,
            detail: detail, selected: i === browser.currentTabIndex,
            removeLabel: qsTr("Close tab %1").arg(label.slice(0, 96)) });
    }
    if (start + 26 < count)
        rows.push({ action: "offset:" + (start + 26), label: qsTr("Next tabs") });
    const closed = browser.isPrivateMode ? [] : closedTabs(browser.recentlyClosed || (browser.closedUrl ? [{ url: browser.closedUrl }] : []));
    let room = Math.max(0, 30 - rows.length);
    for (let i = 0; i < Math.min(room, closed.length); ++i) {
        const origin = closed[i].url.match(/^https?:\/\/[^/?#]+/i)[0];
        rows.push({
            action: "reopen:" + i,
            label: qsTr("Reopen %1").arg(closed[i].title || displayHost(closed[i].url)),
            detail: origin,
            disabled: count >= browser.maxTabs
        });
    }
    const archived = browser.isPrivateMode ? [] : archivedTabs(browser.archivedTabs || []);
    room = Math.max(0, 30 - rows.length);
    for (let i = 0; i < Math.min(room, archived.length); ++i) {
        const origin = archived[i].url.match(/^https?:\/\/[^/?#]+/i)[0];
        rows.push({
            action: "restoreArchive:" + i,
            label: qsTr("Restore %1").arg(archived[i].title || displayHost(archived[i].url)),
            detail: origin,
            disabled: count >= browser.maxTabs
        });
    }
    rows.push({ action: "newTab", label: qsTr("New tab"), disabled: count >= browser.maxTabs });
    rows.push({ action: "confirmAll", label: qsTr("Close all tabs") });
    return rows;
}

// The React Native panel receives presentation text only. Navigation and
// deletion remain with the Qt owner, where a revision guards each row index.
function libraryPanelRows(browser, mode, offset) {
    const source = mode === "bookmarks" ? browser.bookmarks : browser.history;
    const pageSize = 27;
    const start = Math.max(0, Math.min(offset, Math.floor(Math.max(0, source.length - 1) / pageSize) * pageSize));
    const rows = [];
    if (start > 0)
        rows.push({ action: "libraryOffset:" + (start - pageSize), label: qsTr("Previous") });
    for (let i = start; i < Math.min(start + pageSize, source.length); ++i) {
        const entry = source[i] || {};
        const safe = canPreview(entry.url);
        const origin = safe ? String(entry.url).match(/^https?:\/\/[^/?#]+/i)[0] : "";
        const title = safe ? String(entry.title || "").replace(/[\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/g, " ").trim() : "";
        const label = title || origin || (mode === "bookmarks" ? qsTr("Saved page") : qsTr("Visited page"));
        rows.push({
            action: (safe ? (mode === "bookmarks" ? "openBookmark:" : "openHistory:") : (mode === "bookmarks" ? "unavailableBookmark:" : "unavailableHistory:")) + i,
            label: label.slice(0, 96),
            detail: origin,
            removeLabel: (mode === "bookmarks" ? qsTr("Remove bookmark %1") : qsTr("Remove from history %1")).arg(label.slice(0, 96))
        });
    }
    if (start + pageSize < source.length)
        rows.push({ action: "libraryOffset:" + (start + pageSize), label: qsTr("Next") });
    if (!source.length)
        rows.push({ action: "empty", label: mode === "bookmarks" ? qsTr("No bookmarks yet") : qsTr("No browsing history yet"), disabled: true });
    if (mode === "history" && source.length)
        rows.push({ action: "clearHistoryPrompt", label: qsTr("Clear browsing history") });
    return rows;
}

// Keep production browser preferences inside the NYC-Tron sheet. The model
// carries bounded labels and stable option indexes; Qt retains every write.
function settingsPanelRows(browser, mode) {
    if (mode === "settings") {
        const home = homepages.find(row => row.url === browser.homepageUrl);
        return [
            { action: "settingsHome", label: qsTr("Home page"), detail: home ? home.name : displayHost(browser.homepageUrl) },
            { action: "settingsSearch", label: qsTr("Search on"), detail: browser.searchEngineName },
            { action: "settingsPrivate", label: qsTr("Private browsing"), detail: browser.isPrivateMode ? qsTr("On") : qsTr("Off"), selected: browser.isPrivateMode },
            { action: "settingsClear", label: qsTr("Clear browsing data") }
        ];
    }
    if (mode === "settingsHome") {
        const rows = [{ action: "settingsBack", label: qsTr("Back to settings") }].concat(homepages.map((row, index) => ({
            action: "setHome:" + index,
            label: row.url === "about:blank" && browser.webLayer?.searchBridge ? qsTr("Shuri start page") : row.name,
            selected: row.url === browser.homepageUrl
        })));
        const current = browser.currentTab && canPreview(browser.currentTab.url)
            ? String(browser.currentTab.url).match(/^https?:\/\/[^/?#]+/i)[0] : "";
        if (current)
            rows.push({ action: "setHomeCurrent", label: qsTr("Use current site"), detail: current, selected: current === browser.homepageUrl });
        return rows;
    }
    if (mode === "settingsSearch")
        return [{ action: "settingsBack", label: qsTr("Back to settings") }].concat(searchEngines.map((row, index) => ({ action: "setSearch:" + index, label: row.name, selected: row.name === browser.searchEngineName })));
    if (mode === "settingsClear")
        return [
            { action: "settingsBack", label: qsTr("Cancel") },
            { action: "clearHistorySettings", label: qsTr("Clear browsing history") },
            { action: "clearSitesSettings", label: qsTr("Clear cookies and cache") },
            { action: "clearAllSettings", label: qsTr("Clear history, cookies and cache") }
        ];
    if (mode === "settingsClearHistoryConfirm" || mode === "settingsClearSitesConfirm" || mode === "settingsClearAllConfirm") {
        const history = mode === "settingsClearHistoryConfirm";
        const sites = mode === "settingsClearSitesConfirm";
        return [
            { action: "settingsClearCancel", label: qsTr("Cancel") },
            {
                action: history ? "confirmClearHistorySettings" : sites ? "confirmClearSitesSettings" : "confirmClearAllSettings",
                label: history ? qsTr("Clear browsing history") : sites ? qsTr("Clear cookies and cache") : qsTr("Clear all browsing data"),
                detail: qsTr("This cannot be undone")
            }
        ];
    }
    return [];
}

function systemPages(entries, privateMode) {
    return privateMode ? [] : entries.filter(entry => canPreview(entry.url));
}

// An untouched address field offers the bookmarks, then the latest visits.
function startingPoints(bookmarks, history) {
    const out = bookmarks.filter(b => b && canPreview(b.url)).slice(0, suggestionLimit).map(b => ({ kind: "bookmark", title: b.title || b.url, subtitle: b.url, value: b.url }));
    const marked = bookmarks.filter(Boolean).map(b => b.url);
    const recent = history.filter(h => h && canPreview(h.url) && marked.indexOf(h.url) === -1).sort((a, b) => (b.timestamp || 0) - (a.timestamp || 0));
    return out.concat(recent.slice(0, recentLimit).map(h => ({ kind: "history", title: h.title || h.url, subtitle: h.url, value: h.url })));
}

// Only pass rows from the active browsing context. Retain IDs, never model indexes.
function localResults(query, tabs, bookmarks, history, limit, archive) {
    const lower = String(query || "").trim().toLowerCase();
    const out = [];
    if (!lower || limit <= 0)
        return out;
    const seen = new Set();
    function collect(kind, rows) {
        for (const entry of rows) {
            if (out.length >= limit)
                return;
            const url = entry && entry.url;
            if (!canPreview(url) || seen.has(url))
                continue;
            const title = typeof entry.title === "string" ? entry.title : "";
            if (!url.toLowerCase().includes(lower) && !title.toLowerCase().includes(lower))
                continue;
            seen.add(url);
            const row = { kind: kind, title: title || url, subtitle: url, value: url };
            if (kind === "tab")
                row.tabId = entry.tabId;
            out.push(row);
        }
    }
    collect("tab", tabs);
    collect("archive", archive || []);
    collect("bookmark", bookmarks);
    collect("history", history);
    return out;
}

function suggestions(query, bookmarks, history, engineName, tabs, archive) {
    const q = String(query || "").trim();
    if (!q)
        return startingPoints(bookmarks, history);
    const out = [];
    if (looksLikeAddress(q) || /^https?:\/\//i.test(q)) {
        const url = isWebUrl(q) ? q : "https://" + q;
        out.push({ kind: "go", title: qsTr("Go to %1").arg(url), subtitle: "", value: url });
    }
    out.push({ kind: "search", title: qsTr("Search %1 for \"%2\"").arg(engineName).arg(q), subtitle: "", value: q });
    // Reserve room for the explicit address and search actions.
    const local = localResults(q, tabs || [], bookmarks, history, suggestionLimit - out.length, archive);
    return local.filter(row => row.kind === "tab").concat(out, local.filter(row => row.kind !== "tab"));
}

// The non-Fabric address editor uses the same local sources as the Tron owner.
function addressRows(browser, query) {
    if (browser.isPrivateMode)
        return suggestions(query, [], [], browser.searchEngineName);
    const tabs = [];
    for (let i = 0; i < browser.tabs.count; ++i) {
        const tab = browser.tabs.get(i);
        if (browser.currentTab && tab.tabId !== browser.currentTab.tabId)
            tabs.push(tab);
    }
    return suggestions(query, browser.bookmarks, browser.history, browser.searchEngineName, tabs, browser.archivedTabs);
}

function selectLocalRow(browser, row) {
    if (!row || browser.isPrivateMode || !canPreview(row.value))
        return false;
    if (row.kind === "tab") {
        const index = browser.indexOfTab(row.tabId);
        if (index < 0 || browser.tabs.get(index).url !== row.value)
            return false;
        browser.switchToTab(row.tabId);
        return true;
    }
    if (row.kind === "archive") {
        const index = browser.archivedTabs.findIndex(entry => entry.url === row.value);
        return index >= 0 && browser.restoreArchived(index);
    }
    return false;
}

function matches(list, query) {
    const q = String(query || "").trim().toLowerCase();
    if (!q)
        return list;
    return list.filter(e => String(e.url || "").toLowerCase().indexOf(q) !== -1 || String(e.title || "").toLowerCase().indexOf(q) !== -1);
}

function isBookmarked(bookmarks, url) {
    return bookmarks.some(b => b.url === url);
}

function addBookmark(bookmarks, url, title, now) {
    if (isBookmarked(bookmarks, url))
        return bookmarks;
    return bookmarks.concat([{ url: url, title: title || url, timestamp: now }]);
}

function removeBookmark(bookmarks, url) {
    return bookmarks.filter(b => b.url !== url);
}

function addHistory(history, url, title, now) {
    if (url === "about:blank")
        return history;
    const old = history.find(h => h.url === url);
    if (old) {
        return history.map(h => h.url !== url ? h : Object.assign({}, h, {
            timestamp: now,
            visitCount: (h.visitCount || 1) + 1,
            title: title || h.title
        }));
    }
    return [{ url: url, title: title || url, timestamp: now, visitCount: 1 }].concat(history).slice(0, historyLimit);
}

function retitleHistory(history, url, title) {
    if (!title || !history.some(h => h.url === url && h.title !== title))
        return history;
    return history.map(h => h.url === url ? Object.assign({}, h, { title: title }) : h);
}

function removeHistory(history, url) {
    return history.filter(h => h.url !== url);
}

// Groups by local calendar day, so 23:00 yesterday is Yesterday.
function dateGroup(timestamp, now) {
    const midnight = new Date(now);
    midnight.setHours(0, 0, 0, 0);
    const daysBack = n => new Date(midnight.getFullYear(), midnight.getMonth(), midnight.getDate() - n).getTime();
    if (timestamp >= daysBack(0))
        return "Today";
    if (timestamp >= daysBack(1))
        return "Yesterday";
    if (timestamp >= daysBack(6))
        return "This week";
    return "Older";
}

function tabRow(id, url, title, fresh, pinned) {
    const loading = fresh && url !== "about:blank";
    return {
        tabId: id,
        url: url,
        title: title || "New tab",
        // WebEngineView takes seconds to spawn on the L5; show progress from t=0.
        isLoading: loading,
        canGoBack: false,
        canGoForward: false,
        loadProgress: loading ? 5 : 0,
        isCrashed: false,
        isNewTab: fresh,
        isPinned: pinned === true,
        // The WebEngine owner must explicitly publish a safe snapshot before
        // the destructive archive action is offered.
        isPlaying: -1,
        isDownloading: -1,
        hasUnsavedForm: -1,
        crashCount: 0,
        lastCrashAt: 0,
        loadError: "",
        failedUrl: "",
        thumbnail: ""
    };
}

function restoreTabs(json, homepage) {
    return parseList(json).map(t => tabRow(t.id, t.url && t.url !== "about:blank" ? t.url : homepage, t.title, false, t.pinned === true));
}

function saveTabs(rows) {
    return JSON.stringify(rows.map(t => {
        const row = { id: t.tabId, url: t.url, title: t.title };
        if (t.isPinned === true)
            row.pinned = true;
        return row;
    }));
}

function nextTabId(rows) {
    return rows.reduce((m, t) => Math.max(m, t.tabId), 0) + 1;
}

function indexOfName(list, name) {
    return list.findIndex(e => e.name === name);
}

function indexOfUrl(list, url) {
    return list.findIndex(e => e.url === url);
}

// Keep raw page data on the Marathon owner side of the Tron surface.
function matchController(browser, query, original = query) {
    const ownerId = browser.currentTab && browser.currentTab.tabId;
    let position = 0;
    function collect() {
        if (browser.isPrivateMode || !browser.currentTab || browser.currentTab.tabId !== ownerId)
            return [];
        if (!query.trim())
            return startingPoints(browser.bookmarks, browser.history).slice(0, suggestionLimit);
        const tabs = [];
        for (let i = 0; i < browser.tabs.count; ++i) {
            const tab = browser.tabs.get(i);
            if (tab.tabId !== ownerId)
                tabs.push(tab);
        }
        return localResults(query, tabs, browser.bookmarks, browser.history, 8, browser.archivedTabs || []);
    }
    const rows = collect();
    function snapshot() {
        const row = rows[position - 1];
        return { matchCount: rows.length, matchPosition: position, switchTab: !!row && row.kind === "tab" };
    }
    // The host destroys the controller on edit, blur or profile change.
    function dispatch(action, step = 1) {
        if (action === "cancelMatch")
            position = 0;
        else if (action === "previewMatch" && rows.length)
            position = step < 0 ? (position <= 1 ? rows.length : position - 1) : position % rows.length + 1;
        const row = rows[position - 1];
        if (!row)
            return original;
        if (!collect().some(r => r.kind === row.kind && r.tabId === row.tabId && r.value === row.value)) {
            position = 0;
            rows.length = 0;
            return original;
        }
        if (action === "acceptMatch") {
            let accepted = true;
            if (row.kind === "tab") {
                browser.switchToTab(row.tabId);
            } else if (row.kind === "archive") {
                const archive = archivedTabs(browser.archivedTabs || []);
                const index = archive.findIndex(entry => entry.url === row.value);
                accepted = index >= 0 && typeof browser.restoreArchived === "function" && browser.restoreArchived(index);
            } else {
                browser.navigateTo(row.value);
            }
            position = 0;
            if (!accepted)
                return original;
            rows.length = 0;
            return null;
        }
        return row.value;
    }
    return {snapshot: snapshot, dispatch: dispatch};
}
