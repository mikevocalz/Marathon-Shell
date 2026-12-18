.pragma library
.import "../../../apps/browser/BrowserLogic.js" as Logic

// Only plain metadata lives here. The foreground Loader owns the sole page.
function maxTabs() { return 8 }
function maxBookmarks() { return 24 }
function maxShortcuts() { return 12 }
const trailLimit = 24
const historyLimit = 48
const search = "https://html.duckduckgo.com/html/?q="

function origin(url) {
    if (typeof url !== "string" || url.length > 2048 || /[\s\\\x00-\x1f\x7f]/.test(url)) return ""
    const parts = /^(https?):\/\/([^\/?#]+)(?:[\/?#]|$)/i.exec(url)
    if (!parts || /[@%]/.test(parts[2])) return ""
    const host = /^(\[[0-9a-f:.]+\]|[^:<>\[\]"']+)(?::(\d{1,5}))?$/i.exec(parts[2])
    if (!host || (host[2] && Number(host[2]) > 65535)) return ""
    return parts[1].toLowerCase() + "://" + parts[2].toLowerCase()
}

function resolve(text) {
    const raw = String(text || "").trim()
    const error = {error:qsTr("Enter a website or search term.")}
    if (!raw || /[\x00-\x1f\x7f]/.test(raw)) return error
    // A bare host with a port is an address, not a custom scheme.
    const port = /^[^\s\/:?#@]+:\d+(?:[\/?#]|$)/.test(raw)
    if (/^(javascript|data|file|about|intent|mailto|tel|sms|blob):/i.test(raw) ||
        (/^[a-z][a-z\d+.-]*:/i.test(raw) && !/^https?:\/\//i.test(raw) && !port))
        return {error:qsTr("Only HTTP and HTTPS addresses can open here.")}
    try {
        const entry = /^\[[0-9a-f:.]+\](?::\d+)?(?:[\/?#]|$)/i.test(raw) ? "https://" + raw : raw
        const result = Logic.resolveInput(entry, search)
        return result.url && origin(result.url) ? result : error
    } catch (_) {
        return error
    }
}

// A URL may be navigable yet unsafe to put in the public MMKV journal.
// Query strings, fragments, sign-in callbacks and path credentials stay in RAM.
function safe(url) {
    const base = origin(url)
    if (!base || /[?#]/.test(url)) return false
    let path
    try { path = decodeURIComponent(url.slice(base.length)) } catch (_) { return false }
    return !/(?:^|[\/;])(?:oauth2?|callback|reset-password|magic-link|token|access_token|session|jsessionid)(?:[\/=;]|$)/i.test(path)
}

function label(text, fallback, max) {
    const clean = typeof text === "string" ? text.replace(/[\x00-\x1f\x7f\u202a-\u202e\u2066-\u2069]/g," ").trim() : ""
    return (clean || fallback).slice(0,max)
}

function defaults() {
    return ["Google","YouTube","Figma","Mobbin"].map(name =>
        ({title:name, url:"https://" + name.toLowerCase() + ".com/"}))
}

function entries(rows, limit, shortcuts) {
    const result = []
    if (!Array.isArray(rows)) return result
    for (const row of rows) {
        if (!row || !safe(row.url) || (shortcuts && row.url.length > 512) ||
            result.some(item => item.url === row.url)) continue
        const entry = {url:row.url,title:label(row.title,Logic.displayHost(row.url),shortcuts ? 32 : 96)}
        if (!shortcuts) entry.timestamp = Number.isSafeInteger(row.timestamp) && row.timestamp > 0 ? row.timestamp : 0
        result.push(entry)
        if (result.length === limit) break
    }
    return result
}

function blank(id, privateMode) {
    return {id:id,url:"",title:"",history:[],index:-1,scroll:0,privateMode:!!privateMode}
}

function offset(y) {
    return Number.isFinite(y) ? Math.max(0,Math.min(Math.round(y),16777215)) : 0
}

function restoredTab(row, id) {
    const tab = blank(id,false)
    if (!row || row.privateMode || !Array.isArray(row.history) || !Number.isInteger(row.index)
        || row.history.length > trailLimit || !safe(row.history[row.index])) return tab
    const before = row.history.slice(0,row.index).filter(safe)
    tab.index = before.length
    tab.history = before.concat(row.history.slice(row.index).filter(safe))
    tab.url = tab.history[tab.index]
    tab.title = label(row.title,Logic.displayHost(tab.url),96)
    tab.scroll = offset(row.scroll)
    return tab
}

function restore(store) {
    const data = store || {}
    const b = data.browser && data.browser.v === 1 ? data.browser : {}
    const tabs = []
    let nextId = 1
    for (const row of Array.isArray(b.tabs) ? b.tabs.slice(0,maxTabs()) : []) {
        const id = row && Number.isInteger(row.id) && row.id > 0 && row.id < 2147483647 &&
            !tabs.some(t => t.id === row.id) ? row.id : nextId
        nextId = Math.max(nextId,id + 1)
        tabs.push(restoredTab(row,id))
    }
    if (!tabs.length) tabs.push(blank(nextId++,false))
    const shortcuts = Array.isArray(b.shortcuts) ? b.shortcuts : data.shortcuts
    return {tabs:tabs,active:valid(tabs,b.active) ? b.active : 0,nextId:nextId,closed:null,
        bookmarks:entries(data.bookmarks,maxBookmarks(),false),
        history:entries(b.history,historyLimit,false),
        shortcuts:Array.isArray(shortcuts) ? entries(shortcuts,maxShortcuts(),true) : defaults()}
}

function current(s) { return s.tabs[s.active] }
function valid(rows, index) { return Number.isInteger(index) && index >= 0 && index < rows.length }

function replaceTab(s, tab) {
    const tabs = s.tabs.slice()
    tabs[s.active] = tab
    return Object.assign({},s,{tabs:tabs})
}

function newTab(s, privateMode) {
    if (s.tabs.length >= maxTabs()) return s
    const tabs = s.tabs.concat([blank(s.nextId,privateMode)])
    return Object.assign({},s,{tabs:tabs,active:tabs.length-1,nextId:s.nextId+1})
}

function switchTab(s, index) {
    return valid(s.tabs,index) && index !== s.active ? Object.assign({},s,{active:index}) : s
}

function closeTab(s, index) {
    if (!valid(s.tabs,index)) return s
    const tabs = s.tabs.slice()
    const tab = tabs.splice(index,1)[0]
    const closed = tab.privateMode ? null : {tab:tab,index:index,replacement:tabs.length ? 0 : s.nextId}
    let next = s.nextId
    if (!tabs.length) tabs.push(blank(next++,false))
    const active = index < s.active ? s.active - 1 : Math.min(s.active,tabs.length-1)
    return Object.assign({},s,{tabs:tabs,active:active,nextId:next,closed:closed})
}

function undoClose(s) {
    if (!s.closed || s.tabs.length >= maxTabs()) return s
    const tabs = s.tabs.slice()
    if (tabs.length === 1 && tabs[0].id === s.closed.replacement && !tabs[0].url) tabs.pop()
    const index = Math.min(s.closed.index,tabs.length)
    tabs.splice(index,0,s.closed.tab)
    return Object.assign({},s,{tabs:tabs,active:index,closed:null})
}

function home(s) {
    const tab = current(s)
    return replaceTab(s,blank(tab.id,tab.privateMode))
}

function arrive(s, url, title, index, now, remember) {
    if (!origin(url)) return s
    const old = current(s)
    let trail = old.history
    let position = old.index
    if (index !== undefined && index !== -1) {
        if (!valid(trail,index)) return s
        position = index
        trail = trail.slice()
        trail[position] = url
    } else if (url !== old.url) {
        trail = trail.slice(0,old.index+1).concat([url]).slice(-trailLimit)
        position = trail.length-1
    }
    const text = label(title,Logic.displayHost(url),96)
    const next = replaceTab(s,Object.assign({},old,{url:url,title:text,history:trail,index:position,
        scroll:old.index === position && old.url === url ? old.scroll : 0}))
    if (!old.privateMode && remember !== false && safe(url)) {
        const entry = {url:url,title:text,timestamp:now === undefined ? Date.now() : now}
        next.history = [entry].concat(Logic.removeHistory(s.history,url)).slice(0,historyLimit)
    }
    return next
}

function setScroll(s, y) {
    const tab = current(s), scroll = offset(y)
    return tab.url && scroll !== tab.scroll ? replaceTab(s,Object.assign({},tab,{scroll:scroll})) : s
}

function clearHistory(s) {
    const tabs = s.tabs.map(t => t.url ? Object.assign({},t,{history:[t.url],index:0}) : t)
    return Object.assign({},s,{history:[],closed:null,tabs:tabs})
}

function removeBookmark(s, url) {
    return Object.assign({},s,{bookmarks:Logic.removeBookmark(s.bookmarks,url)})
}

function toggleBookmark(s) {
    const tab = current(s)
    if (tab.privateMode || !safe(tab.url)) return s
    if (Logic.isBookmarked(s.bookmarks,tab.url)) return removeBookmark(s,tab.url)
    if (s.bookmarks.length >= maxBookmarks()) return s
    return Object.assign({},s,{bookmarks:Logic.addBookmark(s.bookmarks,tab.url,tab.title,Date.now())})
}

function saveShortcut(s, index, title, url) {
    const address = Logic.homepageFromInput(url)
    if (!safe(address) || address.length > 512 || s.shortcuts.some((x,i) => i !== index && x.url === address)) return s
    if (index === -1 ? s.shortcuts.length >= maxShortcuts() : !valid(s.shortcuts,index)) return s
    const shortcuts = s.shortcuts.slice()
    shortcuts[index === -1 ? shortcuts.length : index] = {url:address,title:label(title,Logic.displayHost(address),32)}
    return Object.assign({},s,{shortcuts:shortcuts})
}

function removeShortcut(s, index) {
    if (!valid(s.shortcuts,index)) return s
    return Object.assign({},s,{shortcuts:s.shortcuts.filter((_,i) => i !== index)})
}

function moveShortcut(s, index, to) {
    if (!valid(s.shortcuts,index) || !valid(s.shortcuts,to) || index === to) return s
    const shortcuts = s.shortcuts.slice()
    shortcuts.splice(to,0,shortcuts.splice(index,1)[0])
    return Object.assign({},s,{shortcuts:shortcuts})
}

// Count JSON as UTF-8, the format used for the shell's 128 KiB MMKV record.
function bytes(item) {
    const text = JSON.stringify(item)
    let length = text.length
    for (let i=0; i<text.length; ++i) {
        const code = text.charCodeAt(i)
        if (code >= 0xd800 && code <= 0xdbff && i+1 < text.length && (text.charCodeAt(i+1)&0xfc00) === 0xdc00) {
            ++i
            length += 2
        } else if (code >= 0x800) length += 2
        else if (code >= 0x80) ++length
    }
    return length
}

function publicTab(tab) {
    // A navigation away from a sensitive page must not reveal that page's
    // title, or cause a different site to be silently opened on relaunch.
    const row = {id:tab.id,title:"",history:[],index:-1,scroll:0}
    if (!safe(tab.url)) return row
    const before = tab.history.slice(0,tab.index).filter(safe)
    row.title = tab.title
    row.index = before.length
    row.history = before.concat(tab.history.slice(tab.index).filter(safe))
    row.scroll = tab.scroll
    return row
}

function persist(s, store) {
    const tabs = s.tabs.filter(t => !t.privateMode).map(publicTab)
    const active = tabs.findIndex(t => t.id === current(s).id)
    const browser = {v:1,tabs:tabs,active:Math.max(active,0),history:[],shortcuts:s.shortcuts}
    const patch = {bookmarks:s.bookmarks,browser:browser}

    // Drop old navigation before any user-created bookmarks or shortcuts.
    // Never silently discard the active URL to hide a storage failure.
    const other = Object.assign({},store || {})
    delete other.bookmarks
    delete other.browser
    const room = 128*1024 - bytes(other)
    let left = Math.min(64*1024,room - bytes(s.bookmarks)) - bytes(browser) - 32
    if (left < 0 && tabs.length) {
        const trimOrder = tabs.filter((_,i) => i !== browser.active).concat([tabs[browser.active]])
        for (const row of trimOrder) {
            if (left >= 0) break
            if (row.history.length < 2) continue
            const before = bytes(row)
            row.history = [row.history[row.index]]
            row.index = 0
            left += before - bytes(row)
        }
    }
    // The 64 KiB browser allowance is soft for user-owned entries.
    if (left < 0 && bytes(patch) > room) return null
    for (const item of s.history) {
        left -= bytes(item)+1
        if (left < 0) break
        browser.history.push(item)
    }
    return patch
}

// Only the action type is sent to the controls.
function submitKind(query) {
    const input = String(query || "").trim()
    return !input ? 0 : Logic.isWebUrl(input) || Logic.looksLikeAddress(input) ? 2 : 1
}

// Keep search local. Never suggest a private page or a sensitive URL.
function localResults(s, query) {
    const text = String(query || "").trim()
    // Keep address keys available while the user is still entering a prefix.
    if (current(s).privateMode || !text || /^(?:https?:\/\/)?(?:www\.)?$/i.test(text)) return []
    const tabs = []
    for (let i = 0; i < s.tabs.length; i++) {
        const t = s.tabs[i]
        if (i !== s.active && !t.privateMode && safe(t.url))
            tabs.push({tabId:t.id, title:t.title, url:t.url})
    }
    return Logic.localResults(query, tabs, s.bookmarks, s.history, 8)
}

function resolveMatch(s, match) {
    if (current(s).privateMode || !safe(match.value)) return -1
    return s.tabs.findIndex(t => t.id === match.tabId && !t.privateMode && t.url === match.value)
}
