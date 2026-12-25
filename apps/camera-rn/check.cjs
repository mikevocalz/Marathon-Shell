/* Checks Camera against the pinned React Native QNX and NYC-Tron checkouts:
 * lint, the state-hook ban, the type check and the screen tests.
 * Usage: node check.cjs <react-native-qnx> <nyc-tron-ui> <output> */
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {checkApp} = require('../media-shared/tools/check-app.cjs');

const [framework, tron, output] = process.argv.slice(2).map(x => path.resolve(x));
if (!framework || !tron || !output) throw new Error('Usage: node check.cjs <react-native-qnx> <nyc-tron-ui> <output>');
checkApp({root: __dirname, dirs: ['app', 'src'], framework, tron, output});
execFileSync(process.execPath, [path.join(__dirname, '../media-shared/tests/run-app.cjs'), __dirname, 'tests/screens.cjs', framework, tron], {stdio: 'inherit'});
