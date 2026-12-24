//! The runner's own confinement inside the shell's bwrap, before it starts a
//! thread or loads app code: a seccomp deny list, without which the app does
//! not start, and Landlock, best effort as some phones' kernels lack it.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use cxx_qt_lib::QString;
use landlock::{
    Access, AccessFs, BitFlags, PathBeneath, PathFd, RestrictionStatus, Ruleset, RulesetAttr,
    RulesetCreatedAttr, RulesetError, RulesetStatus, Scope, ABI,
};
use marathon_rt::log;
use seccompiler::{
    BpfProgram, SeccompAction, SeccompCmpArgLen, SeccompCmpOp, SeccompCondition, SeccompFilter,
    SeccompRule, TargetArch,
};

// The generic ioctl numbers, which all of seccompiler's architectures use.
const TIOCSTI: u64 = 0x5412;
const TIOCLINUX: u64 = 0x541C;

/// The runner's exit status when its seccomp filter does not load.
const NO_SECCOMP: i32 = 77;

/// Confines the runner of `app_id`, empty for a spare. `webEngine: webkit`
/// apps keep namespaces, every path, mount and `pivot_root` for bubblewrap. Camera apps keep namespaces:
/// libcamera runs an IPA module it cannot verify in a user namespace.
///
/// Exits when the seccomp filter does not load.
pub fn confine(app_id: &QString) {
    // Set only by the shell's bwrap: what the app may write.
    let Some(writable) = std::env::var_os("MARATHON_SANDBOX_WRITABLE") else {
        return;
    };
    let writable: Vec<PathBuf> = std::env::split_paths(&writable).collect();
    let app = marathon_apps::apps::find(&app_id.to_string());
    // WPE WebKit starts each web process under bubblewrap, which mounts and
    // pivots into a new root: a Landlock domain that handles files forbids
    // that, as the mount syscalls denied below would.
    let webkit = app.as_ref().is_some_and(|a| a.web_engine == "webkit");
    let camera = app.is_some_and(|a| a.permissions.iter().any(|p| p == "camera"));
    match landlock(&writable, !webkit) {
        Ok(status) if status.ruleset == RulesetStatus::NotEnforced => {
            log::warn("sandbox", "Landlock not enforced");
        }
        Ok(_) => {}
        Err(e) => log::warn("sandbox", format_args!("no Landlock: {e}")),
    }
    if let Err(e) = seccomp(webkit || camera, webkit) {
        log::warn(
            "sandbox",
            format_args!("not starting, no seccomp filter: {e}"),
        );
        std::process::exit(NO_SECCOMP);
    }
}

fn landlock(writable: &[PathBuf], files: bool) -> Result<RestrictionStatus, RulesetError> {
    let abi = ABI::V6;
    let mut scopes = BitFlags::from(Scope::Signal);
    // A session bus on an abstract socket is created outside the domain.
    if !std::env::var("DBUS_SESSION_BUS_ADDRESS").is_ok_and(|a| a.contains("abstract=")) {
        scopes |= Scope::AbstractUnixSocket;
    }
    let ruleset = Ruleset::default().scope(scopes)?;
    if !files {
        return ruleset.create()?.restrict_self();
    }
    let read = AccessFs::from_read(abi);
    let special = read | AccessFs::WriteFile | AccessFs::Truncate;
    let rules = [
        (Path::new("/"), read),
        (Path::new("/proc"), special),
        (Path::new("/dev"), special | AccessFs::IoctlDev),
    ]
    .into_iter()
    .chain(
        writable
            .iter()
            .map(|p| (p.as_path(), AccessFs::from_all(abi))),
    );
    let mut ruleset = ruleset.handle_access(AccessFs::from_all(abi))?.create()?;
    for (path, access) in rules {
        // bind-try paths may be missing.
        if let Ok(fd) = PathFd::new(path) {
            ruleset = ruleset.add_rule(PathBeneath::new(fd, access))?;
        }
    }
    ruleset.restrict_self()
}

fn seccomp(namespaces: bool, mounts: bool) -> seccompiler::Result<()> {
    let arch = TargetArch::try_from(std::env::consts::ARCH)?;
    let arg = |index, op, value| SeccompCondition::new(index, SeccompCmpArgLen::Dword, op, value);
    let mut denied: BTreeMap<i64, Vec<SeccompRule>> = [
        libc::SYS_syslog,
        libc::SYS_acct,
        libc::SYS_quotactl,
        libc::SYS_add_key,
        libc::SYS_keyctl,
        libc::SYS_request_key,
        libc::SYS_perf_event_open,
        libc::SYS_bpf,
        libc::SYS_userfaultfd,
        libc::SYS_kexec_load,
        libc::SYS_init_module,
        libc::SYS_finit_module,
        libc::SYS_delete_module,
        libc::SYS_mount,
        libc::SYS_umount2,
        libc::SYS_pivot_root,
        libc::SYS_setns,
    ]
    .into_iter()
    .map(|n| (n, Vec::new()))
    .collect();
    // In the new user namespace bubblewrap makes, where they reach nothing
    // outside it.
    if mounts {
        for n in [libc::SYS_mount, libc::SYS_umount2, libc::SYS_pivot_root] {
            denied.remove(&n);
        }
    }
    // Typing into the controlling terminal (CVE-2017-5226, CVE-2023-28100).
    denied.insert(
        libc::SYS_ioctl,
        vec![
            SeccompRule::new(vec![arg(1, SeccompCmpOp::Eq, TIOCSTI)?])?,
            SeccompRule::new(vec![arg(1, SeccompCmpOp::Eq, TIOCLINUX)?])?,
        ],
    );
    // Anything but PER_LINUX, or a query.
    denied.insert(
        libc::SYS_personality,
        vec![SeccompRule::new(vec![
            arg(0, SeccompCmpOp::Ne, 0)?,
            arg(0, SeccompCmpOp::Ne, 0xffff_ffff)?,
        ])?],
    );
    if !namespaces {
        let newuser = u64::from(libc::CLONE_NEWUSER.unsigned_abs());
        denied.insert(libc::SYS_unshare, Vec::new());
        denied.insert(libc::SYS_chroot, Vec::new());
        denied.insert(
            libc::SYS_clone,
            vec![SeccompRule::new(vec![arg(
                0,
                SeccompCmpOp::MaskedEq(newuser),
                newuser,
            )?])?],
        );
    }
    // ENOSYS, as if the kernel lacked them, so callers fall back; seccomp
    // cannot read clone3's flags.
    let mut missing: BTreeMap<i64, Vec<SeccompRule>> = [
        libc::SYS_clone3,
        libc::SYS_open_tree,
        libc::SYS_move_mount,
        libc::SYS_fsopen,
        libc::SYS_fsconfig,
        libc::SYS_fsmount,
        libc::SYS_fspick,
        libc::SYS_mount_setattr,
        libc::SYS_io_uring_setup,
    ]
    .into_iter()
    .map(|n| (n, Vec::new()))
    .collect();
    // bubblewrap makes its read-only binds with mount_setattr and does not
    // fall back from ENOSYS.
    if mounts {
        missing.remove(&libc::SYS_mount_setattr);
    }
    for (rules, errno) in [(denied, libc::EPERM), (missing, libc::ENOSYS)] {
        let program: BpfProgram = SeccompFilter::new(
            rules,
            SeccompAction::Allow,
            SeccompAction::Errno(errno.unsigned_abs()),
            arch,
        )?
        .try_into()?;
        seccompiler::apply_filter(&program)?;
    }
    Ok(())
}

#[cfg(test)]
#[allow(clippy::unwrap_used, reason = "tests")]
mod tests {
    use super::*;
    use std::process::Command;

    /// Confining cannot be undone, so `confined_child` does it in a process
    /// of its own.
    fn exit_status(refuse_seccomp: bool) -> Option<i32> {
        let mut child = Command::new(std::env::current_exe().unwrap());
        child
            .args(["--exact", "confine::tests::confined_child", "--ignored"])
            .env("MARATHON_SANDBOX_WRITABLE", "/");
        if refuse_seccomp {
            child.env("REFUSE_SECCOMP", "1");
        }
        child.status().unwrap().code()
    }

    #[test]
    #[ignore = "run by the tests below, in a process of its own"]
    fn confined_child() {
        if std::env::var_os("REFUSE_SECCOMP").is_some() {
            let refuse: BpfProgram = SeccompFilter::new(
                [(libc::SYS_seccomp, Vec::new())].into(),
                SeccompAction::Allow,
                SeccompAction::Errno(libc::EPERM.unsigned_abs()),
                TargetArch::try_from(std::env::consts::ARCH).unwrap(),
            )
            .unwrap()
            .try_into()
            .unwrap();
            seccompiler::apply_filter(&refuse).unwrap();
        }
        confine(&QString::from(""));
        // SAFETY: denied, or with no such key type, it touches no memory
        // but the two strings.
        let key = unsafe {
            libc::syscall(
                libc::SYS_request_key,
                c"marathon-none".as_ptr(),
                c"".as_ptr(),
                std::ptr::null::<libc::c_char>(),
                0,
            )
        };
        assert_eq!(key, -1);
        assert_eq!(
            std::io::Error::last_os_error().raw_os_error(),
            Some(libc::EPERM)
        );
    }

    #[test]
    fn an_app_starts_behind_the_filter() {
        assert_eq!(exit_status(false), Some(0));
    }

    #[test]
    fn an_app_does_not_start_without_the_filter() {
        assert_eq!(exit_status(true), Some(NO_SECCOMP));
    }
}
