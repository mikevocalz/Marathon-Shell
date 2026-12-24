// The whole app through the real Expo Router with test doubles for the four
// native objects and the catalog: the wheel, the side button and Back drive
// it the way the R1 would.
const assert = require('node:assert/strict');
const {app, mountApp, router, reactNative} = require('./loader.cjs');
const {installNativeDoubles, catalogDouble, VIDEOS} = require('./doubles.cjs');

async function main() {
  const native = installNativeDoubles();
  app('src/catalog/catalog.ts').installCatalogProvider(catalogDouble);
  const {copy} = app('src/ui/copy.ts');
  const {useInputStore} = app('src/stores/input.ts');
  const {useAuthStore} = app('src/stores/auth.ts');
  const {ROW_HEIGHT} = app('src/ui/RowList.tsx');
  const screen = await mountApp();
  const hardware = (kind, steps = 0) => screen.act(() => native.input(kind, steps));
  const calls = () => native.calls.splice(0);
  const feedRenders = () => reactNative.listRenders.count;

  // Home: the feed is there, and the wheel moves the focused row and scrolls to it.
  assert.ok(screen.texts().includes(VIDEOS[0].title));
  await hardware('wheel', 4);
  assert.equal(useInputStore.getState().focusedRow.home, 4);
  assert.equal(reactNative.scrollOffsets.at(-1), 3 * ROW_HEIGHT);

  // The side button opens the focused video in the one playback session.
  await hardware('action');
  assert.deepEqual(calls(), [['load', 'video-2'], ['play']]);
  assert.ok(screen.texts().includes(VIDEOS[1].title));
  assert.ok(screen.texts().includes('0:00 / 1:00'));

  // In the player the wheel seeks and the side button pauses.
  await hardware('wheel', 2);
  assert.deepEqual(calls(), [['seekTo', 10_000]]);
  await hardware('action');
  assert.deepEqual(calls(), [['pause']]);
  await screen.press(copy.player.play);
  assert.deepEqual(calls(), [['play']]);

  // A long press opens player options; Back closes them and stays in the player.
  await hardware('action-long');
  assert.ok(screen.texts().includes(copy.player.preciseSeek));
  await hardware('back');
  assert.ok(!screen.texts().includes(copy.player.preciseSeek));
  assert.ok(screen.texts().includes(copy.player.pause));

  // Back leaves the player without stopping playback, and returns to the same row.
  await hardware('back');
  assert.deepEqual(calls(), []);
  assert.equal(reactNative.scrollOffsets.at(-1), 3 * ROW_HEIGHT);
  assert.ok(screen.texts().includes(copy.home.nowPlaying));

  // A position tick does not render the feed.
  const before = feedRenders();
  await screen.act(() => native.emitSnapshot({...native.snapshot, positionMs: 12_000}));
  assert.equal(feedRenders(), before);

  // Reopening the same video does not load it again.
  await screen.act(() => router.push('/watch/video-2'));
  assert.deepEqual(calls(), []);
  await hardware('back');

  // Search: the field keeps the wheel, the side button submits, Back leaves the field first.
  await screen.act(() => router.push('/search'));
  const field = screen.find('TextInput');
  await screen.act(() => field.props.onFocus());
  await screen.act(() => field.props.onChangeText('video 3'));
  await hardware('wheel', 1);
  assert.equal(useInputStore.getState().focusedRow.search, undefined);
  await hardware('action');
  assert.ok(screen.texts().includes('Test video 3'));
  assert.ok(!screen.texts().includes('Test video 1'));
  await hardware('back');
  assert.equal(useInputStore.getState().textFocused, false);
  assert.ok(screen.texts().includes(copy.search.title));
  await hardware('back');

  // Pairing shows Google's URL and code exactly as returned.
  await screen.act(() => router.push('/settings/account'));
  await screen.press(copy.account.connect);
  assert.deepEqual(calls(), [['startPairing']]);
  assert.ok(screen.texts().includes('https://www.google.com/device'));
  assert.ok(screen.texts().includes('GQVQ-JKEC'));
  assert.ok(screen.texts().includes(copy.pairing.waiting));

  // Back cancels the authorization before it leaves, and the code is gone from the store.
  await hardware('back');
  assert.deepEqual(calls(), [['cancelPairing']]);
  assert.deepEqual(useAuthStore.getState().view, {status: 'signed-out', notice: 'cancelled'});
  assert.ok(screen.texts().includes(copy.account.signedOut));

  // Approval on the phone shows the account. The store holds display fields only.
  await screen.press(copy.account.connect);
  native.account = {subject: 'sub-1', displayName: 'Test Person', email: 'person@example.test', avatarUrl: ''};
  await screen.act(() => native.emitAuthState({status: 'connected', intervalSeconds: 0, errorCode: ''}));
  assert.deepEqual(useAuthStore.getState().view, {
    status: 'connected',
    account: {subject: 'sub-1', displayName: 'Test Person', email: 'person@example.test'},
  });
  await screen.press(copy.pairing.done);
  assert.ok(screen.texts().includes('Test Person'));
  calls();

  // Disconnect asks first; Back closes the question without disconnecting.
  await screen.press(copy.account.disconnect);
  assert.ok(screen.texts().includes(copy.account.confirmDetail));
  await hardware('back');
  assert.deepEqual(calls(), []);
  await screen.press(copy.account.disconnect);
  await screen.press(copy.account.confirmAction);
  assert.deepEqual(calls(), [['disconnect']]);
  assert.ok(screen.texts().includes(copy.account.signedOut));

  console.log('PASS mounted routes with native test doubles');
}
main().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
