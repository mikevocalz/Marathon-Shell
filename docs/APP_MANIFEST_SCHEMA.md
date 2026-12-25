# Marathon App Manifest

Every Marathon app has a `manifest.json` at its root. This page explains it;
two files define it:

- [`schemas/marathon-app-manifest-v1.schema.json`](../schemas/marathon-app-manifest-v1.schema.json),
  a JSON Schema (draft 2020-12) listing every field, its type and its
  allowed values. Where this page and the schema disagree, the schema is right.
- [`schemas/marathon-permissions-v1.json`](../schemas/marathon-permissions-v1.json),
  the permission vocabulary: each name, the wording the user sees, and
  whether it is *sensitive* or *restricted*. The shell's permission manager
  reads its names and wording from this file (through
  `marathon_apps::permissions`), so the prompt,
  Settings and the lint always agree.

Editors that support JSON Schema can validate a manifest as you type when it
names the schema with `"$schema"`.

## Lint

```bash
marathon-dev lint ./my-app                # an app directory
marathon-dev lint my-app-1.0.0.marathon   # a package
marathon-dev lint --system-app apps/*/    # Marathon's own apps
```

Each finding prints its rule, a JSON pointer into the manifest (or the file
concerned) and a message. Any error makes the command exit 1. ctest runs
`Lint_AppManifests` over every app in `apps/`, so CI fails when an in-tree
manifest drifts.

`--system-app` is for the apps in this repository. It allows the things a
third-party app may not have: a single-word id, `"protected": true` and the
restricted permissions.

| Rule | Checks |
|---|---|
| `manifest` | `manifest.json` exists and is JSON |
| `schema` | the manifest matches the schema: required fields, types, enums, no unknown keys |
| `id` | third-party ids are reverse-DNS (`com.example.app`) and not under `org.marathonos` |
| `protected` | only Marathon's own apps are protected |
| `permission` | restricted permissions (`system`, `terminal`) only in Marathon's own apps |
| `permission-reason` | every sensitive permission has a reason in `permissionReasons`, and every reason is for a requested permission |
| `background-tasks` | scheduled work is supported only for OS-installed apps; user packages must not advertise schedules that cannot run |
| `background-task` | scheduled task ids are unique within the app |
| `background-action` | each scheduled action is declared once in the app's Keel Actions manifest, accepts empty arguments and requires no confirmation |
| `files` | `entryPoint` and `icon` exist in the app |
| `tested-on` | each width in `testedOn.widths` is laid out by a test under `tests/` (`width: N`), and `keyboard` is only declared when a test sends key events |
| `id-cmake` | `add_marathon_app(...)` and `install_keel_actions(...)` in `CMakeLists.txt` use the app id, which names the install directory and the `org.marathonos.<id>` D-Bus name |
| `id-keel-actions` | the Keel Actions manifest's `appId` is `org.marathonos.<id>` |
| `id-directory` | with `--system-app`, the app's directory is named after its id |
| `id-package` | (warning) the package is named `<id>.marathon` or `<id>-<version>.marathon` |
| `package` | the package extracts (the installer's archive rules: no symlinks, no paths outside the app) |

The schema validation uses the [`jsonschema`](https://crates.io/crates/jsonschema)
crate; the rules are in `crates/marathon-apps/src/manifest.rs`.

## Example

```json
{
  "manifestVersion": 1,
  "id": "com.example.notes",
  "name": "Notes",
  "version": "1.0.0",
  "entryPoint": "NotesApp.qml",
  "icon": "assets/icon.svg",
  "author": "Example Ltd",
  "permissions": ["network", "location"],
  "permissionReasons": {
    "location": "Tags each note with where you wrote it"
  },
  "categories": ["Productivity"],
  "searchKeywords": ["notes", "memo", "write"],
  "deepLinks": {
    "new": { "title": "New Note", "description": "Create a new note", "keywords": ["create", "add"] }
  },
  "testedOn": { "widths": [540, 720], "inputModes": ["touch", "keyboard"] },
  "dataLifecycle": { "appData": "remove", "cache": "remove" }
}
```

## Fields

Required: `manifestVersion`, `id`, `name`, `version`, `icon`, `author`,
`testedOn`, `dataLifecycle`, and one entry: `entryPoint` for a QML app or
`reactNative` for a React Native app.

| Field | Type | Meaning |
|---|---|---|
| `manifestVersion` | `1` \| `2` | The manifest format: `2` with a `reactNative` entry, `1` otherwise. |
| `id` | string | The app id: the install directory, the Wayland `app_id`, the permission store key and the `org.marathonos.<id>` D-Bus name. Lowercase letters, digits, `_` and `-` in dot-separated parts, each starting with a letter. Third-party apps use reverse-DNS; single words are Marathon's. |
| `name` | string | Display name in the app grid and search. |
| `version` | string | Semantic version, `MAJOR.MINOR.PATCH`. |
| `entryPoint` | string | The main `.qml` file, relative to the manifest. |
| `reactNative` | object | `{ bundle, component }` for an app the React Native QNX host runs (below). |
| `icon` | string | An `.svg` or `.png`, relative to the manifest. |
| `author` | string | Developer or organisation. |
| `description` | string | One or two sentences. |
| `permissions` | array | Names from the permission vocabulary. |
| `permissionReasons` | object | Permission name → why the app needs it, shown to the user (10–300 characters). Required for every sensitive permission. |
| `minShellVersion` | string | Oldest shell the app runs on. |
| `minImage` | string | Set by `scripts/reef/publish-apps` on a copy of an OS app that Reef installs: the oldest `IMAGE_VERSION` it runs on (the image it was built against). Ignored for the OS's own copy. |
| `protected` | boolean | A system app: cannot be uninstalled and holds its permissions without a prompt. Honoured only for an app the OS installed or signed with a system key ([CODE_SIGNING_GUIDE.md](CODE_SIGNING_GUIDE.md#trusted-keys)); ignored for any other. |
| `toolkit` | `keel` \| `marathonui` | How the runner hosts the app. Default `keel`. |
| `categories` | array | `Communication`, `Productivity`, `Entertainment`, `Utility`, `System`. |
| `handlesUriSchemes` | array | URI schemes the app opens (`tel`, `mailto`, ...). |
| `defaultFor` | array | Default-app roles: `browser`, `dialer`, `messaging`, `email`, `camera`, `gallery`, `music`, `video`, `files`. |
| `shareMethods` | array | What the app receives from the share sheet (below). |
| `searchKeywords` | array | Extra search terms for the app. |
| `deepLinks` | object | Route → `{ title, description, keywords }`, indexed by search (below). |
| `backgroundCapabilities` | array | Categories the app may hold `AppLifecycle1.BeginBackgroundTask` for: `active-call`, `active-navigation`, `audio-playback`, `countdown-timer`, `download`, `location-tracking`, `periodic-sync`, `recording`. |
| `backgroundTasks` | array | Up to eight periodic Keel actions, currently for OS-installed apps only. Each has a unique `id`, an `action` and a supported `intervalMinutes`; optional constraints and bounds are in [BACKGROUND_WORK.md](BACKGROUND_WORK.md). A network constraint requires the `network` permission. This field schedules invocations; it grants no permission or background lifetime claim. |
| `requiresQtModules` | array | `webengine`: the runner loads QtWebEngine before the app starts. |
| `chromiumFlags` | string | Space-separated Chromium switches over the device default. Needs `requiresQtModules: ["webengine"]`. |
| `testedOn` | object | Below. |
| `dataLifecycle` | object | Below. |

### Permissions

The vocabulary file lists every permission. Two flags matter to a manifest:

- **sensitive**: the app must say why it asks, in `permissionReasons`. The
  reason is the app's own words next to the system's description of the
  permission, as iOS shows an app's usage description.
- **restricted**: only Marathon's own apps may ask (`system`, `terminal`).

`storage` grants both the media folders (Pictures, Music, Videos, Documents,
Downloads, DCIM) and access to the app's own keys in shell settings
(`Settings.get("<id>/...")`), so an app that only keeps settings there still
needs it.

### testedOn

```json
"testedOn": { "widths": [540, 720], "inputModes": ["touch", "keyboard"] }
```

- `widths`: window widths, in pixels, that the app's tests lay it out at
  (540 is the phone canvas the QML suites use, 720 the square and phone
  panels). The lint looks for each as `width: N` under `tests/`.
- `inputModes`: `touch` (required), `keyboard` (a physical keyboard, as on
  the HackberryPi; a test must send key events), `pointer`.

### dataLifecycle

What uninstalling the app does to its data, after Luma's `[lifecycle]` table.

| Key | Values | Covers |
|---|---|---|
| `appData` | `remove` \| `keep` | `$XDG_DATA_HOME/marathon-apps/<id>`, `$XDG_CONFIG_HOME/marathon-apps/<id>`, the app's dconf keys under `/apps/<id>/` and its `<id>/` keys in shell settings |
| `cache` | `remove` | `$XDG_CACHE_HOME/marathon-apps/<id>` |
| `secrets` | `remove` \| `keep` | the app's Secret Service items; declared exactly when the app requests `secret-service` |
| `userFiles` | `preserve` | files the app wrote to the media folders, which are never deleted with the app; only with `storage` |

Uninstalling first removes the published installation. Code generations and
writable directories are retained until a later device boot proves that old
runners are gone. Settings lists pending cleanup even after the app leaves the
launcher; **Retry cleanup** or `marathon-dev uninstall <id>` resumes the recorded
operation. Reinstalling that ID is refused until filesystem cleanup finishes.

The cache is removed on that retry. Data and config directories are removed
unless `appData` is `keep`; media folder files stay. Removing an installed update
of a bundled system app preserves its writable directories and cache because
the bundled app still uses them. Shared dconf and shell settings cleanup is
reported as unsupported when removal was requested. `secrets` is not acted on:
apps reach the Secret Service directly and its items carry no reliable app id,
so the uninstaller cannot identify an app's passwords safely. Neither the UI
nor CLI reports full cleanup for these unsupported categories. See
[app lifecycle transaction boundaries](v2/APP_LIFECYCLE_TRANSACTIONS.md).

## Share methods

`shareMethods` puts the app in the share sheet for the types it lists. Each
method is a `Sailfish.Share` `ShareProvider` with the same `name` as its
`method`, which the app serves at `/share/<name>` on its
`org.marathonos.<id>` D-Bus name.

```json
"shareMethods": [
  { "name": "text", "title": "New note", "mimeTypes": ["text/plain", "text/x-url"] }
]
```

- `name`: lowercase letters, digits and `_` (a D-Bus path element).
- `title`: what the sheet shows under the app's icon.
- `mimeTypes`: the types offered, exact or `image/*`.

When the user picks the app, the shell brings it to the front, starting it
if needed, and calls `org.sailfishos.share.share(a{sv})` on that object.
Text arrives as `{name, data}` maps; files arrive as `{name,
fileDescriptor}`, which `ShareProvider` copies into the app's cache, so the
app needs no `storage` permission to receive one.

## Deep links

`deepLinks` lists pages search can open. Each key is a route; the value has
a `title` and `description` (required) and optional `keywords`.

```json
"deepLinks": {
  "wifi": {
    "title": "WiFi Settings",
    "description": "Manage wireless network connections",
    "keywords": ["network", "internet", "wireless"]
  }
}
```

The shell indexes them when it scans the app. When the user picks one, the
shell launches the app with the route in `MARATHON_APP_ROUTE`, or, if it is
running, emits `NavigationRouter.deepLinkRequested(appId, route, params)`.
`apps/settings/SettingsApp.qml` handles both.

## React Native apps

An app built with React Native QNX names its Hermes bundle instead of a QML
file:

```json
{
  "manifestVersion": 2,
  "id": "photos-rn",
  "name": "Photos",
  "reactNative": { "bundle": "MarathonPhotos.hbc", "component": "MarathonPhotos" },
  ...
}
```

- `bundle` is Hermes bytecode (`.hbc`) inside the app, built by the app's
  `bundle.cjs`. `component` is the name the bundle passes to
  `AppRegistry.registerComponent`.
- The manifest cannot name an executable. The shell starts the one host the
  OS installs, `/usr/libexec/react-native-qnx/rnqnx-host`, with the
  `rnqnx-runtime.json` that describes it beside it. `MARATHON_RN_HOST` points
  a development shell at another build.
- The host runs in the same bubblewrap sandbox and Wayland security-context
  socket as a QML app's runner, with the manifest's permissions. It never
  adopts a warm spare: spares are QML runners.
- The host gets `--app-id`, `--app-name`, `--component-name`,
  `--runner-details` and `--bundle` as separate arguments. Its application id
  is `org.marathonos.<id>` for a single-word id and the id itself otherwise,
  with each hyphen written as an underscore, so a React Native app's id has no
  underscore of its own.
- A route from search or a deep link goes in `MARATHON_APP_ROUTE` and
  `MARATHON_APP_ROUTE_PARAMS`; the host takes no `--route` argument.
- `entryPoint`, `toolkit`, `requiresQtModules`, `chromiumFlags` and
  `backgroundTasks` belong to the QML runner and are refused beside
  `reactNative`.

Before it starts the host, the shell checks that the bundle is a regular file
inside the app with no symlink on its path, that its header is Hermes
bytecode, and that the bytecode version matches the host's
`hermesBytecodeVersion`. A failed check fails the launch with one of these
codes, which the launch-failure message and the log carry:

| Code | Meaning |
|---|---|
| `rn-host-missing` | No host at the host path |
| `rn-host-undescribed` | No `rnqnx-runtime.json` (schema `rnqnx-runtime/v1`) beside the host |
| `rn-bundle-outside-app` | The bundle is missing, a symlink, or outside the app |
| `rn-bundle-not-hermes` | The bundle has no Hermes header |
| `rn-bytecode-mismatch` | The bundle and the host have different bytecode versions |
| `rn-invalid-identity` | The id, name or component cannot be the host's identity |

`marathon-dev lint` on a source tree warns when the bundle is missing, since
`bundle.cjs` builds it; on a package it is an error. `testedOn` is read from
QML tests only, so the lint does not check it for a React Native app and says
so. In this repository, `add_react_native_app` in `apps/CMakeLists.txt`
installs an app only when `MARATHON_RN_BUNDLE_DIR` holds its prebuilt bundle.

## What else checks the manifest

- The scanner (`marathon_apps::apps`) skips a manifest without `id` or
  `name`, or without exactly one of `entryPoint` and a complete
  `reactNative`.
- The packager and installer require `id`, `name`, `version` and `icon`, and
  that the entry point or the Hermes bundle exists. The installer also checks
  the bundle's Hermes header.

Neither runs the full contract; `marathon-dev lint` does.

The user installer additionally rejects nonempty or malformed
`backgroundTasks`: it cannot yet register, revoke and remove third-party
schedules. The system-app lint mode does not change this install policy.

The installer also shows each declared permission to the user in words, refuses
a package that declares one it can't describe, and holds an update that adds
permissions until the user agrees (docs/CODE_SIGNING_GUIDE.md).

## See also

- `apps/template/manifest.json`, `apps/settings/manifest.json`
- [PERMISSION_GUIDE.md](PERMISSION_GUIDE.md)
- [PUBLISHING_GUIDE.md](PUBLISHING_GUIDE.md)
