// The whole app through the real Expo Router, on a host that installed no
// Nitro objects and with no catalog provider: what a build without the native
// half shows. Every route must render and say what is missing.
const assert = require('node:assert/strict');
const {app, mountApp, router} = require('./loader.cjs');

async function main() {
  const {copy, unavailableDetail} = app('src/ui/copy.ts');
  const {handleInput} = app('src/input/controller.ts');
  const {useInputStore} = app('src/stores/input.ts');
  const {unresolvedUtilities} = app('src/tron/utilities.ts');
  const screen = await mountApp();
  const missing = unavailableDetail('nitro-not-installed');

  assert.ok(screen.texts().includes(copy.catalog.notConfiguredTitle), 'home says there is no catalog');

  const routes = [
    ['/search', copy.catalog.notConfiguredDetail],
    ['/library', copy.library.historyDetail],
    ['/library/history', copy.library.historyEmptyTitle],
    ['/channel/UC123', copy.catalog.notConfiguredTitle],
    ['/watch/abc', missing],
    ['/settings', copy.settings.notSetUp],
    ['/settings/server', copy.server.save],
    ['/settings/account', copy.account.unavailableTitle],
    ['/auth/youtube', missing],
  ];
  for (const [route, expected] of routes) {
    await screen.act(() => router.push(route));
    assert.ok(screen.texts().includes(expected), `${route} shows "${expected}"; saw ${screen.texts().join(' | ')}`);
    for (const control of screen.controls()) {
      const style = screen.styleOf(control);
      const height = Math.max(style.minHeight ?? 0, style.height ?? 0);
      assert.ok(height >= 44, `${route}: "${control.props.accessibilityLabel}" is ${height} high`);
    }
    await screen.act(() => handleInput({kind: 'back'}));
    assert.ok(screen.texts().includes(copy.catalog.notConfiguredTitle), `Back from ${route} returns home`);
  }
  // The search field does not open for typing when there is nothing to search.
  await screen.act(() => router.push('/search'));
  assert.equal(useInputStore.getState().textFocused, false);

  assert.deepEqual([...unresolvedUtilities], [], 'every NYC-Tron class name resolved to a style');
  console.log('PASS mounted routes with no native objects');
}
main().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
