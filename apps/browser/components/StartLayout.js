// Shared by the Fabric surface and the Qt accessibility tree. No page data.
/** @param {number} width @param {number} tabCount */
function startLayout(width, tabCount) {
  const sites = ['Google','YouTube','Figma','Mobbin'];
  const dock = ['History','Bookmarks','New tab','Tabs','More'];
  const actions = ['history','bookmarks','newTab','tabs','more'];
  /** @param {number} i @param {number} count @param {number} max */
  function cell(i,count,max) {
    const span = Math.min(max,width);
    const left = Math.round((width-span)/2+i*span/count);
    const right = Math.round((width-span)/2+(i+1)*span/count);
    return {left,width:right-left};
  }
  return [
    ...sites.map((label,i)=>Object.assign(cell(i,4,448),{top:0,height:96,label,action:label.toLowerCase()})),
    {left:0,width,top:116,height:64,label:'Search or enter URL',action:'address'},
    ...dock.map((name,i)=>Object.assign(cell(i,5,500),{top:200,height:60,
      label:i===3?'Tabs, '+tabCount+' open':name,action:actions[i]})),
  ];
}

if (typeof module !== 'undefined') module.exports = {startLayout};
