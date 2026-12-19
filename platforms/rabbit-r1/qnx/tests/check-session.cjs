// node --test tests/check-session.cjs. Run the same QML libraries used by the R1.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {test} = require('node:test');
const vm = require('node:vm');

const source = file => fs.readFileSync(path.join(__dirname, '../src', file),'utf8')
  .replace(/^\.(?:pragma|import) .*$/gm,'');
const env = {qsTr: s => s};
const logic = vm.createContext({...env});
vm.runInContext(source('apps/browser/BrowserLogic.js'),logic);
const S = vm.createContext({...env,Logic:logic});
vm.runInContext(source('devices/qnx/browser/Session.js'),S);
const plain = x => JSON.parse(JSON.stringify(x));
const reopen = s => S.restore(plain(S.persist(s)));
const visit = (s, page) => S.arrive(s,'https://example.org/' + page, String(page), -1, 100);

test('address, query, port, external scheme and redirect handling', () => {
  assert.equal(S.resolve(' example.org/test ').url,'https://example.org/test');
  assert.equal(S.resolve('localhost:8080/a').url,'https://localhost:8080/a');
  assert.equal(S.resolve('[::1]:4040').url,'https://[::1]:4040');
  const url = 'https://WWW.example.org:8443/a%20b?q=a%2Bb&x=1#foo';
  assert.equal(S.resolve(url).url,url);
  assert.equal(S.origin(url),'https://www.example.org:8443');
  assert.equal(S.origin('https://example.org?x=@other.org'),'https://example.org');
  const q = 'snow + ice / café & 100%';
  assert.equal(S.resolve(q).url, 'https://html.duckduckgo.com/html/?q=' + encodeURIComponent(q));
  for (const bad of ['','https://','https://user:pass@example.org','data:text/foo,hello',
                     'https://x:98765','file:///etc/test','about:blank','javascript:alert(1)','javascript:123','data:42',
                     'mailto:person@example.org','intent://app','https://evil\\@allowed.com'])
    assert.ok(S.resolve(bad).error,bad);
});

test('create, select, close, undo and last-tab replacement respect slot limits', () => {
  let s = visit(S.restore({}),1);
  const first = S.current(s);
  s = visit(S.newTab(s),2);
  assert.equal(s.active,1);
  const second = S.current(s);
  const closed = S.closeTab(s,0);
  assert.equal(S.current(closed),second);
  s = S.undoClose(closed);
  assert.equal(S.current(s),first);
  assert.equal(s.tabs.length,2);
  s = S.closeTab(s,1);
  s = S.closeTab(s,0);
  assert.equal(s.tabs.length,1);
  assert.equal(S.current(s).url,'');
  s = S.undoClose(s);
  assert.equal(s.tabs.length,1);
  assert.equal(S.current(s),first);
  for (let i=1; i<S.maxTabs(); i++) s=S.newTab(s);
  assert.equal(s.tabs.length,8);
  assert.equal(S.newTab(s),s);
  assert.equal(S.switchTab(s,-1),s);
  assert.equal(S.closeTab(s,9),s);
  assert.equal(S.current(S.switchTab(s,0)),first);
});

test('per-tab session preserves committed redirects, traversal, scroll and forward truncation', () => {
  let s = S.restore();
  for (let i=0;i<30;i++) s=visit(s,i);
  assert.equal(S.current(s).history.length,24);
  const old = s;
  s = S.arrive(s,'https://destination.example/','Final',22,101);
  assert.equal(S.current(old).history[22],'https://example.org/28');
  assert.equal(S.current(s).history[22],'https://destination.example/');
  s = S.setScroll(s,200.4);
  s = visit(S.newTab(s),'news');
  s = reopen(S.switchTab(s,0));
  assert.equal(S.current(s).scroll,200);
  assert.equal(S.current(s).index,22);
  assert.equal(S.current(s).history[23],'https://example.org/29');
  s = visit(s,'other');
  assert.equal(S.current(s).scroll,0);
  assert.equal(S.current(s).history.includes('https://example.org/29'),false);
  assert.equal(S.current(S.switchTab(s,1)).url,'https://example.org/news');
  const same = S.arrive(s,S.current(s).url,'Reload',23,200,false);
  assert.equal(same.history,s.history);
  assert.equal(S.home(same).tabs[0].index,-1);
});

test('bookmark migration, history deduplication, capacity and clearing', () => {
  const previous = {bookmarks:[{url:'https://existing.org/',title:'Saved',timestamp:8}]};
  let s=S.restore(previous);
  assert.deepEqual(plain(s.bookmarks),previous.bookmarks);
  for (let i=0;i<80;i++) s=visit(s,i);
  s=visit(s,62);
  assert.equal(s.history.length,48);
  assert.equal(s.history[0].title,'62');
  assert.equal(s.history.filter(row=>row.title==='62').length,1);
  s=S.toggleBookmark(s);
  assert.equal(reopen(s).bookmarks.length,2);
  s=S.toggleBookmark(s);
  assert.deepEqual(plain(s.bookmarks),previous.bookmarks);
  s=S.removeBookmark(s,previous.bookmarks[0].url);
  for (let n=0;n<30;n++) s=S.toggleBookmark(visit(s,n));
  assert.equal(s.bookmarks.length,24);
  s=S.clearHistory(S.closeTab(S.newTab(s),1));
  const restored = reopen(s);
  assert.equal(restored.history.length,0);
  assert.equal(restored.bookmarks.length,24);
  assert.equal(S.current(restored).history.length,1);
  assert.equal(s.closed,null);
});

test('shortcut defaults are first-run only and edits survive relaunch', () => {
  let s=S.restore({});
  assert.deepEqual(plain(s.shortcuts.map(x=>x.title)),['Google','YouTube','Figma','Mobbin']);
  s=S.saveShortcut(s,-1,'Item','example.org');
  assert.equal(s.shortcuts[4].url,'https://example.org');
  s=S.saveShortcut(s,4,'Edited','https://example.org/help');
  assert.equal(S.saveShortcut(s,-1,'Duplicate','https://example.org/help'),s);
  const moved=reopen(S.moveShortcut(s,4,0));
  assert.equal(moved.shortcuts[0].title,'Edited');
  assert.equal(s.shortcuts[0].title,'Google');
  assert.equal(S.saveShortcut(s,0,'Invalid','javascript:alert(1)'),s);
  while(s.shortcuts.length) s=S.removeShortcut(s,0);
  assert.equal(reopen(s).shortcuts.length,0);
  assert.equal(S.restore({shortcuts:[{url:'https://existing.org/',title:'Mine'}]}).shortcuts[0].title,'Mine');
});

test('draft, private pages, query, fragment, credentials and closed metadata stay out of MMKV', () => {
  let s=visit(S.restore({}),'public');
  s=visit(S.newTab(s,true),'private-page');
  assert.equal(S.toggleBookmark(s),s);
  assert.equal(JSON.stringify(S.persist(s)).includes('private-page'),false);
  assert.equal(reopen(s).tabs.length,1);
  s=S.closeTab(s,s.active);
  assert.equal(s.closed,null);
  for (const url of ['https://example.org/private?query=secret','https://example.org/#private',
                     'https://user@example.org/private','https://example.org/%74oken/private',
                     'https://example.org/%2574oken/private','https://example.org/refresh_token/private',
                     'https://example.org/%E2%80%AE/private','https://example.org/password=secret',
                     'https://example.org/id_token/private','https://example.org/code/private',
                     'https://example.org/oauth/callback','https://example.org/;jsessionid=private']) {
    assert.equal(S.safe(url),false,url);
    const next=S.arrive(s,url,'private title',-1);
    if (next===s) continue;
    assert.equal(S.toggleBookmark(next),next);
    const saved=S.persist({...next,draft:'private draft'});
    assert.doesNotMatch(JSON.stringify(saved), /private|jsessionid|oauth|secret/);
    assert.equal(S.current(S.restore(saved)).url,'');
    assert.doesNotMatch(JSON.stringify(S.persist(visit(next,'public-next'))), /private|jsessionid|oauth|secret/);
  }
  s=S.closeTab(visit(S.newTab(s),'last'),1);
  assert.equal('closed' in S.persist(s).browser,false);
});

test('the session identifies when the last private tab closes', () => {
  let session = S.restore({});
  assert.equal(S.hasPrivateTabs(session), false);
  session = S.newTab(session, true);
  assert.equal(S.hasPrivateTabs(session), true);
  session = S.closeTab(session, session.active);
  assert.equal(S.hasPrivateTabs(session), false);
});

test('corrupt records recover without restoring unsafe URLs or invalid indexes', () => {
  const s=S.restore({browser:{v:1,active:99,history:[null,{}, {url:'file:///x'}],tabs:[
    {id:4,index:2,history:['https://example.org/']},
    {id:4,index:0,history:['https://example.org/?code=example'],title:'Private'},
    {id:5,privateMode:true,index:0,history:['https://private.org/']},
  ]}});
  assert.ok(s.tabs.every(t=>!t.url));
  assert.equal(new Set(s.tabs.map(t=>t.id)).size,3);
  assert.equal(s.active,0);
  assert.equal(s.history.length,0);
  assert.equal(S.restore({browser:{v:2,tabs:[{}]}}).tabs.length,1);
});

test('full navigation trims fit alongside existing Unicode notes with all current pages intact', () => {
  let s = S.restore({});
  for(let t=0;t<8;t++) {
    if(t) s=S.newTab(s);
    for(let i=0;i<24;i++) s=visit(s,t+'/'+i+'/'+'x'.repeat(1340));
  }
  const existing={notes:[{content:'🌅'.repeat(10000)}]};
  const patch=S.persist(s,existing);
  assert.ok(Buffer.byteLength(JSON.stringify({...existing,...patch}))<=128*1024);
  assert.deepEqual(plain(S.restore(patch).tabs.map(t=>t.url)),plain(s.tabs.map(t=>t.url)));
  assert.equal(s.tabs.every(t=>t.history.length===24),true);
  assert.equal(S.persist(s,{notes:[{content:'x'.repeat(127*1024)}]}), null);
});

test('local matches prefer stable tab IDs, survive reindex and reject stale targets', () => {
  let s = S.restore({});
  s = visit(S.newTab(s, false), 'Atlas');
  s = S.toggleBookmark(s);
  const id = S.current(s).id;
  s = S.newTab(s, false);
  const hits = S.localResults(s, ' ATLAS ');
  assert.equal(hits.length, 1);
  assert.equal(hits[0].tabId, id);
  s = S.closeTab(s, 0);
  assert.equal(S.resolveMatch(s, hits[0]), 0);
  assert.equal(S.resolveMatch(S.closeTab(s, 0), hits[0]), -1);
  assert.equal(S.resolveMatch(visit(S.switchTab(s, 0), 'Elsewhere'), hits[0]), -1);
  assert.equal(S.localResults(S.closeTab(s, 0), 'atlas')[0].kind, 'bookmark');
});

test('local matches stay out of private sessions and exclude private or sensitive tabs', () => {
  let s = visit(S.restore({}), 'public');
  s = visit(S.newTab(s, true), 'secret');
  assert.equal(S.localResults(s, 'public').length, 0);
  s = visit(S.newTab(s, false), 'callback?token=secret');
  s = S.newTab(s, false);
  assert.equal(S.localResults(s, 'secret').length, 0);
  assert.equal(S.localResults(s, '').length, 0);
  assert.equal(S.localResults(s, 'public').length, 1);
});
