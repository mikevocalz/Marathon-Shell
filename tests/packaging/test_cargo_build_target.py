#!/usr/bin/env python3
"""Configure the real crate targets in a host-only fixture (no Rust or Qt build)."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

cmake, generator = sys.argv[1:3]
source = Path(__file__).resolve().parents[2] / "crates"

fixture = r"""
cmake_minimum_required(VERSION 3.21)
project(CargoTargetFixture LANGUAGES CXX)
add_executable(Qt6::qmake IMPORTED)
set_target_properties(Qt6::qmake PROPERTIES IMPORTED_LOCATION "${CMAKE_COMMAND}")
foreach(module Core Qml Gui)
    add_library(Qt6::${module} INTERFACE IMPORTED)
endforeach()
# Cargo is not executed: configure the real target graph only.
set(MARATHON_CARGO "${CMAKE_COMMAND}" CACHE FILEPATH "Configuration-only stub")
add_subdirectory("${MARATHON_CRATES_SOURCE}" crates)
get_property(outputs GLOBAL PROPERTY MARATHON_CARGO_OUTPUTS)
get_target_property(shell_link marathon_shell_native INTERFACE_LINK_LIBRARIES)
get_target_property(app_link marathon_app_native INTERFACE_LINK_LIBRARIES)
file(WRITE "${CMAKE_BINARY_DIR}/cargo-outputs.txt" "${outputs}")
file(WRITE "${CMAKE_BINARY_DIR}/cargo-links.txt" "${shell_link};${app_link}")
"""

with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    (root / "CMakeLists.txt").write_text(fixture)
    cases = [
        ("native-debug", None, "Debug", "", "debug"),
        ("native-empty", "", "Release", "", "release"),
        ("cross-release", "aarch64-alpine-linux-musl", "Release", "",
         "aarch64-alpine-linux-musl/release"),
        ("cross-profile", "aarch64-unknown-linux-gnu", "Debug", "dev-fast",
         "aarch64-unknown-linux-gnu/dev-fast"),
    ]
    for name, target, build_type, profile, relative in cases:
        build = root / name
        cargo = build / "cargo-target"
        env = dict(os.environ, CARGO_TARGET_DIR=str(cargo))
        env.pop("CARGO_BUILD_TARGET", None)
        if target is not None:
            env["CARGO_BUILD_TARGET"] = target
        subprocess.run(
            [cmake, "-S", str(root), "-B", str(build), "-G", generator,
             f"-DMARATHON_CRATES_SOURCE={source}", f"-DCMAKE_BUILD_TYPE={build_type}",
             f"-DMARATHON_CARGO_PROFILE={profile}"],
            env=env, check=True, stdout=subprocess.DEVNULL,
        )
        expected = cargo / relative
        outputs = (build / "cargo-outputs.txt").read_text().split(";")
        links = (build / "cargo-links.txt").read_text().split(";")
        install = (build / "crates/cmake_install.cmake").read_text()
        artifacts = [Path(path) for path in outputs if path.startswith(str(cargo) + "/")]
        assert artifacts, f"{name}: no cargo artifacts found"
        for path in artifacts:
            assert path.parent == expected, f"{name}: incorrect artifact path {path}"
        for archive in ("libmarathon_shell_native.a", "libmarathon_app_native.a"):
            assert expected / archive in artifacts, name
            assert str(expected / archive) in links, name
        for binary in ("marathon-dev", "marathon-weatherd", "marathon-telephonyd"):
            assert expected / binary in artifacts, name
            assert str(expected / binary) in install, name
        print(f"{name}: {len(artifacts)} artifact paths plus links and install paths passed")
