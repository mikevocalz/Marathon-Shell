"""Compiles SailTube's native half with the flags of a built React Native QNX target.

RN-QNX supplies an in-tree CMake target and no installed SDK config file, so the
compiler, ABI flags and link inputs are read from its Ninja metadata. The R1's
export-sdk.py uses this for QNX, and tests/run-app.sh for the Linux host.
"""
from pathlib import Path
import os, shlex, subprocess, tempfile

HERE = Path(__file__).resolve().parent
SOURCES = [
    *(HERE / "cpp" / f"{name}.cpp" for name in (
        "HttpClient", "PcmRoute", "PlaybackEngine", "VideoItem", "SailTubeBackend", "SailTubeHttp",
        "SailTubeInput", "SailTubePlaybackSession", "SailTubeMount")),
    # The secure store and Google account classes have no native half yet.
    *(HERE / "generated" / f"{name}.binding.cpp" for name in (
        "SailTubeHttp", "SailTubeInput", "SailTubePlaybackSession")),
]
DROP_WITH_VALUE = ("-c", "-o", "-MT", "-MF", "-MQ")


def ninja(build, *args):
    return subprocess.check_output(["ninja", "-t", *args], cwd=build, text=True).splitlines()


def target_commands(build, target, source):
    """The compile command of the target's `source` and its link command, as tokens."""
    commands = ninja(build, "commands", target)
    line, = [c for c in commands if " -c " in c and c.endswith("/" + source)]
    return shlex.split(line), shlex.split(commands[-1])


def flags(tokens, framework):
    kept, skip = [tokens[0]], False
    for token in tokens[1:]:
        if skip:
            skip = False
        elif token in DROP_WITH_VALUE:
            skip = True
        elif not token.startswith(("-Wp,-M", "-DRNQNX_PLAYGROUND_BUNDLE_PATH")) and token not in ("-MD", "-MMD", "-Werror"):
            kept.append(token)
    core = [t for t in kept if t.endswith("/QtCore")]
    if not core:
        raise SystemExit("The framework target has no Qt include path")
    multimedia = core[-1].removeprefix("-I").removesuffix("QtCore")
    compat = framework / "packages/qnx-nitro-runtime/cpp/NitroCoreCompat.hpp"
    return [*kept, "-I" + str(HERE / "cpp"), "-isystem", multimedia + "QtMultimedia",
            "-isystem", multimedia + "QtNetwork", "-include", str(compat)]


def compile_objects(build, target, source, framework, out, extra=()):
    """Returns the object files. A failed compile leaves the previous objects in place."""
    tokens, link = target_commands(build, target, source)
    if not any(t.endswith("librnqnx_nitro_qnx.a") for t in link):
        raise SystemExit("Build the framework with RNQNX_ENABLE_NITRO_QT_DISPATCHER=ON for SailTube")
    command = flags(tokens, Path(framework).resolve())
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    objects = []
    for item in [*SOURCES, *map(Path, extra)]:
        target_file = out / (item.stem.replace(".", "-") + ".o")
        with tempfile.TemporaryDirectory(dir=out) as scratch:
            staged = Path(scratch) / target_file.name
            subprocess.run([*command, "-c", str(item), "-o", str(staged)], cwd=build, check=True)
            os.replace(staged, target_file)
        objects.append(target_file)
    return objects
