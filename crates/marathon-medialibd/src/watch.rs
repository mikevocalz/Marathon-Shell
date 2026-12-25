//! Watches Pictures and DCIM, the folders inside them included, and the
//! home folder for a root made (again) later. inotify is not recursive, so
//! every folder gets its own watch, a folder created or moved in gets one
//! as it appears, and a folder moved out loses its watches.

use std::collections::HashMap;
use std::ffi::{OsStr, OsString};
use std::io;
use std::path::{Path, PathBuf};

use async_channel::Sender;
use inotify::{EventMask, Inotify, WatchDescriptor, WatchMask};
use marathon_rt::log;

/// What changes a library folder.
const TREE: WatchMask = WatchMask::CREATE
    .union(WatchMask::DELETE)
    .union(WatchMask::MOVED_FROM)
    .union(WatchMask::MOVED_TO)
    .union(WatchMask::CLOSE_WRITE);

/// What makes a root appear in the home folder.
const HOME: WatchMask = WatchMask::CREATE.union(WatchMask::MOVED_TO);

/// The home folder's watch, and the names of the roots directly in it.
struct Home {
    wd: WatchDescriptor,
    path: PathBuf,
    roots: Vec<OsString>,
}

/// The watches and the folder each one points at.
struct Watched {
    inotify: Inotify,
    trees: HashMap<WatchDescriptor, PathBuf>,
    home: Option<Home>,
}

impl Watched {
    /// Watches `dir` and every folder under it, without following
    /// symbolic links. A folder that vanishes while being walked is
    /// skipped; its parent's event already asks for a scan.
    fn add_tree(&mut self, dir: &Path) {
        for entry in walkdir::WalkDir::new(dir).into_iter().flatten() {
            if !entry.file_type().is_dir() {
                continue;
            }
            match self
                .inotify
                .watches()
                .add(entry.path(), TREE | WatchMask::DONT_FOLLOW)
            {
                Ok(wd) => {
                    self.trees.insert(wd, entry.into_path());
                }
                Err(e) if e.kind() == io::ErrorKind::NotFound => {}
                Err(e) => log::warn(
                    "MediaLibrary",
                    format_args!("cannot watch {}: {e}", entry.path().display()),
                ),
            }
        }
    }

    /// Stops watching `dir` and every folder under it.
    fn remove_tree(&mut self, dir: &Path) {
        let gone: Vec<WatchDescriptor> = self
            .trees
            .iter()
            .filter(|(_, path)| path.starts_with(dir))
            .map(|(wd, _)| wd.clone())
            .collect();
        for wd in gone {
            self.trees.remove(&wd);
            // A watch on a folder deleted meanwhile is already gone.
            self.inotify.watches().remove(wd).ok();
        }
    }

    /// Whether an event can change the library: anything in a watched
    /// folder, and a root arriving in the home folder.
    fn matters(&self, wd: &WatchDescriptor, name: Option<&OsStr>) -> bool {
        self.trees.contains_key(wd) || self.root_in_home(wd, name).is_some()
    }

    /// The root `name` names, if the event is in the home folder.
    fn root_in_home(&self, wd: &WatchDescriptor, name: Option<&OsStr>) -> Option<PathBuf> {
        let home = self.home.as_ref().filter(|h| &h.wd == wd)?;
        let name = name.filter(|n| home.roots.iter().any(|r| r == n))?;
        Some(home.path.join(name))
    }

    /// Follows a folder event: a folder made or moved into a watched one,
    /// or a root made in the home folder, is watched from now on with what
    /// is already inside it; a folder moved out stops being watched.
    fn follow(&mut self, wd: &WatchDescriptor, mask: EventMask, name: Option<&OsStr>) {
        if mask.contains(EventMask::IGNORED) {
            self.trees.remove(wd);
            return;
        }
        if !mask.contains(EventMask::ISDIR) {
            return;
        }
        let Some(name) = name else { return };
        if mask.contains(EventMask::MOVED_FROM) {
            if let Some(dir) = self.trees.get(wd).map(|p| p.join(name)) {
                self.remove_tree(&dir);
            }
        } else if mask.intersects(EventMask::CREATE | EventMask::MOVED_TO) {
            let dir = self
                .root_in_home(wd, Some(name))
                .or_else(|| self.trees.get(wd).map(|p| p.join(name)));
            if let Some(dir) = dir {
                self.add_tree(&dir);
            }
        }
    }
}

/// Watches `roots` (those that exist) with their folders, and `home` for
/// a root in it made later or again. The watches are in place when this
/// returns.
pub fn watch(roots: Vec<PathBuf>, home: Option<&Path>) -> io::Result<Watcher> {
    let mut watched = Watched {
        inotify: Inotify::init()?,
        trees: HashMap::new(),
        home: None,
    };
    if let Some(home) = home {
        let wd = watched.inotify.watches().add(home, HOME)?;
        let roots = roots
            .iter()
            .filter(|r| r.parent() == Some(home))
            .filter_map(|r| r.file_name().map(OsStr::to_owned))
            .collect();
        watched.home = Some(Home {
            wd,
            path: home.to_owned(),
            roots,
        });
    }
    for root in &roots {
        watched.add_tree(root);
    }
    Ok(Watcher { watched, roots })
}

/// Watches set by `watch()`.
pub struct Watcher {
    watched: Watched,
    roots: Vec<PathBuf>,
}

impl Watcher {
    /// Sends on `changed` after each batch of events that can change the
    /// library. Blocks; returns only when reading inotify fails.
    pub fn run(mut self, changed: &Sender<()>) -> io::Result<()> {
        let mut buffer = [0; 4096];
        loop {
            let events: Vec<_> = self
                .watched
                .inotify
                .read_events_blocking(&mut buffer)?
                .map(|e| (e.wd, e.mask, e.name.map(OsStr::to_owned)))
                .collect();
            let mut wake = false;
            for (wd, mask, name) in events {
                if mask.contains(EventMask::Q_OVERFLOW) {
                    // Events were lost: watch any folder made meanwhile, and scan.
                    for root in &self.roots {
                        self.watched.add_tree(root);
                    }
                    wake = true;
                    continue;
                }
                wake |= self.watched.matters(&wd, name.as_deref());
                self.watched.follow(&wd, mask, name.as_deref());
            }
            if wake {
                changed.try_send(()).ok();
            }
        }
    }
}

#[cfg(test)]
#[allow(clippy::unwrap_used, reason = "tests")]
mod tests {
    use std::fs;
    use std::time::Duration;

    use async_io::Timer;
    use futures_lite::future;

    use super::*;

    /// Whether a change arrives within `wait`.
    fn arrives(rx: &async_channel::Receiver<()>, wait: Duration) -> bool {
        async_io::block_on(future::or(async { rx.recv().await.is_ok() }, async {
            Timer::after(wait).await;
            false
        }))
    }

    /// Whether a change arrives within `wait`; then waits for 300 ms
    /// without one, so a write's later events do not count for the next
    /// check.
    fn changed(rx: &async_channel::Receiver<()>, wait: Duration) -> bool {
        let seen = arrives(rx, wait);
        while arrives(rx, Duration::from_millis(300)) {}
        seen
    }

    #[test]
    fn album_folders_new_folders_and_dcim_are_watched() {
        let home = tempfile::tempdir().unwrap();
        let pictures = home.path().join("Pictures");
        fs::create_dir_all(pictures.join("Trip")).unwrap();
        let roots = vec![pictures.clone(), home.path().join("DCIM")];
        let (tx, rx) = async_channel::bounded(1);
        let watcher = watch(roots, Some(home.path())).unwrap();
        std::thread::spawn(move || watcher.run(&tx));
        let wait = Duration::from_secs(5);

        fs::write(pictures.join("Trip/a.jpg"), "x").unwrap();
        assert!(changed(&rx, wait), "a file in an album folder");

        fs::create_dir(pictures.join("Party")).unwrap();
        assert!(changed(&rx, wait), "a new album folder");
        fs::write(pictures.join("Party/b.jpg"), "x").unwrap();
        assert!(changed(&rx, wait), "a file in the new album folder");

        fs::write(home.path().join("notes.txt"), "x").unwrap();
        assert!(
            !changed(&rx, Duration::from_millis(500)),
            "a file in the home folder"
        );

        fs::create_dir(home.path().join("DCIM")).unwrap();
        assert!(changed(&rx, wait), "DCIM made in the home folder");
        fs::create_dir(home.path().join("DCIM/Camera")).unwrap();
        assert!(changed(&rx, wait), "a folder in DCIM");
        fs::write(home.path().join("DCIM/Camera/c.jpg"), "x").unwrap();
        assert!(changed(&rx, wait), "a file in a DCIM folder");

        // A folder moved out of the library is no longer watched.
        fs::rename(pictures.join("Party"), home.path().join("Party")).unwrap();
        assert!(changed(&rx, wait), "an album folder moved out");
        fs::write(home.path().join("Party/d.jpg"), "x").unwrap();
        assert!(
            !changed(&rx, Duration::from_millis(500)),
            "a file in a folder moved out of Pictures"
        );

        // Pictures deleted and made again is watched again.
        fs::remove_dir_all(&pictures).unwrap();
        assert!(changed(&rx, wait), "Pictures deleted");
        fs::create_dir(&pictures).unwrap();
        assert!(changed(&rx, wait), "Pictures made again");
        fs::write(pictures.join("e.jpg"), "x").unwrap();
        assert!(changed(&rx, wait), "a file in the new Pictures");
    }
}
