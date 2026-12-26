// Runs an app's test file with MEDIA_APP_ROOT set, so tests/loader.cjs
// mounts that app's routes. Usage: node run-app.cjs <app dir> <test> <rnqnx> <tron>
const path = require('node:path');
const {execFileSync} = require('node:child_process');

const [appRoot, test, ...rest] = process.argv.slice(2);
execFileSync(process.execPath, [path.join(appRoot, test), ...rest], {
  stdio: 'inherit',
  env: {...process.env, MEDIA_APP_ROOT: path.resolve(appRoot)},
});
