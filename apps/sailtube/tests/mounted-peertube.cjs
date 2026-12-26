// The whole app on the PeerTube catalog: only the native objects are doubles,
// so this covers the provider, the stores and the routes together.
const assert = require('node:assert/strict');
const {app, mountApp, router} = require('./loader.cjs');
const {installNativeDoubles} = require('./doubles.cjs');
const {UUID, HLS, joined, web} = require('./peertube-fixtures.cjs');

async function main() {
  const native = installNativeDoubles();
  let offline = false;
  native.http = async address => {
    if (offline) throw new Error('NETWORK_UNAVAILABLE: no route');
    const answer = [
      ['peertube.tv/api/v1/videos?', {data: [web]}],
      ['/captions', {data: []}],
      ['framatube.org/api/v1/videos?', {data: [joined]}],
      ['/api/v1/videos/' + UUID, joined],
    ].find(([part]) => address.includes(part))?.[1];
    return answer ? {status: 200, body: JSON.stringify(answer)} : {status: 404, body: ''};
  };
  const {copy} = app('src/ui/copy.ts');
  const screen = await mountApp();

  // The feed shows PeerTube titles with their pictures.
  assert.ok(screen.texts().includes(joined.name));
  assert.equal(screen.find('Image').props.source.uri, joined.thumbnails[1].fileUrl);

  // Opening one plays the 360p stream that carries sound.
  await screen.press(joined.name);
  const id = UUID + '@framatube.org';
  assert.deepEqual(native.calls.splice(0), [['load', id, HLS + '/360.m3u8', 360, 0], ['play']]);
  assert.ok(screen.texts().includes(joined.name));
  await screen.act(() => router.back());

  // Now playing was added above it, and focus is still on the video.
  const {focusedRow} = app('src/stores/input.ts').useInputStore.getState();
  assert.equal(focusedRow.home, 4);
  assert.ok(screen.texts().indexOf(copy.home.nowPlaying) >= 0);

  // A video its server no longer has says so, and nothing is loaded.
  await screen.act(() => router.push('/watch/' + encodeURIComponent(UUID.replace('9', '1') + '@framatube.org')));
  assert.ok(screen.texts().includes('This video isn’t available.'), screen.texts().join(' | '));
  assert.ok(!native.calls.some(([name]) => name === 'load'));
  await screen.act(() => router.back());

  // Another server changes the feed. An address that is not one is refused.
  await screen.act(() => router.push('/settings/server'));
  const field = screen.find('TextInput');
  await screen.act(() => field.props.onChangeText('not a server'));
  await screen.press(copy.server.save);
  assert.ok(screen.texts().includes(copy.server.invalid));
  await screen.act(() => field.props.onChangeText('https://peertube.tv/'));
  await screen.press(copy.server.save);
  assert.ok(screen.texts().includes(web.name), screen.texts().join(' | '));

  // Offline, the feed offers to try again, and does.
  offline = true;
  await screen.act(() => app('src/stores/catalog.ts').useCatalogStore.getState().loadHome());
  assert.ok(screen.texts().includes(copy.catalog.offlineDetail));
  offline = false;
  await screen.press(copy.catalog.errorTitle);
  assert.ok(screen.texts().includes(web.name));

  assert.deepEqual([...app('src/tron/utilities.ts').unresolvedUtilities], []);
  console.log('PASS mounted routes on the PeerTube catalog');
}
main().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
