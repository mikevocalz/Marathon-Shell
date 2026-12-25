//! Launching: an app comes forward if it runs, else it starts, from a warm
//! spare where it can; its process and its windows are matched to it as
//! they come.

use std::collections::HashMap;
use std::fs;
use std::path::Path;
use std::pin::Pin;
use std::time::{Duration, Instant};

use cxx_qt::{CxxQtType, Threading};
use cxx_qt_lib::{QString, QStringList, QVariant};

use super::{dbus, later, pool, q, Launch, Map, Tasks, TasksRust};
use crate::apps::{self, App};
use crate::{app_ids, desktop, io, log, sandbox};

/// A launcher process (`deckard-launch app launch`) is not the app: its window
/// may come this long after it exits.
const EXITED_LAUNCH_GRACE: Duration = Duration::from_secs(30);
/// An app with no process of its own keeps its card this long after its
/// last window, for a replacement.
const WINDOW_GRACE: Duration = Duration::from_secs(1);
const EXPECT_WINDOW: Duration = Duration::from_secs(10);
/// Android can replace its first toplevel while the cold session finishes booting.
const ANDROID_HANDOFF_GRACE: Duration = Duration::from_secs(45);
/// A second tap within this of the first starts no second copy.
const LAUNCH_HOLD: Duration = Duration::from_secs(10);

/// A Flatpak left on its toolkit's own colours: no generated gtk.css or KDE
/// palette, no KDE platform theme, libadwaita's own accent. The portal still
/// gives it the light or dark scheme.
const UNTHEMED_FLATPAK: &str = "flatpak run --nofilesystem=xdg-config/gtk-4.0 \
    --nofilesystem=xdg-config/kdeglobals --nofilesystem=xdg-data/color-schemes \
    --unset-env=QT_QPA_PLATFORMTHEME --env=ADW_DEBUG_ACCENT_COLOR=blue ";

/// Consume only the attempt that failed. A retry can use the same command,
/// and a running replacement keeps its launch and window state.
/// The host command for `app_id` when its manifest has a `reactNative` entry,
/// `None` for a QML app, or why the host cannot run it.
fn react_native_launch(
    app_id: &str,
) -> Result<Option<marathon_apps::react_native::Launch>, marathon_apps::react_native::LaunchError> {
    use marathon_apps::react_native::{plan, Host};
    let Some(manifest) = apps::manifest(app_id).filter(marathon_apps::apps::App::is_react_native)
    else {
        return Ok(None);
    };
    plan(&manifest, &Host::installed()?).map(Some)
}

/// The QML runner's or the React Native host's command for `runner`, with a
/// pending route in the environment. Only the QML runner takes `--route`.
fn runner_command(
    runner: &sandbox::Runner,
    react_native: Option<&marathon_apps::react_native::Launch>,
    policy: &sandbox::LaunchPolicy,
    route: Option<(String, String)>,
    env: &mut Map,
) -> sandbox::RunnerCommand {
    let mut command = react_native.map_or_else(
        || sandbox::command(runner, &pool::runner_path(), policy),
        |launch| sandbox::react_native_command(runner, launch, policy),
    );
    if let Some((route, params)) = route {
        if react_native.is_none() {
            command
                .arguments
                .extend(["--route".to_owned(), route.clone()]);
        }
        env.insert(q("MARATHON_APP_ROUTE"), QVariant::from(&q(&route)));
        if !params.is_empty() {
            env.insert(q("MARATHON_APP_ROUTE_PARAMS"), QVariant::from(&q(&params)));
        }
    }
    command
}

fn take_failed_launch(state: &mut TasksRust, request_id: &str) -> Option<(Launch, bool)> {
    let launch = state.pending_launches.remove(request_id)?;
    let current = !state
        .pending_launches
        .values()
        .chain(state.active_by_pid.values())
        .any(|other| other.app_id == launch.app_id)
        && !state.exited_launches.contains_key(&launch.app_id)
        && state.windows.get(&launch.app_id).is_none_or(Vec::is_empty)
        && !state
            .tasks
            .iter()
            .any(|task| task.app_id == launch.app_id && task.surface_id >= 0);
    if current {
        state.launching.remove(&launch.app_id);
        state.background_launches.remove(&launch.app_id);
        state.expected_windows.remove(&launch.app_id);
        state.android_handoffs.remove(&launch.app_id);
    }
    Some((launch, current))
}

/// Remove only this registration: a newer PID keeps the app's lifecycle,
/// and a reused PID keeps its new app's gate identity.
fn forget_pid_registration(state: &mut TasksRust, app_id: &str, pid: i64) -> (bool, bool) {
    let current = state.app_to_pid.get(app_id) == Some(&pid);
    let reverse = state.pid_to_app.get(&pid).is_some_and(|id| id == app_id);
    if current {
        state.app_to_pid.remove(app_id);
    }
    if reverse {
        state.pid_to_app.remove(&pid);
        crate::gate::forget_pid(pid);
    }
    (current, reverse)
}

/// Android desktop files are rewritten during a session cutover. The
/// catalogue may still hold the old launcher until Shell restarts.
fn android_exec(app: &App) -> String {
    desktop_entry(&app.id)
        .map(|entry| entry.exec)
        .filter(|command| !command.is_empty())
        .unwrap_or_else(|| app.exec.clone())
}

pub(super) fn is_android_app_id(app_id: &str) -> bool {
    app_ids::android_package(app_id).is_some_and(|package| package.contains('.'))
}

fn is_foreground_flatpak_run(command: &str) -> bool {
    let words: Vec<&str> = command.split_ascii_whitespace().collect();
    let Some(flatpak) = words.iter().position(|program| {
        Path::new(program)
            .file_name()
            .is_some_and(|name| name == "flatpak")
    }) else {
        return false;
    };
    words.get(flatpak + 1) == Some(&"run") && !words[flatpak + 2..].contains(&"--background")
}

fn process_is_live(pid: i64) -> bool {
    fs::read_to_string(format!("/proc/{pid}/stat"))
        .ok()
        .and_then(|stat| stat.rsplit_once(')').map(|(_, rest)| rest.to_owned()))
        .and_then(|rest| rest.split_whitespace().next().map(str::to_owned))
        .is_some_and(|state| state != "Z")
}

fn discard_app_windows(
    windows: &mut HashMap<String, Vec<i32>>,
    clients: &mut HashMap<i32, i64>,
    app_id: &str,
) {
    if let Some(old_windows) = windows.remove(app_id) {
        clients.retain(|surface, _| !old_windows.contains(surface));
    }
}

#[derive(Default)]
pub(super) struct ForegroundLaunches {
    next: u64,
    current: u64,
}

#[derive(Clone, Copy)]
pub(super) struct AndroidHandoff {
    deadline: Instant,
    foreground_generation: u64,
}

impl AndroidHandoff {
    fn active(self, now: Instant, launches: &ForegroundLaunches) -> bool {
        now < self.deadline && launches.owns_foreground(self.foreground_generation)
    }
}

impl ForegroundLaunches {
    fn begin(&mut self) -> u64 {
        self.next = self.next.wrapping_add(1).max(1);
        self.current = self.next;
        self.current
    }

    fn owns_foreground(&self, generation: u64) -> bool {
        generation != 0 && generation == self.current
    }
}

/// Its process tree reaches `ancestor`.
pub(super) fn descends_from(pid: i64, ancestor: i64) -> bool {
    let mut cursor = pid;
    for _ in 0..64 {
        if cursor == ancestor {
            return true;
        }
        let Ok(stat) = fs::read_to_string(format!("/proc/{cursor}/stat")) else {
            return false;
        };
        let Some(parent) = stat
            .rsplit_once(')')
            .and_then(|(_, rest)| rest.split_whitespace().nth(1))
            .and_then(|p| p.parse::<i64>().ok())
        else {
            return false;
        };
        if parent <= 1 {
            return false;
        }
        cursor = parent;
    }
    false
}

/// An entry kept off the grid (Waydroid's stock Android apps) still
/// launches by its id.
fn desktop_entry(app_id: &str) -> Option<App> {
    let dirs =
        std::env::var("XDG_DATA_DIRS").unwrap_or_else(|_| "/usr/local/share:/usr/share".to_owned());
    let found = std::iter::once(marathon_rt::dirs::data())
        .chain(dirs.split(':').map(std::path::PathBuf::from))
        .map(|d| d.join("applications").join(format!("{app_id}.desktop")))
        .find(|p| p.is_file())?;
    let map = desktop::parse(&QString::from(&*found.to_string_lossy()));
    let text = |k: &str| {
        map.get(&q(k))
            .and_then(|v| v.value::<QString>())
            .map_or_default(|s| s.to_string())
    };
    Some(App {
        id: text("id"),
        name: text("name"),
        icon: text("icon"),
        kind: text("type"),
        exec: text("exec"),
        ..App::default()
    })
}

/// The app's Keel Actions manifest, so its runner owns
/// `org.marathonos.<appId>`.
pub(super) fn serves_keel_actions(app_id: &str) -> bool {
    if app_id.is_empty() {
        return false;
    }
    let dirs =
        std::env::var("XDG_DATA_DIRS").unwrap_or_else(|_| "/usr/local/share:/usr/share".to_owned());
    let file = format!("keel/actions/org.marathonos.{app_id}.json");
    std::iter::once(marathon_rt::dirs::data())
        .chain(dirs.split(':').map(std::path::PathBuf::from))
        .any(|d| d.join(&file).is_file())
}

impl Tasks {
    fn track_launch(mut self: Pin<&mut Self>, launch: Launch) -> QString {
        let request_id = super::launch_uuid();
        self.as_mut()
            .rust_mut()
            .pending_launches
            .insert(request_id.clone(), launch);
        q(&request_id)
    }

    /// Makes this app the only in-flight launch allowed to claim foreground.
    fn claim_foreground(mut self: Pin<&mut Self>, app_id: &str) -> u64 {
        let mut rust = self.as_mut().rust_mut();
        let generation = rust.foreground_launches.begin();
        for launch in rust.pending_launches.values_mut() {
            if launch.app_id == app_id {
                launch.foreground_generation = generation;
            }
        }
        for launch in rust.active_by_pid.values_mut() {
            if launch.app_id == app_id {
                launch.foreground_generation = generation;
            }
        }
        for launch in rust.exited_launches.values_mut() {
            if launch.app_id == app_id {
                launch.foreground_generation = generation;
            }
        }
        generation
    }

    /// What it knows of the app: the grid's entry, its card, its desktop entry.
    fn resolve(&self, app_id: &str) -> Option<App> {
        if app_id.is_empty() {
            return None;
        }
        if let Some(app) = apps::get(app_id) {
            return Some(app);
        }
        if let Some(task) = self.task(app_id) {
            let name = if task.title.is_empty() {
                app_id.to_owned()
            } else {
                task.title.clone()
            };
            let kind = if task.kind.is_empty() {
                "native".to_owned()
            } else {
                task.kind.clone()
            };
            return Some(App {
                id: app_id.to_owned(),
                name,
                icon: task.icon.clone(),
                kind,
                ..App::default()
            });
        }
        desktop_entry(app_id)
    }

    pub(crate) fn can_launch(&self, app_id: &QString) -> bool {
        self.resolve(&app_id.to_string()).is_some()
    }

    pub(super) fn is_app_launching(&self, app_id: &QString) -> bool {
        let id = app_id.to_string();
        self.launching.contains(&id)
            || self
                .android_handoffs
                .get(&id)
                .is_some_and(|handoff| handoff.active(Instant::now(), &self.foreground_launches))
    }

    pub(super) fn pid_for(&self, app_id: &str) -> i64 {
        self.app_to_pid.get(app_id).copied().unwrap_or(-1)
    }

    fn has_app_launch(&self, app_id: &str) -> bool {
        self.pending_launches
            .values()
            .chain(self.active_by_pid.values())
            .any(|launch| launch.app_id == app_id)
    }

    pub(super) fn pid_for_app_id(&self, app_id: &QString) -> i64 {
        self.pid_for(&app_id.to_string())
    }

    pub(super) fn app_for_pid(&self, pid: i64) -> String {
        self.pid_to_app.get(&pid).cloned().unwrap_or_default()
    }

    pub(super) fn app_id_for_pid(&self, pid: i64) -> QString {
        q(&self.app_for_pid(pid))
    }

    fn host_pid(&self, app_id: &str) -> i64 {
        self.active_by_pid
            .iter()
            .find(|(_, l)| l.app_id == app_id && desktop::is_keel_hosted(&q(&l.command)))
            .map_or(-1, |(pid, _)| *pid)
    }

    pub(super) fn is_keel_host(&self, app_id: &str) -> bool {
        self.host_pid(app_id) > 0
    }

    pub(super) fn is_keel_host_app(&self, app_id: &QString) -> bool {
        self.is_keel_host(&app_id.to_string())
    }

    /// The process to SIGTERM to stop the app: a hosted app's host, which
    /// turns SIGTERM into `CloseRequested`.
    pub(super) fn termination_pid(&self, app_id: &str) -> i64 {
        let host = self.host_pid(app_id);
        if host > 0 {
            host
        } else {
            self.pid_for(app_id)
        }
    }

    pub(super) fn is_marathon_app(app_id: &str) -> bool {
        apps::get(app_id).is_some_and(|a| a.kind == "marathon")
    }

    #[allow(clippy::unused_self, reason = "a QML invokable")]
    pub(super) fn set_cover_visible(&self, app_id: &QString, visible: bool) {
        if !app_id.is_empty() {
            dbus::runner(&app_id.to_string(), "SetCoverStatus", (i32::from(visible),));
        }
    }

    /// A hosted Keel app learns from this whether it is in front; a
    /// runner takes it from its window.
    pub(super) fn set_app_active(&self, app_id: &str, active: bool) {
        if self.is_keel_host(app_id) {
            dbus::runner(app_id, "SetActive", (active,));
        }
    }

    pub(super) fn register_pid(mut self: Pin<&mut Self>, pid: i64, app_id: &str) {
        if pid <= 0 || app_id.is_empty() {
            return;
        }
        let mut rust = self.as_mut().rust_mut();
        rust.pid_to_app.insert(pid, app_id.to_owned());
        rust.app_to_pid.insert(app_id.to_owned(), pid);
        crate::gate::remember_pid(pid, app_id);
        self.as_mut().pid_registered(pid, &q(app_id));
        self.pid_seen(pid, app_id);
    }

    pub(crate) fn launch_app(self: Pin<&mut Self>, app_id: &QString) -> bool {
        let id = app_id.to_string();
        if !is_android_app_id(&id) {
            return self.launch(&id);
        }
        if !self.can_launch(app_id) {
            return false;
        }
        let qt = self.qt_thread();
        io::spawn(async move {
            let session_gone = dbus::android_session_owned().await == Some(false);
            qt.queue(move |mut obj| {
                if session_gone {
                    obj.as_mut().invalidate_android_session(&id);
                }
                obj.launch(&id);
            })
            .ok();
        });
        true
    }

    pub(crate) fn launch_app_with_route(
        mut self: Pin<&mut Self>,
        app_id: &QString,
        route: &QString,
        params_json: &QString,
    ) -> bool {
        let caller = self.foreground_app_id.to_string();
        if !caller.is_empty() && caller != app_id.to_string() {
            self.as_mut()
                .rust_mut()
                .callers
                .insert(app_id.to_string(), caller);
        }
        self.as_mut().rust_mut().pending_route = Some((route.to_string(), params_json.to_string()));
        let ok = self.as_mut().launch(&app_id.to_string());
        if !ok {
            self.as_mut().rust_mut().pending_route = None;
        }
        ok
    }

    fn take_route(mut self: Pin<&mut Self>) -> Option<(String, String)> {
        self.as_mut()
            .rust_mut()
            .pending_route
            .take()
            .filter(|(r, _)| !r.is_empty())
    }

    pub(super) fn start_app_in_background(mut self: Pin<&mut Self>, app_id: &QString) -> bool {
        let id = app_id.to_string();
        if id.is_empty() {
            return false;
        }
        let pid = self.pid_for(&id);
        if pid > 0 && !process_is_live(pid) {
            self.as_mut().forget_registered_pid(&id, pid);
        }
        if self.pid_for(&id) > 0 || self.launching.contains(&id) || self.task(&id).is_some() {
            self.wake(&id);
            return true;
        }
        let mut rust = self.as_mut().rust_mut();
        rust.background_launches.insert(id.clone());
        rust.starting_in_background = true;
        let ok = self.as_mut().launch(&id);
        let mut rust = self.as_mut().rust_mut();
        rust.starting_in_background = false;
        if !ok {
            rust.background_launches.remove(&id);
        }
        ok
    }

    fn show(self: Pin<&mut Self>, app: &App, kind: &str, surface_id: i32) {
        self.show_requested(
            &q(&app.id),
            &q(&app.name),
            &q(&app.icon),
            &q(kind),
            surface_id,
        );
    }

    fn open(self: Pin<&mut Self>, app: &App, restore: bool) {
        self.open_app_requested(&q(&app.id), &q(&app.name), &q(&app.icon), restore);
    }

    fn launched(mut self: Pin<&mut Self>, app: &App) {
        let id = q(&app.id);
        crate::permissions::with(move |p| p.request_declared_permissions(&id));
        if let Some((route, params)) = self.as_mut().take_route() {
            self.as_mut()
                .route_for_running_app(&q(&app.id), &q(&route), &q(&params));
            dbus::deep_link(&app.id, &route, &params);
        }
        self.app_launch_completed(&q(&app.id), &q(&app.name));
    }

    /// The session bus name is gone, but its Wayland disconnect can still be
    /// queued behind a new launch request. Do not restore that session's card.
    pub(super) fn invalidate_android_session(mut self: Pin<&mut Self>, app_id: &str) {
        {
            let mut rust = self.as_mut().rust_mut();
            let state = &mut *rust;
            discard_app_windows(&mut state.windows, &mut state.window_clients, app_id);
        }
        if self.task(app_id).is_some_and(|task| task.surface_id >= 0) {
            self.as_mut().update_task_window(app_id, -1);
        }
        let mut rust = self.as_mut().rust_mut();
        rust.android_handoffs.remove(app_id);
        rust.launching.remove(app_id);
        rust.expected_windows.remove(app_id);
        rust.pending_launches
            .retain(|_, launch| launch.app_id != app_id);
        rust.exited_launches.remove(app_id);
        rust.active_by_pid
            .retain(|_, launch| launch.app_id != app_id);
        let pid = self.pid_for(app_id);
        if pid > 0 {
            self.as_mut().forget_registered_pid(app_id, pid);
        }
    }

    pub(crate) fn launch(mut self: Pin<&mut Self>, app_id: &str) -> bool {
        let Some(mut app) = self.resolve(app_id) else {
            log::warn("tasks", format_args!("no app {app_id} to launch"));
            self.as_mut()
                .app_launch_failed(&q(app_id), &q(app_id), &q("Invalid app object"));
            return false;
        };
        if app.kind.is_empty() {
            "marathon".clone_into(&mut app.kind);
        }
        let held = self.task(&app.id).filter(|t| t.surface_id >= 0).cloned();
        // Still starting in the background: show it as it maps.
        if !self.starting_in_background
            && held.is_none()
            && self.as_mut().rust_mut().background_launches.remove(&app.id)
        {
            self.as_mut().claim_foreground(&app.id);
            self.as_mut().open(&app, false);
            let kind = app.kind.clone();
            self.as_mut().show(&app, &kind, -1);
            self.launched(&app);
            return true;
        }
        if self.launching.contains(&app.id) && held.is_none() {
            log::warn("tasks", format_args!("{} is already launching", app.id));
            return false;
        }
        let foreground_generation = if self.starting_in_background {
            0
        } else {
            self.as_mut().claim_foreground(&app.id)
        };
        // Running with a window: forward, not a second copy.
        if let Some(task) = held {
            self.as_mut().open(&app, true);
            self.as_mut().show(&app, &task.kind, task.surface_id);
            self.as_mut().rust_mut().launching.remove(&app.id);
            // An Android card can outlive its app (force-stopped under
            // another app's prompt); only Android knows whether to front
            // the task or start the app, and its window takes the card.
            if is_android_app_id(&app.id) {
                let exec = android_exec(&app);
                if !exec.is_empty() {
                    self.as_mut()
                        .spawn_requested(&QString::default(), &q(&exec), &Map::default());
                }
            }
            self.launched(&app);
            return true;
        }
        self.as_mut().rust_mut().launching.insert(app.id.clone());
        self.as_mut().app_launch_started(&q(&app.id), &q(&app.name));
        let native = app.kind == "native" || app.kind == "flatpak";
        // Running without a window: a second instance would only hand off
        // to it, so the running one is asked for a window.
        if native && app.id.contains('.') {
            let registered_pid = self.pid_for(&app.id);
            if process_is_live(registered_pid) {
                self.activate_running(app, foreground_generation);
                return true;
            }
            if registered_pid > 0 {
                self.as_mut().forget_registered_pid(&app.id, registered_pid);
            }
        }
        if native {
            return self.launch_native(&app, foreground_generation);
        }
        // A runner that never showed its window keeps the app's bus name,
        // which the next one could not take.
        if let Ok(stuck) = i32::try_from(self.pid_for(&app.id)) {
            if stuck > 0 {
                log::warn(
                    "tasks",
                    format_args!("{} runner {stuck} never showed a window: replaced", app.id),
                );
                // SAFETY: `stuck` is a validated positive process ID, so this
                // targets that process rather than a process group.
                if unsafe { libc::kill(stuck, libc::SIGKILL) } != 0 {
                    log::warn(
                        "tasks",
                        format_args!(
                            "cannot kill stale {} runner {stuck}: {}",
                            app.id,
                            std::io::Error::last_os_error()
                        ),
                    );
                }
            }
        }
        self.launch_marathon(&app, foreground_generation)
    }

    fn launch_native(mut self: Pin<&mut Self>, app: &App, foreground_generation: u64) -> bool {
        if !self.background_launches.contains(&app.id) {
            self.as_mut().open(app, false);
            self.as_mut().show(app, "native", -1);
        }
        let exec = if is_android_app_id(&app.id) {
            android_exec(app)
        } else if app.kind == "flatpak" && !crate::settings::themed(&app.id) {
            app.exec.replacen("flatpak run ", UNTHEMED_FLATPAK, 1)
        } else {
            app.exec.clone()
        };
        if !exec.is_empty() {
            let launch = Launch {
                app_id: app.id.clone(),
                name: app.name.clone(),
                icon: app.icon.clone(),
                kind: "native".to_owned(),
                command: exec.clone(),
                foreground_generation,
                ..Launch::default()
            };
            let request_id = self.as_mut().track_launch(launch);
            if exec.starts_with(app_ids::LAUNCHER) {
                self.as_mut().wake(&app.id);
                self.as_mut().while_android_starts();
            }
            self.as_mut()
                .spawn_requested(&request_id, &q(&exec), &Map::default());
        }
        let id = app.id.clone();
        later(self.qt_thread(), LAUNCH_HOLD, move |mut obj| {
            obj.as_mut().rust_mut().launching.remove(&id);
        });
        self.launched(app);
        true
    }

    /// `deckard-launch` starts the session and waits for Android itself;
    /// until Android runs, the launch watchdog is held off.
    fn while_android_starts(mut self: Pin<&mut Self>) {
        if self.android_starting {
            return;
        }
        self.as_mut().rust_mut().android_starting = true;
        self.as_mut().android_starting_changed();
        let qt = self.qt_thread();
        io::spawn(async move {
            dbus::wait_for_android().await;
            qt.queue(|mut obj| {
                obj.as_mut().rust_mut().android_starting = false;
                obj.as_mut().android_starting_changed();
            })
            .ok();
        });
    }

    /// `org.freedesktop.Application.Activate` on the desktop id; anything
    /// that does not answer it starts as before.
    fn activate_running(mut self: Pin<&mut Self>, app: App, foreground_generation: u64) {
        self.as_mut().wake(&app.id);
        let qt = self.qt_thread();
        io::spawn(async move {
            let activated = dbus::activate(&app.id).await;
            qt.queue(move |mut obj| {
                if !obj
                    .foreground_launches
                    .owns_foreground(foreground_generation)
                {
                    obj.as_mut().rust_mut().launching.remove(&app.id);
                    return;
                }
                if !activated {
                    obj.launch_native(&app, foreground_generation);
                    return;
                }
                obj.as_mut().open(&app, false);
                obj.as_mut().show(&app, "native", -1);
                obj.as_mut().rust_mut().launching.remove(&app.id);
                obj.launched(&app);
            })
            .ok();
        });
    }

    pub(super) fn runner(
        &self,
        app_id: &str,
        permissions: &[String],
        storage_spare: bool,
    ) -> sandbox::Runner {
        let d = &self.device;
        let (app_width, app_height) = if d.viewport_width > 0 && d.viewport_height > 0 {
            (d.viewport_width, d.viewport_height)
        } else {
            (d.runner_width, d.runner_height)
        };
        sandbox::Runner {
            app_id: app_id.to_owned(),
            permissions: permissions.to_vec(),
            install_root: std::path::PathBuf::new(),
            requires_qt: Vec::new(),
            storage_spare,
            wayland_socket: String::new(),
            render_node: d.render_node.clone(),
            gpu_webgl: d.gpu_webgl,
            thumbnails: d.thumbnails.clone(),
            dpi: if d.dpi > 0.0 { d.dpi } else { 160.0 },
            user_scale: d.user_scale,
            screen_width: d.screen_width,
            screen_height: d.screen_height,
            app_width,
            app_height,
        }
    }

    /// The sandbox's own Wayland socket, from the compositor.
    pub(super) fn open_sandbox_socket(
        mut self: Pin<&mut Self>,
        app_id: &str,
        instance: &str,
    ) -> Option<String> {
        self.as_mut()
            .sandbox_socket_requested(&q(app_id), &q(instance));
        let path = Path::new(&std::env::var("XDG_RUNTIME_DIR").unwrap_or_default())
            .join("marathon-sandbox")
            .join(instance);
        path.exists().then(|| path.to_string_lossy().into_owned())
    }

    fn reject_launch(mut self: Pin<&mut Self>, app: &App, error: &str) {
        log::warn("tasks", format_args!("cannot launch {}: {error}", app.id));
        self.as_mut().rust_mut().launching.remove(&app.id);
        self.app_launch_failed(&q(&app.id), &q(&app.name), &q(error));
    }

    /// Prepare one catalogue snapshot before opening its launch placeholder.
    fn runner_for_app(
        &self,
        app: &App,
        policy: &sandbox::LaunchPolicy,
    ) -> Result<(sandbox::Runner, Map), &'static str> {
        if !policy.is_sandboxed() {
            log::warn(
                "tasks",
                format_args!(
                    "launching {} without confinement: MARATHON_DISABLE_SANDBOX=1 was explicitly set",
                    app.id
                ),
            );
        }
        let mut runner = self.runner(&app.id, &app.permissions, false);
        runner.install_root.clone_from(&app.install_root);
        if !runner.install_root.as_os_str().is_empty() {
            runner
                .install_root
                .file_name()
                .and_then(|s| s.to_str())
                .filter(|token| token.starts_with("gen-"))
                .ok_or("Legacy app requires migration and a device restart")?;
        }
        // environment() and the bwrap argument builder both use variables()
        // for the selected generation's ID/token; keep one source of truth.
        let env = sandbox::environment(&runner, policy);
        Ok((runner, env))
    }

    fn launch_marathon(mut self: Pin<&mut Self>, app: &App, foreground_generation: u64) -> bool {
        let policy = match sandbox::LaunchPolicy::from_environment() {
            Ok(policy) => policy,
            Err(error) => {
                self.as_mut().reject_launch(app, &error.to_string());
                return false;
            }
        };
        let (mut runner, mut env) = match self.runner_for_app(app, &policy) {
            Ok(prepared) => prepared,
            Err(error) => {
                self.as_mut().reject_launch(app, error);
                return false;
            }
        };
        // An app with a reactNative entry runs in the React Native QNX host
        // the OS installed, never in a QML runner or a spare.
        let react_native = match react_native_launch(&app.id) {
            Ok(launch) => launch,
            Err(error) => {
                self.as_mut().reject_launch(app, &error.to_string());
                return false;
            }
        };
        let webengine = sandbox::uses_webengine(&runner);
        let camera = sandbox::uses_camera(&runner);
        if !self.background_launches.contains(&app.id) {
            self.as_mut().open(app, false);
            self.as_mut().show(app, &app.kind, -1);
        }
        // A spare can write every app's data: it takes only Marathon's own,
        // and not WebEngine's, the camera's or a terminal's, whose
        // environment or home is per app.
        let terminal = app.permissions.iter().any(|p| p == "terminal");
        if policy.is_sandboxed()
            && react_native.is_none()
            && runner.install_root.as_os_str().is_empty()
            && !webengine
            && !camera
            && !terminal
        {
            let storage = app.permissions.iter().any(|p| p == "storage");
            let launch = Launch {
                app_id: app.id.clone(),
                name: app.name.clone(),
                icon: app.icon.clone(),
                kind: app.kind.clone(),
                command: format!("pool-adopt {}", app.id),
                foreground_generation,
                ..Launch::default()
            };
            if self.as_mut().adopt_spare(storage, launch, &env, &policy) {
                let qt = self.qt_thread();
                let id = app.id.clone();
                later(qt, LAUNCH_HOLD, move |mut obj| {
                    obj.as_mut().rust_mut().launching.remove(&id);
                });
                self.launched(app);
                return true;
            }
        }
        let mut instance = String::new();
        if policy.is_sandboxed() {
            instance = super::launch_uuid();
            if let Some(socket) = self.as_mut().open_sandbox_socket(&app.id, &instance) {
                runner.wayland_socket = socket;
            } else {
                self.as_mut()
                    .reject_launch(app, "No sandbox Wayland socket");
                return false;
            }
        }
        let route = self.as_mut().take_route();
        let command = runner_command(&runner, react_native.as_ref(), &policy, route, &mut env);
        let launch = Launch {
            app_id: app.id.clone(),
            name: app.name.clone(),
            icon: app.icon.clone(),
            kind: app.kind.clone(),
            command: command.description(),
            sandbox_instance: instance,
            pid: -1,
            foreground_generation,
        };
        let request_id = self.as_mut().track_launch(launch);
        let arguments: QStringList = command
            .arguments
            .iter()
            .map(|argument| q(argument))
            .collect();
        self.as_mut()
            .spawn_runner_requested(&request_id, &q(&command.program), &arguments, &env);
        let id = app.id.clone();
        later(self.qt_thread(), LAUNCH_HOLD, move |mut obj| {
            obj.as_mut().rust_mut().launching.remove(&id);
        });
        let id = q(&app.id);
        crate::permissions::with(move |p| p.request_declared_permissions(&id));
        self.as_mut()
            .app_launch_completed(&q(&app.id), &q(&app.name));
        true
    }

    pub(super) fn app_launched(mut self: Pin<&mut Self>, request_id: &QString, pid: i64) {
        let Some(mut launch) = self
            .as_mut()
            .rust_mut()
            .pending_launches
            .remove(&request_id.to_string())
        else {
            return;
        };
        launch.pid = pid;
        let app_id = launch.app_id.clone();
        {
            let mut rust = self.as_mut().rust_mut();
            rust.pid_to_app.insert(pid, app_id.clone());
            rust.app_to_pid.insert(app_id.clone(), pid);
            rust.active_by_pid.insert(pid, launch);
        }
        crate::gate::remember_pid(pid, &app_id);
        self.as_mut().pid_registered(pid, &q(&app_id));
    }

    pub(super) fn app_start_failed(
        mut self: Pin<&mut Self>,
        request_id: &QString,
        error: &QString,
    ) {
        let failed = take_failed_launch(&mut self.as_mut().rust_mut(), &request_id.to_string());
        let Some((launch, current)) = failed else {
            return;
        };
        log::warn(
            "tasks",
            format_args!("{} failed to start: {error}", launch.app_id),
        );
        if !launch.sandbox_instance.is_empty() {
            self.as_mut()
                .sandbox_socket_closed(&q(&launch.sandbox_instance));
        }
        if current {
            self.as_mut().finish_exit(&launch.app_id);
            self.app_launch_failed(&q(&launch.app_id), &q(&launch.name), error);
        }
    }

    pub(super) fn forget_registered_pid(mut self: Pin<&mut Self>, app_id: &str, pid: i64) -> bool {
        let (current, reverse) =
            forget_pid_registration(&mut self.as_mut().rust_mut(), app_id, pid);
        if reverse {
            self.as_mut().pid_unregistered(pid, &q(app_id));
        }
        if current {
            self.as_mut().pid_gone(app_id);
        }
        current || reverse
    }

    pub(super) fn app_closed(mut self: Pin<&mut Self>, pid: i64) {
        let Some(launch) = self.as_mut().rust_mut().active_by_pid.remove(&pid) else {
            return;
        };
        if !launch.sandbox_instance.is_empty() {
            self.as_mut()
                .sandbox_socket_closed(&q(&launch.sandbox_instance));
        }
        // The app's pid may be the sandbox's inner runner (matched by its
        // window), which died with the sandbox.
        let own_pid = self.pid_for(&launch.app_id);
        let replacement_active = self
            .active_by_pid
            .values()
            .any(|active| active.app_id == launch.app_id);
        self.as_mut().forget_registered_pid(&launch.app_id, pid);
        if !replacement_active && own_pid != pid && !process_is_live(own_pid) {
            self.as_mut().forget_registered_pid(&launch.app_id, own_pid);
        } else if !replacement_active
            && own_pid != pid
            && is_foreground_flatpak_run(&launch.command)
        {
            // The inner process can outlive `flatpak run` briefly during
            // teardown. Recheck after the window grace, but only remove the
            // exact mapping observed now: a replacement launch may already
            // have registered a different PID.
            let app_id = launch.app_id.clone();
            later(self.qt_thread(), WINDOW_GRACE, move |mut obj| {
                if !process_is_live(own_pid) || !obj.windows.contains_key(&app_id) {
                    obj.as_mut().forget_registered_pid(&app_id, own_pid);
                }
            });
        }
        // An accepted replacement owns the placeholder and lifecycle even
        // before its process reports appLaunched.
        if self.has_app_launch(&launch.app_id) {
            return;
        }
        // Exited before any window: a launcher, unless no window comes.
        if !self.windows.contains_key(&launch.app_id) && self.task(&launch.app_id).is_none() {
            let app_id = launch.app_id.clone();
            self.as_mut()
                .rust_mut()
                .exited_launches
                .insert(app_id.clone(), launch);
            later(self.qt_thread(), EXITED_LAUNCH_GRACE, move |mut obj| {
                if obj
                    .exited_launches
                    .get(&app_id)
                    .is_some_and(|l| l.pid == pid)
                {
                    obj.as_mut().rust_mut().exited_launches.remove(&app_id);
                    // Closed from the switcher and opened again meanwhile.
                    if !obj.has_app_launch(&app_id) {
                        obj.finish_exit(&app_id);
                    }
                }
            });
            return;
        }
        self.finish_exit(&launch.app_id);
    }

    fn finish_exit(mut self: Pin<&mut Self>, app_id: &str) {
        self.as_mut().rust_mut().background_launches.remove(app_id);
        self.as_mut().close_task_of(app_id);
        self.as_mut().unregister(app_id);
        let gone = q(app_id);
        crate::permissions::with(move |p| p.dismiss_for_app(&gone));
        self.app_exited(&q(app_id));
    }

    pub(crate) fn expect_window(mut self: Pin<&mut Self>, app_id: &QString) -> bool {
        let id = app_id.to_string();
        self.as_mut()
            .rust_mut()
            .expected_windows
            .insert(id.clone(), Instant::now() + EXPECT_WINDOW);
        if self.task(&id).is_none_or(|t| t.surface_id < 0) {
            return false;
        }
        self.launch(&id);
        true
    }

    /// Claim the front before Android's first toplevel without asking the
    /// Shell to send a second launcher intent.
    pub(crate) fn show_android_app(mut self: Pin<&mut Self>, app_id: &str) -> bool {
        let Some(app) = self.resolve(app_id) else {
            return false;
        };
        let generation = self.as_mut().claim_foreground(app_id);
        let handoff = AndroidHandoff {
            deadline: Instant::now() + ANDROID_HANDOFF_GRACE,
            foreground_generation: generation,
        };
        self.as_mut()
            .rust_mut()
            .android_handoffs
            .insert(app_id.to_owned(), handoff);

        let surface = self
            .task(app_id)
            .map(|task| task.surface_id)
            .filter(|surface| {
                self.windows
                    .get(app_id)
                    .is_some_and(|windows| windows.contains(surface))
            })
            .unwrap_or(-1);
        if self.task(app_id).is_none() {
            self.as_mut()
                .add_task(app_id, &app.name, &app.icon, "native", surface);
        } else if surface < 0 {
            self.as_mut().update_task_window(app_id, -1);
        }
        self.as_mut().open(&app, surface >= 0);
        self.as_mut().show(&app, "native", surface);

        let id = app_id.to_owned();
        later(self.qt_thread(), ANDROID_HANDOFF_GRACE, move |mut obj| {
            if obj
                .android_handoffs
                .get(&id)
                .is_none_or(|current| current.foreground_generation != generation)
            {
                return;
            }
            obj.as_mut().rust_mut().android_handoffs.remove(&id);
            if !obj.windows.contains_key(&id) {
                let was_front = obj.app_window_open && obj.current_app_id == id;
                obj.as_mut().unregister(&id);
                if was_front {
                    obj.home_requested(false);
                }
            }
        });
        true
    }

    pub(super) fn close_app_windows(mut self: Pin<&mut Self>, app_id: &QString) -> i32 {
        let windows = self
            .windows
            .get(&app_id.to_string())
            .cloned()
            .unwrap_or_default();
        for surface in &windows {
            self.as_mut().close_window_requested(*surface);
        }
        i32::try_from(windows.len()).unwrap_or(i32::MAX)
    }

    fn file_window(mut self: Pin<&mut Self>, app_id: &str, surface_id: i32) {
        let mut rust = self.as_mut().rust_mut();
        for windows in rust.windows.values_mut() {
            windows.retain(|s| *s != surface_id);
        }
        rust.windows
            .entry(app_id.to_owned())
            .or_default()
            .push(surface_id);
    }

    /// Files the window under its launch and shows it only while that launch
    /// still owns foreground.
    fn show_launch(mut self: Pin<&mut Self>, launch: &Launch, surface_id: i32) -> bool {
        self.as_mut().rust_mut().launching.remove(&launch.app_id);
        let kind = if launch.kind.is_empty() {
            "native".to_owned()
        } else {
            launch.kind.clone()
        };
        if self.task(&launch.app_id).is_some() {
            self.as_mut().update_task_window(&launch.app_id, surface_id);
        } else {
            self.as_mut().add_task(
                &launch.app_id,
                &launch.name,
                &launch.icon,
                &kind,
                surface_id,
            );
        }
        self.as_mut().file_window(&launch.app_id, surface_id);
        if self
            .as_mut()
            .rust_mut()
            .background_launches
            .remove(&launch.app_id)
        {
            return false;
        }
        let handoff_active = self
            .android_handoffs
            .get(&launch.app_id)
            .is_some_and(|handoff| handoff.active(Instant::now(), &self.foreground_launches));
        if !handoff_active
            && !self
                .foreground_launches
                .owns_foreground(launch.foreground_generation)
        {
            return false;
        }
        self.show_requested(
            &q(&launch.app_id),
            &q(&launch.name),
            &q(&launch.icon),
            &q(&kind),
            surface_id,
        );
        true
    }

    /// Android's own rule for an activity in front: in answer to the
    /// user's input on the app in front.
    fn take_front(
        mut self: Pin<&mut Self>,
        app_id: &str,
        name: &str,
        icon: &str,
        surface_id: i32,
    ) -> bool {
        let handoff_active = self
            .android_handoffs
            .get(app_id)
            .is_some_and(|handoff| handoff.active(Instant::now(), &self.foreground_launches));
        if !handoff_active {
            self.as_mut().claim_foreground(app_id);
        }
        self.as_mut()
            .open_app_requested(&q(app_id), &q(name), &q(icon), false);
        self.show_requested(&q(app_id), &q(name), &q(icon), &q("native"), surface_id);
        true
    }

    #[allow(
        clippy::too_many_arguments,
        clippy::too_many_lines,
        reason = "the compositor's view of the window"
    )]
    pub(super) fn window_mapped(
        mut self: Pin<&mut Self>,
        pid: i64,
        client_pid: i64,
        xdg_app_id: &QString,
        title: &QString,
        sandbox_app_id: &QString,
        surface_id: i32,
        recent_input: bool,
    ) -> bool {
        let (sandboxed, title) = (sandbox_app_id.to_string(), title.to_string());
        let xdg = if sandboxed.is_empty() {
            xdg_app_id.to_string()
        } else {
            sandboxed.clone()
        };
        self.as_mut()
            .rust_mut()
            .window_clients
            .insert(surface_id, client_pid);
        // In answer to the user's touch on the app in front, from the same client.
        let front_surface = if self.app_window_open {
            self.task(&self.current_app_id).map_or(-1, |t| t.surface_id)
        } else {
            -1
        };
        let mut front_input = recent_input
            && front_surface >= 0
            && self.window_clients.get(&front_surface) == Some(&client_pid);
        if let Some(deadline) = self.expected_windows.get(&xdg).copied() {
            front_input |= Instant::now() < deadline;
            if Instant::now() >= deadline {
                self.as_mut().rust_mut().expected_windows.remove(&xdg);
            }
        }
        front_input |= self
            .android_handoffs
            .get(&xdg)
            .is_some_and(|handoff| handoff.active(Instant::now(), &self.foreground_launches));
        if pid > 0 {
            if let Some(launch) = self.active_by_pid.get(&pid).cloned() {
                if self.background_launches.contains(&launch.app_id) || launch.kind == "native" {
                    self.as_mut().register_pid(pid, &launch.app_id);
                }
                return self.show_launch(&launch, surface_id);
            }
            let parent = self
                .active_by_pid
                .iter()
                .find(|(p, l)| {
                    **p > 0
                        && ((!sandboxed.is_empty() && l.app_id == sandboxed)
                            || descends_from(pid, **p))
                })
                .map(|(_, l)| l.clone());
            if let Some(launch) = parent {
                self.as_mut().register_pid(pid, &launch.app_id);
                return self.show_launch(&launch, surface_id);
            }
        }
        // Launched by another process (`deckard-launch app launch`), not the app.
        if !xdg.is_empty() {
            let mut launch = self.as_mut().rust_mut().exited_launches.remove(&xdg);
            let pending: Vec<String> = self
                .pending_launches
                .iter()
                .filter(|(_, l)| l.app_id == xdg)
                .map(|(c, _)| c.clone())
                .collect();
            for request_id in pending {
                launch = self
                    .as_mut()
                    .rust_mut()
                    .pending_launches
                    .remove(&request_id);
            }
            let active: Vec<i64> = self
                .active_by_pid
                .iter()
                .filter(|(_, l)| l.app_id == xdg)
                .map(|(p, _)| *p)
                .collect();
            for p in active {
                let mut rust = self.as_mut().rust_mut();
                launch = rust.active_by_pid.remove(&p);
                rust.pid_to_app.remove(&p);
                if rust.app_to_pid.get(&xdg) == Some(&p) {
                    rust.app_to_pid.remove(&xdg);
                }
            }
            if let Some(launch) = launch {
                return self.show_launch(&launch, surface_id);
            }
            if let Some(task) = self.task(&xdg).cloned() {
                self.as_mut().update_task_window(&xdg, surface_id);
                self.as_mut().file_window(&xdg, surface_id);
                return front_input && self.take_front(&xdg, &task.title, &task.icon, surface_id);
            }
        }
        let app_id = if !xdg.is_empty() {
            xdg.clone()
        } else if !title.is_empty() {
            let slug: String = title
                .to_lowercase()
                .chars()
                .map(|c| if c.is_ascii_alphanumeric() { c } else { '-' })
                .collect();
            format!(
                "native-app-{}",
                slug.split('-')
                    .filter(|s| !s.is_empty())
                    .collect::<Vec<_>>()
                    .join("-")
            )
        } else {
            format!("native-surface-{surface_id}")
        };
        let name = if !title.is_empty() {
            title
        } else if !xdg.is_empty() {
            xdg.clone()
        } else {
            app_id.clone()
        };
        let icon = apps::get(&xdg)
            .map(|a| a.icon)
            .filter(|i| !i.is_empty())
            .unwrap_or_else(|| {
                if xdg.is_empty() {
                    "application-x-executable".to_owned()
                } else {
                    xdg.clone()
                }
            });
        if self.task(&app_id).is_some() {
            self.as_mut().update_task_window(&app_id, surface_id);
        } else {
            self.as_mut()
                .add_task(&app_id, &name, &icon, "native", surface_id);
        }
        self.as_mut().file_window(&app_id, surface_id);
        // Nobody launched it: a card. Waydroid re-creates a task's window
        // as Android redraws it, which must not take the front.
        front_input && self.take_front(&app_id, &name, &icon, surface_id)
    }

    pub(super) fn is_foreign_window(&self, surface_id: i32) -> bool {
        self.tasks
            .iter()
            .find(|t| t.surface_id == surface_id)
            .is_some_and(|t| self.termination_pid(&t.app_id) <= 0)
    }

    /// The card shows the newest window left; with none, an app with no
    /// process of its own is gone after a grace, as Waydroid re-creates a
    /// task's window as Android redraws it.
    pub(super) fn window_destroyed(mut self: Pin<&mut Self>, surface_id: i32) {
        self.as_mut().rust_mut().window_clients.remove(&surface_id);
        let Some(app_id) = self
            .windows
            .iter()
            .find(|(_, w)| w.contains(&surface_id))
            .map(|(a, _)| a.clone())
        else {
            return;
        };
        let left: Vec<i32> = self
            .windows
            .get(&app_id)
            .map_or_default(|w| w.iter().copied().filter(|s| *s != surface_id).collect());
        let task_surface = self.task(&app_id).map(|t| t.surface_id);
        if let Some(&newest) = left.last() {
            self.as_mut()
                .rust_mut()
                .windows
                .insert(app_id.clone(), left);
            if task_surface == Some(surface_id) {
                self.as_mut().update_task_window(&app_id, newest);
            }
            return;
        }
        self.as_mut().rust_mut().windows.remove(&app_id);
        if task_surface.is_none_or(|s| s == surface_id) {
            let grace = self
                .android_handoffs
                .get(&app_id)
                .filter(|handoff| handoff.active(Instant::now(), &self.foreground_launches))
                .map_or(WINDOW_GRACE, |handoff| {
                    handoff.deadline.saturating_duration_since(Instant::now())
                });
            later(self.qt_thread(), grace, move |mut obj| {
                if obj
                    .android_handoffs
                    .get(&app_id)
                    .is_some_and(|handoff| handoff.active(Instant::now(), &obj.foreground_launches))
                {
                    return;
                }
                // A live process may still show another window; a dead one,
                // or a zombie its frozen parent cannot reap, will not.
                let pid = obj.termination_pid(&app_id);
                if obj.windows.contains_key(&app_id)
                    || obj
                        .task(&app_id)
                        .is_some_and(|t| t.surface_id != surface_id)
                    || (pid > 0 && process_is_live(pid))
                {
                    return;
                }
                obj.as_mut().close_task_of(&app_id);
                obj.unregister(&app_id);
            });
        }
    }

    /// Activated with its launch's token, a window is that launch's;
    /// any other honoured activation brings its task forward.
    pub(super) fn window_activated(mut self: Pin<&mut Self>, surface_id: i32, launch_pid: i64) {
        let task = self
            .tasks
            .iter()
            .find(|t| t.surface_id == surface_id)
            .cloned();
        if let Some(launch) = self.active_by_pid.get(&launch_pid).cloned() {
            if task.as_ref().is_some_and(|t| t.app_id == launch.app_id) {
                return;
            }
            if let Some(task) = task {
                self.as_mut().close_task_of(&task.app_id);
            }
            self.show_launch(&launch, surface_id);
            return;
        }
        let Some(task) = task else { return };
        self.as_mut()
            .open_app_requested(&q(&task.app_id), &q(&task.title), &q(&task.icon), false);
        self.show_requested(
            &q(&task.app_id),
            &q(&task.title),
            &q(&task.icon),
            &q(&task.kind),
            surface_id,
        );
    }

    /// Only an app the shell runs may put a window over others.
    pub(super) fn dialog_mapped(
        mut self: Pin<&mut Self>,
        pid: i64,
        sandbox_app_id: &QString,
        surface_id: i32,
    ) {
        let mut app_id = sandbox_app_id.to_string();
        if app_id.is_empty() {
            app_id = self.app_for_pid(pid);
        }
        if app_id.is_empty() {
            app_id = self
                .pid_to_app
                .iter()
                .find(|(p, _)| descends_from(pid, **p))
                .map_or_default(|(_, a)| a.clone());
        }
        if app_id.is_empty() {
            log::warn(
                "tasks",
                format_args!("dialog {surface_id} from pid {pid} of no app: not shown"),
            );
            return;
        }
        self.as_mut()
            .dialog_surface_created(&q(&app_id), surface_id);
    }
}

#[cfg(test)]
mod tests {
    use std::collections::HashMap;
    use std::time::{Duration, Instant};

    use super::{
        discard_app_windows, forget_pid_registration, is_android_app_id, is_foreground_flatpak_run,
        take_failed_launch, AndroidHandoff, ForegroundLaunches, Launch, TasksRust,
    };

    fn pending_launch(app_id: &str, instance: &str) -> Launch {
        Launch {
            app_id: app_id.into(),
            name: "Test app".into(),
            command: "same-command --same-arguments".into(),
            sandbox_instance: instance.into(),
            ..Launch::default()
        }
    }

    #[test]
    fn failed_adoption_revokes_its_pid_and_gate_registration_once() {
        let mut state = TasksRust::default();
        let pid = 4_000_000_001;
        state.app_to_pid.insert("notes".into(), pid);
        state.pid_to_app.insert(pid, "notes".into());
        state.pending_route = Some(("compose".into(), "{\"text\":\"retained\"}".into()));
        crate::gate::remember_pid(pid, "notes");
        assert_eq!(
            crate::gate::resolve(4_000_000_001).as_deref(),
            Some("notes")
        );

        assert_eq!(
            forget_pid_registration(&mut state, "notes", pid),
            (true, true)
        );
        assert!(!state.app_to_pid.contains_key("notes"));
        assert!(!state.pid_to_app.contains_key(&pid));
        assert!(crate::gate::resolve(4_000_000_001).is_none());
        assert_eq!(
            state.pending_route,
            Some(("compose".into(), "{\"text\":\"retained\"}".into()))
        );
        assert_eq!(
            forget_pid_registration(&mut state, "notes", pid),
            (false, false)
        );
    }

    #[test]
    fn old_adoption_cleanup_preserves_the_replacement_registration() {
        let mut state = TasksRust::default();
        let old_pid = 4_000_000_002;
        let new_pid = 4_000_000_003;
        state.app_to_pid.insert("notes".into(), new_pid);
        state.pid_to_app.insert(old_pid, "notes".into());
        state.pid_to_app.insert(new_pid, "notes".into());
        crate::gate::remember_pid(old_pid, "notes");
        crate::gate::remember_pid(new_pid, "notes");

        assert_eq!(
            forget_pid_registration(&mut state, "notes", old_pid),
            (false, true)
        );
        assert_eq!(state.app_to_pid["notes"], new_pid);
        assert_eq!(state.pid_to_app[&new_pid], "notes");
        assert!(crate::gate::resolve(4_000_000_002).is_none());
        assert_eq!(
            crate::gate::resolve(4_000_000_003).as_deref(),
            Some("notes")
        );
        crate::gate::forget_pid(new_pid);
    }

    #[test]
    fn stale_cleanup_cannot_revoke_a_reused_pid() {
        let mut state = TasksRust::default();
        let pid = 4_000_000_004;
        state.app_to_pid.insert("camera".into(), pid);
        state.pid_to_app.insert(pid, "camera".into());
        crate::gate::remember_pid(pid, "camera");

        assert_eq!(
            forget_pid_registration(&mut state, "notes", pid),
            (false, false)
        );
        assert_eq!(state.app_to_pid["camera"], pid);
        assert_eq!(state.pid_to_app[&pid], "camera");
        assert_eq!(
            crate::gate::resolve(4_000_000_004).as_deref(),
            Some("camera")
        );
        crate::gate::forget_pid(pid);
    }

    #[test]
    fn failed_attempt_clears_only_its_launch_state_once() -> Result<(), Box<dyn std::error::Error>>
    {
        let mut state = TasksRust::default();
        for app_id in ["failed-app", "other-app"] {
            state.launching.insert(app_id.into());
            state.background_launches.insert(app_id.into());
            state.expected_windows.insert(app_id.into(), Instant::now());
        }
        state.pending_launches.insert(
            "failed-request".into(),
            pending_launch("failed-app", "failed-socket"),
        );
        state.pending_launches.insert(
            "other-request".into(),
            pending_launch("other-app", "other-socket"),
        );

        let (launch, current) =
            take_failed_launch(&mut state, "failed-request").ok_or("missing attempt")?;
        assert!(current);
        assert_eq!(launch.app_id, "failed-app");
        assert_eq!(launch.name, "Test app");
        assert_eq!(launch.sandbox_instance, "failed-socket");
        assert!(!state.launching.contains("failed-app"));
        assert!(!state.background_launches.contains("failed-app"));
        assert!(!state.expected_windows.contains_key("failed-app"));
        assert!(state.launching.contains("other-app"));
        assert!(state.background_launches.contains("other-app"));
        assert!(state.expected_windows.contains_key("other-app"));
        assert!(state.pending_launches.contains_key("other-request"));
        assert!(take_failed_launch(&mut state, "failed-request").is_none());
        Ok(())
    }

    #[test]
    fn failed_attempt_does_not_erase_an_identical_command_retry(
    ) -> Result<(), Box<dyn std::error::Error>> {
        let mut state = TasksRust::default();
        state.launching.insert("app".into());
        state.background_launches.insert("app".into());
        state.expected_windows.insert("app".into(), Instant::now());
        state
            .pending_launches
            .insert("old-request".into(), pending_launch("app", "old-socket"));
        state.pending_launches.insert(
            "retry-request".into(),
            pending_launch("app", "retry-socket"),
        );

        let (old, current) =
            take_failed_launch(&mut state, "old-request").ok_or("missing attempt")?;
        assert!(!current);
        assert_eq!(old.sandbox_instance, "old-socket");
        assert_eq!(state.pending_launches["retry-request"].command, old.command);
        assert_eq!(
            state.pending_launches["retry-request"].sandbox_instance,
            "retry-socket"
        );
        assert!(state.launching.contains("app"));
        assert!(state.background_launches.contains("app"));
        assert!(state.expected_windows.contains_key("app"));
        assert!(take_failed_launch(&mut state, "old-request").is_none());
        assert!(state.pending_launches.contains_key("retry-request"));
        Ok(())
    }

    #[test]
    fn failed_attempt_does_not_remove_a_running_replacement(
    ) -> Result<(), Box<dyn std::error::Error>> {
        let mut state = TasksRust::default();
        state.launching.insert("app".into());
        state.pending_launches.insert(
            "failed-request".into(),
            pending_launch("app", "failed-socket"),
        );
        state
            .active_by_pid
            .insert(42, pending_launch("app", "live-socket"));
        state.pid_to_app.insert(42, "app".into());
        state.app_to_pid.insert("app".into(), 42);

        let (_, current) =
            take_failed_launch(&mut state, "failed-request").ok_or("missing attempt")?;
        assert!(!current);
        assert_eq!(state.active_by_pid[&42].sandbox_instance, "live-socket");
        assert_eq!(state.app_to_pid["app"], 42);
        assert_eq!(state.pid_to_app[&42], "app");
        assert!(state.launching.contains("app"));
        Ok(())
    }

    #[test]
    fn unknown_failure_cannot_consume_another_attempt() {
        let mut state = TasksRust::default();
        state.launching.insert("app".into());
        state
            .pending_launches
            .insert("known-request".into(), pending_launch("app", "socket"));
        assert!(take_failed_launch(&mut state, "unknown-request").is_none());
        assert_eq!(state.pending_launches.len(), 1);
        assert!(state.launching.contains("app"));
    }

    #[test]
    fn failed_attempt_preserves_an_exited_replacement_waiting_for_its_window(
    ) -> Result<(), Box<dyn std::error::Error>> {
        let mut state = TasksRust::default();
        state.launching.insert("app".into());
        state.expected_windows.insert("app".into(), Instant::now());
        state
            .pending_launches
            .insert("old-request".into(), pending_launch("app", "old-socket"));
        state
            .exited_launches
            .insert("app".into(), pending_launch("app", "handoff-socket"));
        let (_, current) =
            take_failed_launch(&mut state, "old-request").ok_or("missing attempt")?;
        assert!(!current);
        assert_eq!(
            state.exited_launches["app"].sandbox_instance,
            "handoff-socket"
        );
        assert!(state.launching.contains("app"));
        assert!(state.expected_windows.contains_key("app"));
        Ok(())
    }

    #[test]
    fn mapped_replacement_window_survives_an_older_failure(
    ) -> Result<(), Box<dyn std::error::Error>> {
        let mut state = TasksRust::default();
        state
            .pending_launches
            .insert("old-request".into(), pending_launch("app", "old-socket"));
        state.windows.insert("app".into(), vec![7]);
        let (_, current) =
            take_failed_launch(&mut state, "old-request").ok_or("missing attempt")?;
        assert!(!current);
        assert_eq!(state.windows["app"], [7]);
        Ok(())
    }

    #[test]
    fn only_a_mapped_card_prevents_failed_attempt_cleanup() -> Result<(), Box<dyn std::error::Error>>
    {
        for surface_id in [-1, 7] {
            let mut state = TasksRust::default();
            state
                .pending_launches
                .insert("request".into(), pending_launch("app", "socket"));
            state.tasks.push(super::super::Task {
                id: "card".into(),
                app_id: "app".into(),
                title: "Test app".into(),
                icon: String::new(),
                kind: "marathon".into(),
                surface_id,
                timestamp: 0,
            });
            let (_, current) =
                take_failed_launch(&mut state, "request").ok_or("missing attempt")?;
            assert_eq!(current, surface_id < 0);
        }
        Ok(())
    }

    #[test]
    fn launch_request_ids_are_nonempty_unique_uuids() {
        let first = super::super::launch_uuid();
        let second = super::super::launch_uuid();
        assert_eq!(first.len(), 36);
        assert_ne!(first, second);
        assert!(!cxx_qt_lib::QUuid::from(&first).is_null());
    }

    #[test]
    fn stopped_android_session_discards_only_its_old_surfaces() {
        let mut windows = HashMap::from([
            ("deckard.example.feeder".to_owned(), vec![3, 4]),
            ("org.example.Native".to_owned(), vec![5]),
        ]);
        let mut clients = HashMap::from([(3, 10), (4, 10), (5, 20)]);

        discard_app_windows(&mut windows, &mut clients, "deckard.example.feeder");

        assert!(!windows.contains_key("deckard.example.feeder"));
        assert_eq!(windows["org.example.Native"], vec![5]);
        assert_eq!(clients, HashMap::from([(5, 20)]));
    }

    #[test]
    fn external_window_handoff_accepts_only_android_ids() {
        assert!(is_android_app_id("deckard.com.nononsenseapps.feeder"));
        assert!(!is_android_app_id("waydroid.com.nononsenseapps.feeder"));
        assert!(!is_android_app_id("de.haeckerfelix.Shortwave"));
        assert!(!is_android_app_id("deckard."));
        assert!(!is_android_app_id("deckard.invalid"));
    }

    #[test]
    fn android_handoff_survives_remap_but_not_a_new_foreground_claim() {
        let now = Instant::now();
        let mut launches = ForegroundLaunches::default();
        let generation = launches.begin();
        let handoff = AndroidHandoff {
            deadline: now + Duration::from_secs(45),
            foreground_generation: generation,
        };
        assert!(handoff.active(now + Duration::from_secs(20), &launches));
        assert!(!handoff.active(now + Duration::from_secs(45), &launches));
        launches.begin();
        assert!(!handoff.active(now + Duration::from_secs(21), &launches));
    }

    #[test]
    fn only_latest_launch_generation_owns_foreground() {
        let mut launches = ForegroundLaunches::default();
        assert!(!launches.owns_foreground(0));

        let stale = launches.begin();
        assert!(launches.owns_foreground(stale));

        let latest = launches.begin();
        assert!(!launches.owns_foreground(stale));
        assert!(launches.owns_foreground(latest));
    }

    #[test]
    fn identifies_flatpak_supervisors() {
        assert!(is_foreground_flatpak_run("flatpak run org.example.App"));
        assert!(is_foreground_flatpak_run(
            "/usr/bin/flatpak run org.example.App"
        ));
        assert!(is_foreground_flatpak_run(
            "env FOO=bar flatpak run org.example.App"
        ));
        assert!(!is_foreground_flatpak_run(
            "flatpak run --background org.example.App"
        ));
        assert!(!is_foreground_flatpak_run("flatpak update org.example.App"));
        assert!(!is_foreground_flatpak_run(
            "/usr/libexec/deckard-launch app launch org.example.App"
        ));
    }
}
