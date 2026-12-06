#!/usr/bin/env python3
"""Build helper for the Phantom Tracks Universal Suite (PC and Android)."""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

SUITE_DIR = Path(__file__).resolve().parent.parent
REPO_DIR = SUITE_DIR.parent


def run(cmd: list[str], cwd: Path | None = None, env: dict[str, str] | None = None) -> None:
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, cwd=cwd, env=env, check=True)


def cmd_pc(args: argparse.Namespace) -> None:
    build_dir = Path(args.build_dir).resolve()
    out_dir = Path(args.stage_dir).resolve() if args.stage_dir else None
    cfg_args = [
        "cmake",
        "-S", str(SUITE_DIR),
        "-B", str(build_dir),
        f"-DCMAKE_BUILD_TYPE={args.config}",
        f"-DFFCC_BUILD_TESTS={'ON' if args.tests else 'OFF'}",
    ]
    if args.generator:
        cfg_args.extend(["-G", args.generator])
    sdl_src = args.sdl_source
    if not sdl_src:
        cached = REPO_DIR / "games" / "ph" / "build" / "release" / "_deps" / "sdl3-src"
        if cached.is_dir():
            sdl_src = str(cached)
    if sdl_src:
        cfg_args.append(f"-DFETCHCONTENT_SOURCE_DIR_SDL3={sdl_src}")
    if args.clang_dir:
        cfg_args.append(f"-DNTR_PC_CLANG_DIR={args.clang_dir}")
    run(cfg_args)
    run(["cmake", "--build", str(build_dir), "--config", args.config, "--parallel"])
    if args.tests:
        run(["ctest", "--test-dir", str(build_dir), "-C", args.config, "--output-on-failure"])

    # Also build lean runtime executables for PH and ST
    if args.with_runtimes:
        use_clang_cl = os.name == "nt" and shutil.which("clang-cl") is not None
        for game, exe_name in [("ph", "PhantomHourglass"), ("st", "SpiritTracks")]:
            g_build = build_dir / f"runtime-{game}"
            g_src = REPO_DIR / "games" / game
            g_cfg = [
                "cmake", "-S", str(g_src), "-B", str(g_build),
                f"-DCMAKE_BUILD_TYPE={args.config}",
                "-DFFCC_BUILD_TESTS=OFF",
                "-DNTR_RUNTIME_ONLY=ON",
            ]
            if use_clang_cl:
                g_cfg.extend([
                    "-DCMAKE_C_COMPILER=clang-cl",
                    "-DCMAKE_CXX_COMPILER=clang-cl",
                    "-DCMAKE_LINKER=lld-link",
                ])
            if args.generator:
                g_cfg.extend(["-G", args.generator])
            if sdl_src:
                g_cfg.append(f"-DFETCHCONTENT_SOURCE_DIR_SDL3={sdl_src}")
            run(g_cfg)
            run(["cmake", "--build", str(g_build), "--config", args.config, "--target", exe_name, "--parallel"])

    if out_dir:
        out_dir.mkdir(parents=True, exist_ok=True)
        for exe in build_dir.rglob("*.exe"):
            if exe.parent.name in (args.config, "frontend"):
                shutil.copy2(exe, out_dir / exe.name)
        print(f"Staged PC binaries to {out_dir}")


def cmd_android(args: argparse.Namespace) -> None:
    android_dir = SUITE_DIR / "android"
    gradlew = android_dir / ("gradlew.bat" if os.name == "nt" else "gradlew")
    if not gradlew.exists():
        gradlew = REPO_DIR / "games" / "ph" / "android" / ("gradlew.bat" if os.name == "nt" else "gradlew")
    gradle_args = [str(gradlew), "-p", str(android_dir), "--no-daemon", args.task]
    if args.test_suffix:
        gradle_args.append("-PsuiteAppSuffix=.test")
    if args.device_clang:
        gradle_args.append(f"-PsuiteDeviceClang={args.device_clang}")
    if args.sdl_source:
        gradle_args.append(f"-PsuiteSdlSource={args.sdl_source}")
    if args.keystore:
        gradle_args.append(f"-PsuiteKeystore={args.keystore}")
    run(gradle_args)


def main() -> int:
    parser = argparse.ArgumentParser(description="Phantom Tracks Suite build script")
    sub = parser.add_subparsers(dest="command", required=True)

    pc = sub.add_parser("pc", help="Configure and build the PC suite")
    pc.add_argument("--build-dir", default=str(SUITE_DIR / "build" / "pc"))
    pc.add_argument("--config", default="Release")
    pc.add_argument("--generator", default="Ninja")
    pc.add_argument("--clang-dir", default="")
    pc.add_argument("--sdl-source", default="")
    pc.add_argument("--stage-dir", default="")
    pc.add_argument("--tests", action="store_true", default=False)
    pc.add_argument("--with-runtimes", action="store_true", default=False)
    pc.set_defaults(func=cmd_pc)

    andp = sub.add_parser("android", help="Build the Android suite APK")
    andp.add_argument("--task", default="assembleDebug")
    andp.add_argument("--test-suffix", action="store_true", default=False)
    andp.add_argument("--device-clang", default="")
    andp.add_argument("--sdl-source", default="")
    andp.add_argument("--keystore", default="")
    andp.set_defaults(func=cmd_android)

    args = parser.parse_args()
    args.func(args)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
