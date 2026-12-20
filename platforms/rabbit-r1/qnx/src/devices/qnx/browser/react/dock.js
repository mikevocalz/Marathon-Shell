'use strict';

// The native owner keeps URLs, page data and tab contents out of Hermes.
/** @param {DockSnapshot} model
 *  @returns {DockItem[]} */
function actions({page, busy, retry, back, next, tabCount}) {
  const count = Math.max(1, Math.trunc(tabCount) || 1);
  /** @type {DockItem[]} */
  const common = [
    {name:'tabs', label:`Tabs, ${count} open`, count},
    {name:'more', label:'More'},
  ];
  return page ? [
    {name:'back', label:'Back', disabled:!back},
    {name:'next', label:'Forward', disabled:!next},
    busy ? {name:'stop', label:'Stop loading'} : {name:'reload', label:retry?'Try again':'Reload'},
    ...common,
  ] : [
    {name:'history', label:'History'},
    {name:'bookmarks', label:'Bookmarks'},
    {name:'new', label:'New tab'},
    ...common,
  ];
}

// Adjacent integer boundaries cover the entire measured row, including the
// remainder of a landscape dock whose width is not divisible by five.
/** @param {number} width
 *  @param {number} height
 *  @param {number} index */
function geometry(width, height, index) {
  /** @param {number} i */
  const edge = i => Math.round(width * i / 5);
  return {width:edge(index + 1) - edge(index), height, scale:Math.min(height, width / 5) / 44};
}

module.exports = {actions, geometry};
