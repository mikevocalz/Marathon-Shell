import binaryToBase64 from 'react-native/Libraries/Utilities/binaryToBase64';

// Strokes supplied by the Shuri reference, in its original 24-unit viewBox.
// Qt's existing SVG image plugin paints these once per size and theme.
const paths = {
  history: 'M3 10a9 9 0 1 1 2 8M3 4v6h6m3-3v6l4 2',
  bookmarks: 'M6 3h12v18l-6-4-6 4Z',
  new: 'M4 12h16M12 4v16',
  more: 'M4 12h.5m7 0h.5m7 0h.5',
  back: 'M15 5l-7 7 7 7',
  next: 'M9 5l7 7-7 7',
  stop: 'M6 6l12 12M6 18 18 6',
  reload: 'M20 11a8 8 0 1 0-2.2 6.5M20 5v6h-6',
};

/** @param {DockSymbol} name
 *  @param {string} ink */
export function imageFor(name, ink) {
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48" viewBox="0 0 24 24"><path d="${paths[name]}" fill="none" stroke="${ink}" stroke-linecap="round" stroke-linejoin="round" stroke-width="1.75"/></svg>`;
  // QnxImageProvider caches base64 data URIs by digest. Only the static
  // ASCII paths and the app's validated color tokens enter this buffer.
  const bytes = new Uint8Array(svg.length);
  for (let i = 0; i < svg.length; i++) bytes[i] = svg.charCodeAt(i);
  return {uri:'data:image/svg+xml;base64,' + binaryToBase64(bytes)};
}
