const test = require('node:test');
const assert = require('node:assert/strict');
const {actions, geometry} = require('./dock.js');
test('exact tappable coverage from compact to physical landscape', () => {
  for (const [width, height] of [[220,44],[262,44],[440,88],[524,88],[597,88]]) {
    const boxes = Array.from({length:5}, (_, i) => geometry(width, height, i));
    assert.equal(boxes.reduce((n, box) => n + box.width, 0),width);
    assert(boxes.every(box => box.width >= 44 && box.height >= 44 && 40 * box.scale <= box.width));
    assert(Math.max(...boxes.map(x => x.width))-Math.min(...boxes.map(x => x.width)) <= 1);
  }
});
test('the native navigation owner supplies count, forward/back availability, and stop', () => {
  const model = {page:false,busy:false,tabCount:3,next:false,back:true};
  assert.deepEqual(actions(model).map(x=>x.name), ['history','bookmarks','new','tabs','more']);
  model.page = true;
  assert.deepEqual(actions(model).map(x=>x.name), ['back','next','reload','tabs','more']);
  assert.equal(actions(model)[0].disabled, false);
  assert.equal(actions(model)[1].disabled, true);
  model.busy = true;
  assert.equal(actions(model)[2].name, 'stop');
  assert.equal(actions(model)[3].label, 'Tabs, 3 open');
  assert(actions(model).every(x=>x.label.length > 0));
});
