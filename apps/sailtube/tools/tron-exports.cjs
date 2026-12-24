/* The NYC-Tron entry points SailTube imports, shared by the type check, the
 * mounted test and the Metro build so all three resolve the same files. */
const fs = require('node:fs');
const path = require('node:path');

const USED = [
  ['core', ['theme', 'presets/tron']],
  ['ui', [
    'components/Button',
    'components/List',
    'components/TextField',
    'components/Toolbar',
    'components/data/VirtualList',
    'components/feedback/EmptyState',
    'components/feedback/ProgressBar',
    'components/overlays/Sheet',
    'components/theme/TronThemeProvider',
  ]],
];
// Exports whose React Native build needs an Expo UI host. Marathon has none,
// so these must come from the package's `qnx` condition.
const QNX_ONLY = new Set(['components/feedback/ProgressBar', 'components/overlays/Sheet']);

/** Import specifier -> built file, preferring the `qnx` export like the browser surface. */
function tronSubpaths(tron) {
  const registry = JSON.parse(fs.readFileSync(path.join(tron, 'registry/components.json'), 'utf8'));
  const subpaths = new Map();
  for (const [pkg, names] of USED) {
    const dir = path.join(tron, 'packages', pkg);
    const manifest = JSON.parse(fs.readFileSync(path.join(dir, 'package.json'), 'utf8'));
    for (const subpath of names) {
      const key = manifest.name + '/' + subpath;
      if (pkg === 'ui' && !registry.items.some(item => item.preferred && item.importPath === key))
        throw new Error('Unregistered NYC-Tron component ' + key);
      const entry = manifest.exports['./' + subpath];
      if (QNX_ONLY.has(subpath) && !entry?.qnx)
        throw new Error('Use a NYC-Tron UI build with the QNX export of ' + key);
      const target = entry?.qnx || entry?.['react-native'];
      if (!target) throw new Error('Missing React Native export ' + key);
      subpaths.set(key, path.join(dir, target));
    }
  }
  return subpaths;
}

/** Type declarations for the same specifiers, for tsc `paths`. */
function tronTypePaths(tron) {
  const paths = {};
  for (const [key, file] of tronSubpaths(tron)) paths[key] = [file.replace(/\.js$/, '.d.ts')];
  return paths;
}

/** Names the given built UI files, and the UI files they import, take from `react-native`. */
function uiPeerImports(files) {
  const names = new Set();
  const seen = new Set();
  const queue = files.filter(file => file.includes(path.join('packages', 'ui', 'dist')));
  while (queue.length) {
    const file = queue.pop();
    if (seen.has(file)) continue;
    seen.add(file);
    const source = fs.readFileSync(file, 'utf8');
    for (const match of source.matchAll(/import\s*\{([^}]*)\}\s*from\s*["']react-native["']/g)) {
      for (const part of match[1].split(',')) {
        const name = part.trim().split(/\s+as\s+/)[0].replace(/^type\s+/, '');
        if (name) names.add(name);
      }
    }
    for (const match of source.matchAll(/from\s*["'](\.[^"']+)["']/g)) {
      const target = path.resolve(path.dirname(file), match[1]);
      if (fs.existsSync(target)) queue.push(target);
    }
  }
  return [...names].sort();
}

module.exports = {tronSubpaths, tronTypePaths, uiPeerImports};
