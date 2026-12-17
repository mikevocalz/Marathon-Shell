"""Export the built framework target's object libraries and compile ABI.

RN-QNX currently supplies an in-tree CMake target, without an installed SDK
config file. Read Ninja metadata only. Never execute extracted commands.
"""
from pathlib import Path
import argparse, shlex, shutil, subprocess, tempfile

parser=argparse.ArgumentParser()
parser.add_argument("build",type=Path)
parser.add_argument("output",type=Path)
args=parser.parse_args()
root=args.build.resolve()
out=args.output.resolve()
out.mkdir(parents=True,exist_ok=True)
commands=subprocess.check_output(["ninja","-t","commands","rnqnx_playground_qnx"],cwd=root,text=True).splitlines()
compile_line, = [line for line in commands if " -c " in line and line.endswith("/vnext/probes/playground/main.cpp")]
tokens=shlex.split(compile_line)
if "-Vgcc_ntoaarch64le" not in tokens or "-DQT_NO_KEYWORDS" not in tokens or '-DRNQNX_REACT_NATIVE_VERSION="0.88.1"' not in tokens:
    raise SystemExit("Expected QNX AArch64 React Native 0.88.1")
flags=[]
i=1
while i<len(tokens):
    flag=tokens[i]
    if flag in ("-c","-o","-MT","-MF","-MQ"):
        i+=2
        continue
    if not flag.startswith(("-Wp,-MD","-Wp,-MMD","-Wp,-MT","-Wp,-MF","-DRNQNX_PLAYGROUND_BUNDLE_PATH")) and flag not in ("-MD","-MMD","-Werror"):
        flags.append(flag)
    i+=1
src=Path(__file__).resolve().with_name("FabricBar.cpp")
obj=out/"FabricBar.o"
# A simultaneous re-link must see a complete object, even if q++ fails.
with tempfile.TemporaryDirectory(dir=out) as scratch:
    staged=Path(scratch)/obj.name
    subprocess.run(["q++",*flags,"-c",str(src),"-o",str(staged)],cwd=root,check=True)
    staged.replace(obj)
libraries=[]
for token in shlex.split(commands[-1]):
    if token.startswith("-l"):
        libraries.append(token)
    elif token.endswith((".o",".a",".so")) or ".so." in token:
        if "rnqnx_playground_qnx.dir/" in token: continue
        file=(root/token).resolve(strict=True)
        if file.name=="libhermesvm.so":
            with tempfile.TemporaryDirectory(dir=out) as scratch:
                staged=Path(scratch)/file.name
                shutil.copy2(file, staged)
                staged.replace(out/file.name)
        if not file.name.startswith("libQt6"): libraries.append(str(file))
for name in ("librnqnx_react_host.a","librnqnx_fabric_adapter.a","librnqnx_views_qt.a","libhermesvm.so"):
    if not any(lib.endswith("/"+name) for lib in libraries):
        raise SystemExit("Missing framework dependency "+name)
if not any(lib.endswith(".o") for lib in libraries): raise SystemExit("Missing Fabric object libraries")
# Link object libraries exactly once. Static libraries retain SDK order.
with tempfile.NamedTemporaryFile("w",dir=out,delete=False) as stream:
    stream.write('target_compile_definitions(marathon-screen PRIVATE R1_MARATHON_FABRIC)\n')
    stream.write('target_link_libraries(marathon-screen PRIVATE\n')
    for lib in [str(obj),*libraries]:
        if any(c in lib for c in '\";$\n'): raise SystemExit("Invalid SDK path")
        stream.write('  "'+lib+'"\n')
    stream.write(')\n')
Path(stream.name).replace(out/"MarathonFabric.cmake")
print("PASS compiled Marathon browser against QNX Fabric, QtReactHost, Hermes and",len(libraries),"link inputs")
