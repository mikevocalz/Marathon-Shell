/* Release build of Camera: Metro for the Marathon platform, then Hermes.
 * Usage: node bundle.cjs <react-native-qnx> <nyc-tron-ui> <output dir> */
const path = require('node:path');
const {execFileSync} = require('node:child_process');

// SailTube measured 2,228,609 bytes for the pinned Expo Router and React
// Native with one empty route. Camera adds LegendList, the shared media code
// and its routes; 2.75 MiB fails if a second router, an icon font or sample
// photos land in the release bundle.
const CEILING = 2883584;
execFileSync(
  process.execPath,
  [path.join(__dirname, '../media-shared/tools/bundle-app.cjs'), __dirname, 'MarathonCamera', String(CEILING), ...process.argv.slice(2)],
  {stdio: 'inherit'}
);
