"""Read-only developer diagnostics for a QNX target or a Marathon Linux image."""

import json
import os
from pathlib import Path
import re
import shutil


def register(subparsers):
    ide = subparsers.add_parser("momentics", help="Check host SDP and a QNX SSH target")
    ide.add_argument("--ide", type=Path, help="Path to the Momentics qde launcher")
    ide.set_defaults(handler=momentics)
    rollback = subparsers.add_parser("recovery", help="Inspect Marathon Linux fallback metadata")
    rollback.set_defaults(handler=recovery)


def _read(args, script):
    return args.remote(script, capture=True).stdout.strip()


def _executable(path):
    return path.is_file() and os.access(path, os.X_OK)


def momentics(args):
    """Do not start qconn, execute a user-specified IDE or inspect unrelated processes."""
    launcher = args.ide or Path(shutil.which("qde") or Path.home() / "qnxmomenticside/qde")
    host = os.environ.get("QNX_HOST")
    target = os.environ.get("QNX_TARGET")
    compiler = "qcc.exe" if os.name == "nt" else "qcc"
    checks = [
        ("Momentics launcher", _executable(launcher.expanduser()), "Supply --ide with the qde executable."),
        ("SDP compiler", host and _executable(Path(host) / "usr/bin" / compiler),
         "Source the SDP environment and check QNX_HOST."),
        ("SDP headers", target and (Path(target) / "usr/include/sys/neutrino.h").is_file(),
         "Check QNX_TARGET and the Neutrino development headers."),
    ]
    is_qnx = _read(args, "uname -s") == "QNX"
    checks.append(("Target OS", is_qnx, "Select an SSH target running QNX."))
    if is_qnx:
        process = _read(args, "pidin -p qconn -F '%N' 2>/dev/null || :")
        visible = re.search(r"^\s*(?:\S*/)?qconn\s*$", process, re.M)
        checks.append(("qconn process", visible, "No visible qconn process. Check the target image and permissions."))
    for name, ok, hint in checks:
        print(f"OK       {name}" if ok else f"Missing  {name}. {hint}")
    print("This checks prerequisites only. No IDE connection or debug session was attempted.")
    return 0 if all(ok for _, ok, _ in checks) else 1


# Layout names come from docs/OTA.md. A spare partition alone is never
# evidence of a complete second image. Match both halves on the same disk.
_LABEL = re.compile(r"(marathon|duranium)_([A-Za-z0-9.+_-]+)_(boot|root|usr|vty)")
_LAYOUTS = {"marathon": {"boot", "root"}, "duranium": {"usr", "vty"}}


def _records(data, key):
    try:
        parsed = json.loads(data)
    except ValueError:
        return []
    if isinstance(parsed, dict):
        parsed = parsed.get(key)
    return [item for item in parsed if isinstance(item, dict)] if isinstance(parsed, list) else []


def paired_images(data, running):
    groups = {}
    for block in _records(data, "blockdevices"):
        disk, label = block.get("pkname"), block.get("partlabel")
        match = _LABEL.fullmatch(label) if isinstance(label, str) else None
        if not isinstance(disk, str) or not disk or not match:
            continue
        family, version, part = match.groups()
        versions = groups.setdefault((disk, family), {})
        versions.setdefault(version, set()).add(part)
    for (_, family), versions in groups.items():
        complete = {v for v, parts in versions.items() if parts == _LAYOUTS[family]}
        if running in complete:
            for version in sorted(complete - {running}):
                yield family, version


def recovery(args):
    if _read(args, "uname -s") != "Linux":
        print("Choose a Marathon Linux target. QNX recovery is board-specific.")
        return 1
    if _read(args, "command -v marathon-shell-bin >/dev/null && echo marathon || :") != "marathon":
        print("Marathon shell not detected.")
        return 1
    version = _read(args, "grep '^IMAGE_VERSION=' /etc/os-release 2>/dev/null || :")
    match = re.fullmatch(r"""IMAGE_VERSION=(["']?)([A-Za-z0-9.+_-]+)\1""", version)
    if not match:
        print("No valid IMAGE_VERSION. Check the image layout in Settings.")
        return 1
    running = match.group(2)
    print(f"Running image  {running}")
    blocks = _read(args, "lsblk --list --json -o PKNAME,PARTLABEL 2>/dev/null || :")
    alternatives = list(paired_images(blocks, running))
    for family, candidate in alternatives:
        label = "Pi boot and root" if family == "marathon" else "UEFI usr and verity"
        print(f"{label}  {candidate}")
    # Request identifiers only. Boot options can contain sensitive data.
    fallback = _read(args, "bootctl list --no-pager --json=short 2>/dev/null | "
                     """grep -Eo '"id"[[:space:]]*:[[:space:]]*"marathon-q25-a-fallback.conf"' || :""")
    q25 = bool(re.fullmatch(r'"id"\s*:\s*"marathon-q25-a-fallback\.conf"', fallback))
    if q25:
        print("Q25 fallback entry present. It may already be active.")
    print("No boot state was changed. Metadata cannot confirm a bootable older image.")
    if not alternatives and not q25:
        print("No alternate image metadata visible. Check layout, tools and permissions.")
        return 1
    return 0
