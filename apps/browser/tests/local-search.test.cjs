// Exercise the shipped QML JS library on hosts without Qt or Keel.
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const logic = vm.createContext({ qsTr: text => text });
vm.runInContext('String.prototype.arg = function (value) { return this.replace(/%[0-9]/, () => value); };', logic);
vm.runInContext(fs.readFileSync(path.join(__dirname, '../BrowserLogic.js'), 'utf8')
    .replace(/^\.pragma library/, ''), logic);

const page = { tabId: 21, url: 'https://example.org/', title: 'Marathon' };
const archivablePage = {...page, isPlaying:false, isDownloading:false, hasUnsavedForm:false};
test('shell routes accept only explicit credential-free HTTP addresses', () => {
    const cold = 'https://cold.example/article?from=shell';
    const warm = 'http://warm.example/path';
    assert.equal(logic.routedHttpUrl(cold, ''), cold);
    assert.equal(logic.routedHttpUrl('open', JSON.stringify({url:warm})), warm);
    assert.equal(logic.routedHttpUrl('open', {url:warm}), warm);
    for (const value of ['example.org','about:blank','javascript:alert(1)','file:///tmp/a',
        'https://user:secret@example.org/','https://example.org\\@other.test/',
        'https://example.org/\u202Eprivate','https://example.org/\nnext','x'.repeat(4097)])
        assert.equal(logic.externalHttpUrl(value), '', value);
    assert.equal(logic.routedHttpUrl('open','not json'),'');
});
test('library panels page records without exposing sensitive entries', () => {
    const entries=Array.from({length:60},(_,i)=>({url:`https://example.org/page/${i}?q=${i}`,title:`Page ${i}`}));
    entries[1]={url:'https://secret.test/reset-password?token=secret',title:'secret title'};
    const browser={bookmarks:entries,history:entries};
    const seen=[];
    for (const mode of ['bookmarks','history']) {
        for (const offset of [0,27,54]) {
            const rows=logic.libraryPanelRows(browser,mode,offset);
            assert.ok(rows.length<=30);
            assert.doesNotMatch(JSON.stringify(rows),/token=secret|secret title/);
            seen.push(...rows.filter(row=>/^(?:open|unavailable)/.test(row.action)).map(row=>row.action));
        }
    }
    assert.equal(seen.length,120);
    assert.equal(logic.libraryPanelRows(browser,'bookmarks',0)[1].action,'unavailableBookmark:1');
    assert.deepEqual(Array.from(logic.libraryPanelRows({bookmarks:[],history:[]},'history',0),row=>row.disabled),[true]);
});
test('tab panel pages by stable ID and redacts private and sensitive labels', () => {
    const tabs = Array.from({length:60}, (_, i) => ({...page,tabId:i+21}));
    tabs[1] = {tabId:22, url:'https://find.test/?q=secret', title:'secret'};
    tabs[2] = {tabId:23, url:'https://user:secret@shop.test/', title:'secret'};
    const browser = {tabs:{count:tabs.length,get:i=>tabs[i]}, currentTabIndex:28,
        maxTabs:60, isPrivateMode:false, recentlyClosed:[page]};
    const all = [];
    for (const offset of [0,26,52]) {
        const rows = logic.tabPanelRows(browser,offset);
        assert.ok(rows.length <= 32);
        assert.doesNotMatch(JSON.stringify(rows),/secret|shop\.test|find\.test/);
        assert.ok(rows.find(row => row.action==='newTab').disabled);
        assert.ok(rows.find(row => row.action==='reopen:0').disabled);
        all.push(...rows.filter(row=>row.tabId));
    }
    assert.deepEqual(all.map(row=>row.tabId),tabs.map(t=>t.tabId));
    assert.equal(all.find(row=>row.selected).action,'switch:49');
    assert.equal(all[0].detail,'https://example.org');
    tabs[0].isPinned=true;
    assert.equal(logic.tabPanelRows(browser,0).find(row=>row.tabId===21).detail,'Pinned · https://example.org');
    browser.isPrivateMode=true;
    assert.doesNotMatch(JSON.stringify(logic.tabPanelRows(browser,0)),/Marathon|secret|https|undo/);
});
test('recently closed rows are bounded, deduplicated and redact unsafe pages', () => {
    let rows=[];
    for (let i=0;i<12;i++) rows=logic.rememberClosed(rows,{...page,url:`https://site${i}.test/`,title:`Site ${i}`},i);
    assert.equal(rows.length,8);
    assert.equal(rows[0].url,'https://site11.test/');
    rows=logic.rememberClosed(rows,{...page,url:'https://site7.test/',title:'Updated'},99);
    assert.equal(rows.length,8);
    assert.equal(rows[0].title,'Updated');
    assert.equal(logic.rememberClosed(rows,{...page,url:'https://secret.test/?token=x'},100).length,8);
    assert.equal(logic.closedTabs(JSON.stringify([{url:'https://user:pass@secret.test/',title:'secret'},...rows])).length,8);
    assert.equal(logic.removeClosed(rows,0)[0].url,'https://site11.test/');
    assert.equal(logic.forgetClosedUrl(rows,'https://site11.test/').some(row=>row.url==='https://site11.test/'),false);
});
test('archived tabs are bounded, private-safe and restorable from the Tron panel', () => {
    let archive=[];
    for (let i=0;i<36;i++)
        archive=logic.rememberArchived(archive,{...archivablePage,url:`https://archive${i}.test/article`,title:`Archive ${i}`},i);
    assert.equal(archive.length,32);
    assert.equal(archive[0].url,'https://archive35.test/article');
    assert.equal(logic.rememberArchived(archive,{...page,isPinned:true},100).length,32);
    assert.equal(logic.rememberArchived(archive,{...page,isLoading:true},100).length,32);
    assert.equal(logic.rememberArchived(archive,{...page,url:'https://secret.test/callback?code=x'},100).length,32);
    assert.equal(logic.archivableTab(archivablePage,true),false);
    assert.equal(logic.archivableTab(page,false),false);
    assert.equal(logic.archivableTab({...archivablePage,isPlaying:0,isDownloading:0,hasUnsavedForm:0},false),true);
    assert.equal(logic.archivableTab({...archivablePage,isPlaying:-1,isDownloading:0,hasUnsavedForm:0},false),false);
    assert.equal(logic.archivableTab({...archivablePage,isPlaying:true},false),false);
    assert.equal(logic.archivableTab({...archivablePage,isDownloading:true},false),false);
    assert.equal(logic.archivableTab({...archivablePage,hasUnsavedForm:true},false),false);
    assert.equal(logic.removeArchived(archive,0)[0].url,'https://archive34.test/article');
    assert.equal(logic.forgetArchivedUrl(archive,archive[0].url).some(row=>row.url===archive[0].url),false);
    const browser={tabs:{count:1,get:()=>page},currentTabIndex:0,maxTabs:12,isPrivateMode:false,recentlyClosed:[],archivedTabs:archive};
    const rows=logic.tabPanelRows(browser,0);
    assert.ok(rows.some(row=>row.action==='restoreArchive:0'));
    assert.ok(rows.length<=32);
    browser.isPrivateMode=true;
    assert.doesNotMatch(JSON.stringify(logic.tabPanelRows(browser,0)),/archive35|Restore/);
});

test('NYC-Tron settings rows keep writes index-based and redact the current page', () => {
    const browser={homepageUrl:'about:blank',searchEngineName:'DuckDuckGo',isPrivateMode:false,
        webLayer:{searchBridge:{}},currentTab:{url:'https://site.test/callback?code=secret'}};
    const main=logic.settingsPanelRows(browser,'settings');
    assert.deepEqual(Array.from(main,row=>row.action),['settingsHome','settingsSearch','settingsPrivate','settingsClear']);
    assert.doesNotMatch(JSON.stringify(main),/secret|callback/);
    assert.equal(logic.settingsPanelRows(browser,'settingsHome').some(row=>row.action==='setHomeCurrent'),false);
    browser.currentTab.url='https://site.test/article?q=private';
    const homes=logic.settingsPanelRows(browser,'settingsHome');
    assert.equal(homes.at(-1).detail,'https://site.test');
    assert.doesNotMatch(JSON.stringify(homes),/private/);
    assert.deepEqual(Array.from(logic.settingsPanelRows(browser,'settingsSearch'),row=>row.action),
        ['settingsBack','setSearch:0','setSearch:1','setSearch:2','setSearch:3','setSearch:4']);
    const clear=logic.settingsPanelRows(browser,'settingsClear');
    assert.deepEqual(Array.from(clear,row=>row.label),
        ['Cancel','Clear browsing history','Clear cookies and cache','Clear history, cookies and cache']);
    assert.doesNotMatch(JSON.stringify(clear),/site data/i);
    assert.deepEqual(Array.from(logic.settingsPanelRows(browser,'settingsClearHistoryConfirm'),row=>row.action),
        ['settingsClearCancel','confirmClearHistorySettings']);
    assert.deepEqual(Array.from(logic.settingsPanelRows(browser,'settingsClearSitesConfirm'),row=>row.action),
        ['settingsClearCancel','confirmClearSitesSettings']);
    const clearAll=logic.settingsPanelRows(browser,'settingsClearAllConfirm');
    assert.deepEqual(Array.from(clearAll,row=>row.action),['settingsClearCancel','confirmClearAllSettings']);
    assert.equal(clearAll[1].detail,'This cannot be undone');
});
test('prefer open pages, deduplicate bookmarks and history, and preserve IDs', () => {
    const rows = logic.suggestions(' MARATHON ', [page], [page], 'Bing', [page]);
    assert.deepEqual(Array.from(rows, row => row.kind), ['tab', 'search']);
    assert.equal(rows[0].tabId, page.tabId);
    assert.equal(rows[0].value, page.url);
});

test('empty query preserves starting points, without duplicating open tabs', () => {
    const rows = logic.suggestions('', [page], [page], 'Bing', [page]);
    assert.deepEqual(Array.from(rows, row => row.kind), ['bookmark']);
});

test('even a full tab list leaves space for both explicit actions', () => {
    const tabs = Array.from({length: 12}, (_, i) => ({tabId: i, url: page.url + i}));
    const rows = logic.suggestions('example.org', [], [], 'Bing', tabs);
    assert.equal(rows.length, 8);
    assert.deepEqual(Array.from(rows.slice(-2), row => row.kind), ['go', 'search']);
});

test('local results exclude unsupported schemes and keep distinct URLs', () => {
    const entries = [page, {...page, url: 'file:///private'}, {...page, url: page.url + 'other'}];
    assert.deepEqual(Array.from(logic.localResults('marathon', [], [], entries, 8), r => r.value),
        [page.url, page.url + 'other']);
});

test('Tron snapshot excludes URLs, cancel restores query, stale and private matches fail closed', () => {
    const active = {tabId: 5};
    const tabs = [active, {...page}];
    const switched = [];
    const browser = {currentTab: active, tabs: {count: 2, get: i => tabs[i]},
        bookmarks: [], history: [], switchToTab: id => switched.push(id)};
    const c = logic.matchController(browser, 'atlas');
    assert.equal(c.snapshot().matchCount, 0);
    const hit = logic.matchController(browser, 'marathon');
    assert.equal(hit.dispatch('previewMatch'), page.url);
    assert.deepEqual({...hit.snapshot()}, {matchCount: 1, matchPosition: 1, switchTab: true});
    assert.equal(hit.dispatch('cancelMatch'), 'marathon');
    hit.dispatch('previewMatch');
    tabs[1].url += 'changed';
    hit.dispatch('acceptMatch');
    assert.deepEqual(switched, []);
    const fresh = logic.matchController(browser, 'marathon');
    fresh.dispatch('previewMatch');
    fresh.dispatch('acceptMatch');
    assert.deepEqual(switched, [21]);
    browser.isPrivateMode = true;
    assert.equal(logic.matchController(browser, 'marathon').snapshot().matchCount, 0);
});

test('archived matches restore by current safe identity and fail closed when stale or private', () => {
    const archived = [{url:'https://archive.test/retired',title:'Retired reading',timestamp:1}];
    const restored = [];
    const active = {tabId:5,url:'https://active.test/',title:'Active'};
    const browser = {
        currentTab:active,
        tabs:{count:1,get:()=>active},
        bookmarks:[],
        history:[],
        archivedTabs:archived,
        restoreArchived:index => {
            restored.push(index);
            archived.splice(index,1);
            return true;
        }
    };
    const hit = logic.matchController(browser,'retired');
    assert.deepEqual({...hit.snapshot()},{matchCount:1,matchPosition:0,switchTab:false});
    assert.equal(hit.dispatch('previewMatch'), 'https://archive.test/retired');
    assert.equal(hit.dispatch('acceptMatch'), null);
    assert.deepEqual(restored,[0]);
    assert.equal(archived.length,0);

    archived.push({url:'https://archive.test/stale',title:'Stale reading',timestamp:2});
    const stale = logic.matchController(browser,'stale');
    stale.dispatch('previewMatch');
    archived[0].url = 'https://archive.test/changed';
    assert.equal(stale.dispatch('acceptMatch'), 'stale');
    assert.deepEqual(restored,[0]);

    browser.isPrivateMode = true;
    assert.equal(logic.matchController(browser,'changed').snapshot().matchCount,0);
});

test('typed and untouched previews suppress credentials and authentication callbacks', () => {
    const sensitive = [
        'https://guest:secret@site.test/',
        'https://site.test/callback?code=sensitive',
        'https://site.test/path#access_token=sensitive',
        'https://site.test/?%74oken=sensitive',
        'https://site.test/%6dagic-link/sensitive',
        'https://site.test/reset-password/sensitive',
        'https://site.test/%E2%80%AE',
        'https://site.test/%ZZ',
        'https://site.test/%2574oken/sensitive',
        'https://site.test/confirm?next=%252Fcallback%253Fcode%253Dsensitive',
        'https://site.test/path?api_key=sensitive',
        'https://site.test/path?authorization=sensitive',
        'https://site.test/path?X-Amz-Signature=sensitive',
        'https://site.test/path%255Cpassword%253Dsensitive',
        'https://site.test/%25250a',
    ].map(url => ({url,title:'Atlas'}));
    const ordinary = {url:'https://site.test/article?page=2',title:'Atlas'};
    const entries = [null, ...sensitive, ordinary];
    assert.deepEqual(Array.from(logic.startingPoints(entries, entries), r=>r.value), [ordinary.url]);
    assert.deepEqual(Array.from(logic.localResults('atlas',entries,entries,entries,8), r=>r.value), [ordinary.url]);
});

test('the local start page needs no loading callback and does not enter history', () => {
    const tab = logic.tabRow(17, 'about:blank', '', true);
    assert.equal(tab.isNewTab, true);
    assert.equal(logic.archivableTab(tab, false), false);
    assert.deepEqual([tab.isPlaying, tab.isDownloading, tab.hasUnsavedForm], [-1, -1, -1]);
    assert.equal(tab.isLoading, false);
    assert.equal(tab.loadProgress, 0);
    const history = [page];
    assert.equal(logic.addHistory(history, tab.url, tab.title, 100), history);
    assert.equal(logic.tabRow(18, page.url, page.title, true).isLoading, true);
});

test('pinned tabs persist without changing legacy records', () => {
    const pinned=logic.tabRow(7,page.url,page.title,false,true);
    const ordinary=logic.tabRow(8,'https://ordinary.test/','Ordinary',false);
    const saved=logic.saveTabs([pinned,ordinary]);
    assert.deepEqual(JSON.parse(saved).map(row=>row.pinned===true),[true,false]);
    const restored=logic.restoreTabs(saved,'https://home.test/');
    assert.deepEqual(Array.from(restored,row=>row.isPinned),[true,false]);
    assert.equal(logic.restoreTabs(JSON.stringify([{id:9,url:page.url,title:'Legacy'}]),'https://home.test/')[0].isPinned,false);
});

test('private and sensitive pages stay out of system results and reopen state', () => {
    const pages = [page, {...page,url:'https://login.test/callback?code=secret'},
        {...page,url:'https://user:pass@example.org/'}, {...page,url:'about:blank'}];
    assert.deepEqual(Array.from(logic.systemPages(pages,false)),[page]);
    assert.equal(logic.systemPages(pages,true).length,0);
    assert.equal(logic.reopenableUrl(page,false),page.url);
    assert.equal(logic.reopenableUrl(page,true),'');
    for (const tab of [...pages.slice(1),{...page,isLoading:true},{...page,url:page.url+'?q=search'},{...page,url:page.url+'#fragment'}])
        assert.equal(logic.reopenableUrl(tab,false),'');
});

test('address rows switch by live tab identity, restore by URL and never leak private matches', () => {
    const tabs = [{tabId: 1, url: 'about:blank'}, page];
    const calls = [];
    const browser = {
        currentTab: tabs[0], tabs: {count: 2, get: i => tabs[i]},
        bookmarks: [page], history: [], searchEngineName: 'Bing',
        archivedTabs: [{url: 'https://example.test/saved', title: 'Saved'}],
        indexOfTab: id => tabs.findIndex(t => t.tabId === id),
        switchToTab: id => calls.push(id),
        restoreArchived: i => { calls.push(i); return true; }
    };
    const rows = logic.addressRows(browser, 'example');
    assert.deepEqual(Array.from(rows, r => r.kind), ['tab', 'search', 'archive']);
    assert.equal(logic.selectLocalRow(browser, rows[0]), true);
    tabs[1] = {...page, url: 'https://changed.test/'};
    assert.equal(logic.selectLocalRow(browser, rows[0]), false);
    browser.archivedTabs.unshift({url: 'https://another.test/'});
    assert.equal(logic.selectLocalRow(browser, rows[2]), true);
    browser.isPrivateMode = true;
    assert.equal(logic.selectLocalRow(browser, rows[2]), false);
    assert.deepEqual(Array.from(logic.addressRows(browser, 'example'), r => r.kind), ['search']);
    assert.deepEqual(calls, [21, 1]);
});
