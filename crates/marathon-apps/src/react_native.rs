//! React Native apps: a manifest's `reactNative` entry names a Hermes
//! bytecode bundle and the component it registers. The OS installs one
//! React Native QNX host ([`paths::react_native_host`]); an app never picks
//! the executable that runs it. [`plan`] turns an app into the host's
//! argument vector after checking that the bundle is a regular file inside
//! the app and that its bytecode version is the one the host was built for.

use std::fmt;
use std::fs;
use std::io::Read;
use std::path::{Path, PathBuf};

use serde::Deserialize;

use crate::apps::App;
use crate::paths;

/// A manifest's `reactNative` entry.
#[derive(Debug, Clone, PartialEq, Eq, Default, Deserialize)]
#[serde(default)]
pub struct Entry {
    /// The Hermes bundle, relative to the manifest.
    pub bundle: String,
    /// The name the bundle passes to `AppRegistry.registerComponent`.
    pub component: String,
}

/// The first eight bytes of a Hermes bytecode file, little-endian.
const HERMES_MAGIC: u64 = 0x1F19_03C1_03BC_1FC6;

/// The bytecode version in a Hermes file's header, or `None` when the bytes
/// do not start with the Hermes magic.
pub fn bytecode_version(header: &[u8]) -> Option<u32> {
    let magic = u64::from_le_bytes(header.get(..8)?.try_into().ok()?);
    let version = u32::from_le_bytes(header.get(8..12)?.try_into().ok()?);
    (magic == HERMES_MAGIC).then_some(version)
}

/// The bytecode version of the Hermes file at `path`.
pub fn file_bytecode_version(path: &Path) -> Result<u32, LaunchError> {
    let mut header = [0_u8; 12];
    fs::File::open(path)
        .and_then(|mut file| file.read_exact(&mut header))
        .ok()
        .ok_or(LaunchError::NotHermes)?;
    bytecode_version(&header).ok_or(LaunchError::NotHermes)
}

/// Why a React Native app cannot start. Each has a stable [`code`](Self::code)
/// the shell shows and logs.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum LaunchError {
    /// The app's manifest has no `reactNative` entry.
    NotReactNative,
    /// No host executable at [`paths::react_native_host`].
    HostMissing(PathBuf),
    /// The host's `rnqnx-runtime.json` is missing or does not say which
    /// bytecode version the host runs.
    HostUndescribed(PathBuf),
    /// The bundle is not a regular file inside the app's directory.
    BundleOutsideApp(String),
    /// The bundle does not start with a Hermes bytecode header.
    NotHermes,
    /// The bundle was compiled for another bytecode version than the host's.
    BytecodeMismatch { bundle: u32, host: u32 },
    /// The app's id, name or component cannot become the host's identity.
    InvalidIdentity(&'static str),
}

impl LaunchError {
    /// A stable code for logs, tests and the launch-failure message.
    pub const fn code(&self) -> &'static str {
        match self {
            Self::NotReactNative => "rn-not-react-native",
            Self::HostMissing(_) => "rn-host-missing",
            Self::HostUndescribed(_) => "rn-host-undescribed",
            Self::BundleOutsideApp(_) => "rn-bundle-outside-app",
            Self::NotHermes => "rn-bundle-not-hermes",
            Self::BytecodeMismatch { .. } => "rn-bytecode-mismatch",
            Self::InvalidIdentity(_) => "rn-invalid-identity",
        }
    }
}

impl fmt::Display for LaunchError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        let code = self.code();
        match self {
            Self::NotReactNative => write!(f, "{code}: the app has no reactNative entry"),
            Self::HostMissing(path) => write!(
                f,
                "{code}: the React Native QNX host is not installed at {}",
                path.display()
            ),
            Self::HostUndescribed(path) => write!(
                f,
                "{code}: {} does not give the host's hermesBytecodeVersion",
                path.display()
            ),
            Self::BundleOutsideApp(bundle) => write!(
                f,
                "{code}: {bundle} is not a regular file inside the app"
            ),
            Self::NotHermes => write!(f, "{code}: the bundle is not Hermes bytecode"),
            Self::BytecodeMismatch { bundle, host } => write!(
                f,
                "{code}: the bundle is Hermes bytecode version {bundle}, the host runs version {host}"
            ),
            Self::InvalidIdentity(what) => write!(f, "{code}: {what}"),
        }
    }
}

impl std::error::Error for LaunchError {}

/// The installed React Native QNX host and the bytecode version it runs.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Host {
    pub program: PathBuf,
    /// The host's `rnqnx-runtime.json`, which the host also reads itself.
    pub details: PathBuf,
    pub bytecode_version: u32,
}

#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
struct RuntimeDetails {
    schema: String,
    hermes_bytecode_version: u32,
}

impl Host {
    /// The host at [`paths::react_native_host`], described by the
    /// `rnqnx-runtime.json` beside it.
    pub fn installed() -> Result<Self, LaunchError> {
        Self::at(&paths::react_native_host())
    }

    /// The host at `program`, described by the `rnqnx-runtime.json` beside it.
    pub fn at(program: &Path) -> Result<Self, LaunchError> {
        if !fs::metadata(program).is_ok_and(|m| m.is_file()) {
            return Err(LaunchError::HostMissing(program.to_owned()));
        }
        let details = program.with_file_name("rnqnx-runtime.json");
        let described: RuntimeDetails = fs::read(&details)
            .ok()
            .and_then(|bytes| serde_json::from_slice(&bytes).ok())
            .filter(|d: &RuntimeDetails| d.schema == "rnqnx-runtime/v1")
            .ok_or_else(|| LaunchError::HostUndescribed(details.clone()))?;
        Ok(Self {
            program: program.to_owned(),
            details,
            bytecode_version: described.hermes_bytecode_version,
        })
    }
}

/// The host's application id for a Marathon app id: `org.marathonos.<id>`
/// for Marathon's single-word ids, the reverse-DNS id itself otherwise, each
/// hyphen written as an underscore. The manifest schema keeps underscores out
/// of a React Native app's id, so two apps never share a host id.
pub fn host_app_id(app_id: &str) -> Result<String, LaunchError> {
    let valid = !app_id.is_empty()
        && app_id.split('.').all(|part| {
            part.starts_with(|c: char| c.is_ascii_lowercase())
                && part
                    .chars()
                    .all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == '-')
        });
    if !valid {
        return Err(LaunchError::InvalidIdentity(
            "a React Native app's id is lowercase letters, digits and hyphens in dot-separated parts",
        ));
    }
    let id = if app_id.contains('.') {
        app_id.to_owned()
    } else {
        format!("org.marathonos.{app_id}")
    };
    Ok(id.replace('-', "_"))
}

fn check_name(name: &str) -> Result<(), LaunchError> {
    let length = name.chars().count();
    if length == 0
        || length > 128
        || name.trim() != name
        || name
            .chars()
            .any(|c| c.is_control() || c == '\u{2028}' || c == '\u{2029}')
    {
        return Err(LaunchError::InvalidIdentity(
            "the app's name is 1-128 characters with no control characters or surrounding spaces",
        ));
    }
    Ok(())
}

fn check_component(component: &str) -> Result<(), LaunchError> {
    let mut chars = component.chars();
    let valid = chars.next().is_some_and(|c| c.is_ascii_alphabetic())
        && chars.all(|c| c.is_ascii_alphanumeric() || c == '_')
        && component.len() <= 128;
    if valid {
        Ok(())
    } else {
        Err(LaunchError::InvalidIdentity(
            "the component is an ASCII identifier of 1-128 characters",
        ))
    }
}

/// The bundle of `entry` in `app_dir`, resolved: a regular file, no symlink
/// on the way, inside the app's directory.
pub fn resolve_bundle(app_dir: &Path, entry: &Entry) -> Result<PathBuf, LaunchError> {
    let outside = || LaunchError::BundleOutsideApp(entry.bundle.clone());
    let relative = Path::new(&entry.bundle);
    let plain = !entry.bundle.is_empty()
        && relative.is_relative()
        && relative
            .components()
            .all(|c| matches!(c, std::path::Component::Normal(_)));
    if !plain {
        return Err(outside());
    }
    let root = fs::canonicalize(app_dir).ok().ok_or_else(outside)?;
    let mut path = root.clone();
    for part in relative.components() {
        path.push(part);
        let metadata = fs::symlink_metadata(&path).ok().ok_or_else(outside)?;
        if metadata.file_type().is_symlink() {
            return Err(outside());
        }
    }
    let resolved = fs::canonicalize(&path).ok().ok_or_else(outside)?;
    if !resolved.starts_with(&root) || !fs::metadata(&resolved).is_ok_and(|m| m.is_file()) {
        return Err(outside());
    }
    Ok(resolved)
}

/// The host command for one React Native app: the program and its literal
/// arguments, never joined into a shell string.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Launch {
    pub program: PathBuf,
    pub arguments: Vec<String>,
}

/// How `host` starts `app`, after checking the bundle and the identity.
pub fn plan(app: &App, host: &Host) -> Result<Launch, LaunchError> {
    let entry = app
        .react_native
        .as_ref()
        .ok_or(LaunchError::NotReactNative)?;
    let app_id = host_app_id(&app.id)?;
    check_name(&app.name)?;
    check_component(&entry.component)?;
    let bundle = resolve_bundle(&app.path, entry)?;
    let version = file_bytecode_version(&bundle)?;
    if version != host.bytecode_version {
        return Err(LaunchError::BytecodeMismatch {
            bundle: version,
            host: host.bytecode_version,
        });
    }
    Ok(Launch {
        program: host.program.clone(),
        arguments: vec![
            "--app-id".to_owned(),
            app_id,
            "--app-name".to_owned(),
            app.name.clone(),
            "--component-name".to_owned(),
            entry.component.clone(),
            "--runner-details".to_owned(),
            host.details.to_string_lossy().into_owned(),
            "--bundle".to_owned(),
            bundle.to_string_lossy().into_owned(),
        ],
    })
}

/// A Hermes bytecode header of `version`, followed by padding.
#[cfg(test)]
pub(crate) fn hermes_fixture(version: u32) -> Vec<u8> {
    let mut bytes = HERMES_MAGIC.to_le_bytes().to_vec();
    bytes.extend(version.to_le_bytes());
    bytes.extend([0_u8; 20]);
    bytes
}

#[cfg(test)]
#[allow(clippy::unwrap_used, reason = "tests")]
mod tests {
    use super::*;

    use super::hermes_fixture as hermes;

    fn host(dir: &Path, version: u32) -> Host {
        let program = dir.join("rnqnx-host");
        fs::write(&program, "host").unwrap();
        fs::write(
            dir.join("rnqnx-runtime.json"),
            format!(r#"{{"schema":"rnqnx-runtime/v1","runnerId":"test","hermesBytecodeVersion":{version}}}"#),
        )
        .unwrap();
        Host::at(&program).unwrap()
    }

    fn app(dir: &Path, id: &str) -> App {
        let path = dir.join("app");
        fs::create_dir_all(&path).unwrap();
        fs::write(path.join("MarathonPhotos.hbc"), hermes(99)).unwrap();
        App {
            id: id.to_owned(),
            name: "Photos".to_owned(),
            react_native: Some(Entry {
                bundle: "MarathonPhotos.hbc".to_owned(),
                component: "MarathonPhotos".to_owned(),
            }),
            path,
            ..App::default()
        }
    }

    #[test]
    fn reads_the_hermes_header() {
        assert_eq!(bytecode_version(&hermes(99)), Some(99));
        assert_eq!(bytecode_version(b"var x = 1;\nvar y = 2;"), None);
        assert_eq!(bytecode_version(&hermes(99)[..11]), None);
    }

    #[test]
    fn plans_the_host_command() {
        let root = tempfile::tempdir().unwrap();
        let host = host(root.path(), 99);
        let app = app(root.path(), "photos-rn");
        let launch = plan(&app, &host).unwrap();
        assert_eq!(launch.program, root.path().join("rnqnx-host"));
        let bundle = fs::canonicalize(app.path.join("MarathonPhotos.hbc")).unwrap();
        assert_eq!(
            launch.arguments,
            [
                "--app-id",
                "org.marathonos.photos_rn",
                "--app-name",
                "Photos",
                "--component-name",
                "MarathonPhotos",
                "--runner-details",
                root.path().join("rnqnx-runtime.json").to_str().unwrap(),
                "--bundle",
                bundle.to_str().unwrap(),
            ]
        );
    }

    #[test]
    fn host_ids() {
        assert_eq!(
            host_app_id("photos-rn").unwrap(),
            "org.marathonos.photos_rn"
        );
        assert_eq!(
            host_app_id("com.example.my-app").unwrap(),
            "com.example.my_app"
        );
        for bad in [
            "",
            "photos_rn",
            "Photos",
            "1photos",
            "com..example",
            "com.example.",
        ] {
            assert_eq!(
                host_app_id(bad).unwrap_err().code(),
                "rn-invalid-identity",
                "{bad}"
            );
        }
    }

    #[test]
    fn refuses_what_the_host_cannot_run() {
        let root = tempfile::tempdir().unwrap();
        let host99 = host(root.path(), 99);
        let base = app(root.path(), "photos-rn");
        let code = |app: &App, host: &Host| plan(app, host).unwrap_err().code();

        let mut qml = base.clone();
        qml.react_native = None;
        assert_eq!(code(&qml, &host99), "rn-not-react-native");

        let newer = Host {
            bytecode_version: 100,
            ..host99.clone()
        };
        assert_eq!(
            plan(&base, &newer).unwrap_err(),
            LaunchError::BytecodeMismatch {
                bundle: 99,
                host: 100
            }
        );

        fs::write(base.path.join("MarathonPhotos.hbc"), "var source = 1;").unwrap();
        assert_eq!(code(&base, &host99), "rn-bundle-not-hermes");
        fs::write(base.path.join("MarathonPhotos.hbc"), hermes(99)).unwrap();

        for bundle in [
            "../MarathonPhotos.hbc",
            "/etc/passwd.hbc",
            "missing.hbc",
            "",
        ] {
            let mut escaping = base.clone();
            escaping.react_native.as_mut().unwrap().bundle = bundle.to_owned();
            assert_eq!(
                code(&escaping, &host99),
                "rn-bundle-outside-app",
                "{bundle}"
            );
        }

        #[cfg(unix)]
        {
            fs::write(root.path().join("outside.hbc"), hermes(99)).unwrap();
            std::os::unix::fs::symlink(
                root.path().join("outside.hbc"),
                base.path.join("linked.hbc"),
            )
            .unwrap();
            let mut linked = base.clone();
            linked.react_native.as_mut().unwrap().bundle = "linked.hbc".to_owned();
            assert_eq!(code(&linked, &host99), "rn-bundle-outside-app");
        }

        let mut component = base.clone();
        component.react_native.as_mut().unwrap().component = "Marathon Photos".to_owned();
        assert_eq!(code(&component, &host99), "rn-invalid-identity");
        let mut name = base.clone();
        name.name = " Photos".to_owned();
        assert_eq!(code(&name, &host99), "rn-invalid-identity");
        let mut id = base;
        id.id = "photos_rn".to_owned();
        assert_eq!(code(&id, &host99), "rn-invalid-identity");
    }

    #[test]
    fn needs_a_described_host() {
        let root = tempfile::tempdir().unwrap();
        let program = root.path().join("rnqnx-host");
        assert_eq!(Host::at(&program).unwrap_err().code(), "rn-host-missing");
        fs::write(&program, "host").unwrap();
        assert_eq!(
            Host::at(&program).unwrap_err().code(),
            "rn-host-undescribed"
        );
        fs::write(
            root.path().join("rnqnx-runtime.json"),
            r#"{"schema":"rnqnx-runtime/v2","hermesBytecodeVersion":99}"#,
        )
        .unwrap();
        assert_eq!(
            Host::at(&program).unwrap_err().code(),
            "rn-host-undescribed"
        );
    }
}
