//! Watches Pictures and DCIM, the folders inside them included, and the
//! home folder for a DCIM made later. inotify is not recursive, so every
//! folder gets its own watch, and a folder created or moved in gets one as
//! it appears.

use std::collections::HashMap;
use std::ffi::OsStr;
use std::io;
use std::path::{Path, PathBuf};

use async_channel::Sender;
use inotify::{EventMask, Inotify, WatchDescriptor, WatchMask};

/// What changes a library folder.
const TREE: WatchMask = WatchMask::CREATE
    .union(WatchMask::DELETE)
    .union(WatchMask::MOVED_FROM)
    .union(WatchMask::MOVED_TO)
    .union(WatchMask::CLOSE_WRITE);

/// What makes a DCIM folder appear in the home folder.
const HOME: WatchMask = WatchMask::CREATE.union(WatchMask::MOVED_TO);

/// The watches and the folder each one points at.
struct Watched {
    inotify: Inotify,
    trees: HashMap<WatchDescriptor, PathBuf>,
    home: Option<(WatchDescriptor, PathBuf)>,
}

impl Watched {
    /// Watches `dir` and every folder under it. A folder that vanishes
    /// while being walked is skipped; its parent's event already asks for
    /// a scan.
    fn add_tree(&mut self, dir: &Path) {
        for entry in walkdir::WalkDir::new(dir).into_iter().flatten() {
            if entry.file_type().is_dir() {
                if let Ok(wd) = self.inotify.watches().add(entry.path(), TREE) {
                    self.trees.insert(wd, entry.into_path());
                }
            }
        }
    }

    /// Whether an event can change the library: anything in a watched
    /// folder, and DCIM arriving in the home folder.
    fn matters(&self, wd: &WatchDescriptor, name: Option<&OsStr>) -> bool {
        self.trees.contains_key(wd) || self.is_new_dcim(wd, name)
    }

    fn is_new_dcim(&self, wd: &WatchDescriptor, name: Option<&OsStr>) -> bool {
        self.home
            .as_ref()
            .is_some_and(|(home, _)| home == wd && name == Some(OsStr::new("DCIM")))
    }

    /// Follows a folder event: a folder made in a watched one, or DCIM
    /// made in the home folder, is watched from now on, with what is
    /// already inside it.
    fn follow(&mut self, wd: &WatchDescriptor, mask: EventMask, name: Option<&OsStr>) {
        if mask.contains(EventMask::IGNORED) {
            self.trees.remove(wd);
            return;
        }
        let new_folder = mask.contains(EventMask::ISDIR)
            && mask.intersects(EventMask::CREATE | EventMask::MOVED_TO);
        let Some(name) = name.filter(|_| new_folder) else {
            return;
        };
        let parent = if self.is_new_dcim(wd, Some(name)) {
            self.home.as_ref().map(|(_, home)| home)
        } else {
            self.trees.get(wd)
        };
        if let Some(dir) = parent.map(|p| p.join(name)) {
            self.add_tree(&dir);
        }
    }
}

/// Watches `roots` (those that exist) with their folders, and `home` for
/// a DCIM made later. The watches are in place when this returns.
pub fn watch(roots: Vec<PathBuf>, home: Option<&Path>) -> io::Result<Watcher> {
    let mut watched = Watched {
        inotify: Inotify::init()?,
        trees: HashMap::new(),
        home: None,
    };
    if let Some(home) = home {
        let wd = watched.inotify.watches().add(home, HOME)?;
        watched.home = Some((wd, home.to_owned()));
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

    /// Whether a change arrives within `wait`; drains what is queued.
    fn changed(rx: &async_channel::Receiver<()>, wait: Duration) -> bool {
        let seen = async_io::block_on(future::or(async { rx.recv().await.is_ok() }, async {
            Timer::after(wait).await;
            false
        }));
        while rx.try_recv().is_ok() {}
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
    }
}
