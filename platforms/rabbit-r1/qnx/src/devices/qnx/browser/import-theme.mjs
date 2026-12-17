// Reproduce the QML palette from a built NYC-Tron-UI checkout.
import { writeFileSync } from 'node:fs'
import { pathToFileURL } from 'node:url'
import { resolve } from 'node:path'
const file = resolve(process.argv[2], 'packages/core/dist/presets/tron.js')
const { tronDarkTheme } = await import(pathToFileURL(file))
const vars = { ...tronDarkTheme.colors, ...tronDarkTheme.shape }
const entries = Object.keys(vars).sort().map(k => 'var ' + k + ' = ' + JSON.stringify(vars[k]))
writeFileSync(new URL('./Tron.js', import.meta.url),
  '.pragma library\n// Generated from @nyc-tron/core tronDarkTheme. See Tron-LICENSE.\n' + entries.join('\n') + '\n')
