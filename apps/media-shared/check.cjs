/* Checks apps/media-shared against the pinned React Native QNX and NYC-Tron
 * checkouts. Usage: node check.cjs <react-native-qnx> <nyc-tron-ui> <output> */
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {checkApp} = require('./tools/check-app.cjs');

const [framework, tron, output] = process.argv.slice(2).map(x => path.resolve(x));
if (!framework || !tron || !output) throw new Error('Usage: node check.cjs <react-native-qnx> <nyc-tron-ui> <output>');
checkApp({root: __dirname, dirs: ['src'], framework, tron, output});
for (const test of ['session', 'stores', 'components'])
  execFileSync(process.execPath, ['tests/' + test + '.cjs', framework, tron], {cwd: __dirname, stdio: 'inherit'});
