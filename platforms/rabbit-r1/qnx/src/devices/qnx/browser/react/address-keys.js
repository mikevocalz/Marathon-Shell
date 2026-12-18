// The Qt accessibility nodes and Tron controls use the same widths and labels.
// Only these fixed commands are accepted from the surface.
/** @type {Array<{action:AddressKey,text:string,label:string,min:number}>} */
const keys = [
  {action:'keyHttps', text:'https://', label:'Insert HTTPS prefix', min:78},
  {action:'keyWww', text:'www.', label:'Insert www dot', min:58},
  {action:'keyCom', text:'.com', label:'Insert dot com', min:54},
  {action:'keyOrg', text:'.org', label:'Insert dot org', min:52},
  {action:'keyNet', text:'.net', label:'Insert dot net', min:52},
  {action:'keyHyphen', text:'-', label:'Insert hyphen', min:44},
  {action:'keyAt', text:'@', label:'Insert at sign', min:44},
];

/** @param {number} width */
function addressKeys(width) {
  const visible = keys.slice();
  let spare = Math.floor(width) - visible.reduce((sum, k) => sum + k.min, 0) - 8*(visible.length-1);
  while (spare < 0 && visible.length) {
    const removed = visible.pop();
    if (removed) spare += removed.min + 8;
  }
  let x = 0;
  return visible.map((key,index) => {
    const extra = Math.floor(spare/(visible.length-index));
    const cell = Object.assign({},key,{x:x,width:key.min + extra});
    spare -= extra;
    x += cell.width + 8;
    return cell;
  });
}

if (typeof module !== 'undefined') module.exports = {addressKeys};
