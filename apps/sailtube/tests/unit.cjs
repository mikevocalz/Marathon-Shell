// The input rules and the request rules, without React.
const assert = require('node:assert/strict');
const {app} = require('./loader.cjs');

const {dispatchInput, initialInputState, inputTarget, movedFocus, openOverlay} = app('src/input/dispatcher.ts');
const list = initialInputState;
const player = {...list, surface: 'player'};
const command = (state, event) => dispatchInput(state, event).command;

// The wheel moves through a list, and seeks while the player has input.
assert.deepEqual(command(list, {kind: 'wheel', steps: 2}), {type: 'move-focus', steps: 2});
assert.deepEqual(command(player, {kind: 'wheel', steps: -1}), {type: 'seek', deltaMs: -5000});
assert.deepEqual(command({...player, preciseSeek: true}, {kind: 'wheel', steps: 3}), {type: 'seek', deltaMs: 3000});
assert.equal(movedFocus(0, -1, 4), 0);
assert.equal(movedFocus(2, 5, 4), 3);

// A focused text field keeps the wheel; the side button submits it; Back leaves it first.
const typing = {...list, textFocused: true};
assert.deepEqual(command(typing, {kind: 'wheel', steps: 1}), {type: 'none'});
assert.deepEqual(command({...player, textFocused: true}, {kind: 'wheel', steps: 1}), {type: 'none'});
assert.deepEqual(command(typing, {kind: 'action'}), {type: 'submit-text'});
assert.deepEqual(dispatchInput(typing, {kind: 'back'}), {state: list, command: {type: 'blur-text'}});

// The side button plays or pauses in the player and activates the focused row elsewhere.
assert.deepEqual(command(player, {kind: 'action'}), {type: 'toggle-playback'});
assert.deepEqual(command(list, {kind: 'action'}), {type: 'activate'});

// A long press opens player options, and only in the player.
assert.deepEqual(command(list, {kind: 'action-long'}), {type: 'none'});
const options = dispatchInput(player, {kind: 'action-long'});
assert.deepEqual(options.command, {type: 'overlay-opened', id: 'player-actions'});
assert.equal(inputTarget(options.state), 'list');

// Full screen is an overlay that Back closes, and the player keeps the wheel and the side button.
const fullscreen = openOverlay(player, 'fullscreen');
assert.deepEqual(command(fullscreen, {kind: 'action'}), {type: 'toggle-playback'});
assert.deepEqual(command(fullscreen, {kind: 'wheel', steps: 1}), {type: 'seek', deltaMs: 5000});
assert.equal(inputTarget(openOverlay(fullscreen, 'player-actions')), 'list');
assert.deepEqual(command(fullscreen, {kind: 'back'}), {type: 'overlay-dismissed', id: 'fullscreen'});

// Back closes the topmost overlay before it leaves the route, and input returns to the player.
const stacked = openOverlay(options.state, 'disconnect-confirm');
const first = dispatchInput(stacked, {kind: 'back'});
assert.deepEqual(first.command, {type: 'overlay-dismissed', id: 'disconnect-confirm'});
const second = dispatchInput(first.state, {kind: 'back'});
assert.deepEqual(second.command, {type: 'overlay-dismissed', id: 'player-actions'});
assert.equal(inputTarget(second.state), 'player');
assert.deepEqual(command(second.state, {kind: 'back'}), {type: 'route-back'});
console.log('PASS input dispatcher');

async function requests() {
  const {installCatalogProvider} = app('src/catalog/catalog.ts');
  const {useCatalogStore} = app('src/stores/catalog.ts');
  const store = useCatalogStore.getState();

  store.submitSearch('boats');
  assert.equal(useCatalogStore.getState().search.status, 'not-configured');

  // A slow first search must not replace the result of the search after it.
  const pending = new Map();
  installCatalogProvider({
    searchVideos: (query, signal) => new Promise(resolve => pending.set(query, {resolve, signal})),
  });
  store.submitSearch('first');
  store.submitSearch(' second ');
  assert.equal(pending.get('first').signal.aborted, true);
  pending.get('second').resolve([{id: 'b', title: 'Second'}]);
  pending.get('first').resolve([{id: 'a', title: 'First'}]);
  await new Promise(setImmediate);
  assert.deepEqual(useCatalogStore.getState().search, {status: 'ready', data: [{id: 'b', title: 'Second'}]});
  assert.deepEqual(useCatalogStore.getState().recent, ['second', 'first', 'boats']);
  console.log('PASS catalog requests');
}
requests().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
