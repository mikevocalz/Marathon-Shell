"""Links tests/AppHost.cpp and SailTube's native objects against a Linux build of React Native QNX."""
from pathlib import Path
import shlex, subprocess, sys

framework, build, out = map(Path, sys.argv[1:4])
here = Path(__file__).resolve().parent
sys.path.insert(0, str(here.parent))
from objects import compile_objects, target_commands

TARGET, SOURCE = "rnqnx_nitro_qt_test", "tests/cpp/QtNitroDispatcherTest.cpp"
libexec = subprocess.check_output(["qmake6", "-query", "QT_HOST_LIBEXECS"], text=True).strip()
moc = out / "moc_SailTubeMount.cpp"
subprocess.run([libexec + "/moc", str(here.parent / "cpp/SailTubeMount.h"), "-o", str(moc)], check=True)
objects = compile_objects(build, TARGET, SOURCE, framework, out / "objects", [here / "AppHost.cpp", moc])

_, link = target_commands(build, TARGET, SOURCE)
start = next(i for i, token in enumerate(link) if token.endswith(("clang++", "g++", "c++")))
inputs = [t for t in link[start + 1:] if t not in ("&&", ":") and f"{TARGET}.dir/" not in t]
inputs[inputs.index("-o") + 1] = str(out / "app-host")
qt = subprocess.check_output(["qmake6", "-query", "QT_INSTALL_LIBS"], text=True).strip()
subprocess.run([link[start], *map(str, objects), *inputs, f"{qt}/libQt6Multimedia.so", f"{qt}/libQt6Network.so"], cwd=build, check=True)
print("PASS linked", shlex.quote(str(out / "app-host")))
