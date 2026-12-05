#!/usr/bin/env python3
"""Build and check one standalone Leaf core without original game resources."""

import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
RUST = "1.99.1"
NDK = "30.0.16248370"
PLUGIN = "whitealbum2-Android"
PRODUCER = f"shinki-emu-{PLUGIN}"
TARGETS = {
    "x86_64-pc-windows-msvc": ("windows-2022", "Windows"),
    "x86_64-unknown-linux-gnu": ("ubuntu-24.04", "Linux"),
    "aarch64-apple-darwin": ("macos-15", "Darwin"),
    "x86_64-apple-darwin": ("macos-15-intel", "Darwin"),
    "aarch64-linux-android": ("ubuntu-24.04", "Linux"),
    "x86_64-linux-android": ("ubuntu-24.04", "Linux"),
}
LINUX_BUILD = "build-essential cmake ninja-build pkg-config nasm yasm autoconf automake autoconf-archive libtool-bin patchelf"
LINUX_SDL = "libasound2-dev libpulse-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libwayland-dev libxkbcommon-dev libegl1-mesa-dev libgl1-mesa-dev libgles2-mesa-dev libudev-dev"
MAC_BUILD = "nasm yasm ninja pkgconf autoconf automake autoconf-archive libtool"


def run(args, *, env=None, stdout=None):
    return subprocess.run(args, cwd=ROOT, env=env, stdout=stdout, check=True)


def persist(name, value):
    if path := os.environ.get("GITHUB_ENV"):
        with open(path, "a", encoding="utf-8") as stream:
            stream.write(f"{name}={value}\n")


def setup_windows(env, ci):
    if not all(env.get(key) for key in ("VCTOOLSINSTALLDIR", "VCTOOLSREDISTDIR", "INCLUDE", "LIB")):
        vswhere = Path(env["PROGRAMFILES(X86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        install = subprocess.check_output([
            vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath",
        ], encoding="utf-8").strip()
        if not install:
            raise RuntimeError("MSVC x64 build tools not found")
        script = Path(install) / "Common7/Tools/VsDevCmd.bat"
        output = subprocess.check_output(
            f'cmd.exe /d /u /s /c "call "{script}" -no_logo -arch=x64 -host_arch=x64 >nul && set"',
            cwd=ROOT, encoding="utf-16-le",
        )
        for line in output.splitlines():
            name, separator, value = line.partition("=")
            if name and separator:
                env[name.upper()] = value
    redist = env.get("VCTOOLSREDISTDIR")
    if not redist or not (Path(redist) / "x64").is_dir():
        raise RuntimeError("MSVC x64 redistributables not found")
    persist("VCToolsRedistDir", redist)
    if ci and not shutil.which("nasm", path=env.get("PATH")):
        run(["choco", "install", "nasm", "--version=3.02", "-y", "--no-progress"], env=env)
        env["PATH"] = os.pathsep.join((str(Path(env["PROGRAMFILES"]) / "NASM"), env["PATH"]))


def setup_android(target, env, ci):
    sdk = env.get("ANDROID_HOME") or env.get("ANDROID_SDK_ROOT")
    ndk = env.get("ANDROID_NDK_HOME") or env.get("ANDROID_NDK_ROOT")
    if ci:
        if not sdk:
            raise RuntimeError("Android SDK root is missing")
        sdk = Path(sdk)
        sdkmanager = sdk / "cmdline-tools/latest/bin/sdkmanager"
        with subprocess.Popen(["yes"], stdout=subprocess.PIPE) as answers:
            try:
                subprocess.run([sdkmanager, f"--sdk_root={sdk}", "--licenses"],
                               cwd=ROOT, stdin=answers.stdout, check=True)
            finally:
                answers.terminate()
        run([sdkmanager, f"--sdk_root={sdk}", "--channel=0", f"ndk;{NDK}"])
        ndk = sdk / "ndk" / NDK
    elif not ndk and sdk:
        ndk = Path(sdk) / "ndk" / NDK
    if not ndk:
        raise RuntimeError(f"set ANDROID_NDK_HOME to Android NDK {NDK}")
    ndk = Path(ndk).resolve()
    props = dict(line.split("=", 1) for line in (ndk / "source.properties").read_text().splitlines() if "=" in line)
    if next((v.strip() for k, v in props.items() if k.strip() == "Pkg.Revision"), None) != NDK:
        raise RuntimeError(f"expected Android NDK {NDK} at {ndk}")
    compiler = ndk / "toolchains/llvm/prebuilt/linux-x86_64/bin"
    linker = compiler / f"{target}28-clang"
    readelf = compiler / "llvm-readelf"
    if not (linker.is_file() and readelf.is_file()):
        raise RuntimeError(f"missing Android compiler tools in {compiler}")
    env.update(ANDROID_NDK_HOME=str(ndk), ANDROID_NDK_ROOT=str(ndk))
    env[f"CARGO_TARGET_{target.upper().replace('-', '_')}_LINKER"] = str(linker)
    persist("ANDROID_NDK_HOME", ndk)
    return readelf


def prepare(target, out):
    env = {key.upper() if os.name == "nt" else key: value for key, value in os.environ.items()}
    ci = env.get("GITHUB_ACTIONS") == "true"
    host = platform.system()
    machine = {"AMD64": "x86_64", "arm64": "aarch64"}.get(platform.machine(), platform.machine())
    android = target.endswith("-linux-android")
    expected = "x86_64" if android else target.split("-", 1)[0]
    if host != TARGETS[target][1] or machine != expected:
        raise RuntimeError(f"{target} requires a {TARGETS[target][1]} {expected} runner")
    work = Path(env.get("RUNNER_TEMP", out)) / "shinki-leaf"
    env.setdefault("CARGO_TARGET_DIR", str(work / "target"))
    env.setdefault("SHINKI_EMU_WORK_ROOT", str(work / "native"))
    env.setdefault("CMAKE_GENERATOR", "Ninja")
    if host == "Windows":
        setup_windows(env, ci)
    elif host == "Darwin":
        env.setdefault("MACOSX_DEPLOYMENT_TARGET", "13.0")
        if ci:
            run(["brew", "install", *MAC_BUILD.split()])
    elif ci:
        run(["sudo", "apt-get", "update"])
        run(["sudo", "apt-get", "install", "-y", "--no-install-recommends", *LINUX_BUILD.split(),
             *([] if android else LINUX_SDL.split())])
    toolchain = RUST if ci else env.get("RUSTUP_TOOLCHAIN", RUST)
    if ci:
        run(["rustup", "toolchain", "install", toolchain, "--profile", "minimal", "--no-self-update"])
    env["RUSTUP_TOOLCHAIN"] = toolchain
    run(["rustup", "target", "add", "--toolchain", toolchain, target], env=env)
    persist("RUSTUP_TOOLCHAIN", toolchain)
    return env, setup_android(target, env, ci) if android else None


def cargo_reports(path, target):
    build_dirs = []
    runtime_dirs = set()
    success = False
    with path.open(encoding="utf-8") as stream:
        for line in stream:
            message = json.loads(line)
            if message["reason"] == "build-finished":
                success = message["success"]
            if message["reason"] != "build-script-executed":
                continue
            out_dir = Path(message["out_dir"])
            native = out_dir / "native-inputs.json"
            if native.is_file():
                inputs = json.loads(native.read_text(encoding="utf-8"))
                runtime_dirs.update(Path(p).parent for p in inputs["runtime"])
            report = out_dir / "core-build.json"
            if report.is_file():
                data = json.loads(report.read_text(encoding="utf-8"))
                if data["plugin_id"] == PLUGIN:
                    build_dirs.append((data, out_dir / "native"))
    if not success or len(build_dirs) != 1:
        raise RuntimeError("expected one successful Cargo build with one Leaf build manifest")
    (data, native_build), = build_dirs
    library = Path(data["native_library"])
    if data["target"] != target or data["artifact_kind"] != "native-shared" or not library.is_absolute() or not library.is_file():
        raise RuntimeError(f"invalid Leaf build report: {data}")
    return library.resolve(), native_build, sorted(runtime_dirs)


def check_android(readelf, target, library, env):
    text = subprocess.check_output([readelf, "-W", "-h", "-l", "--dyn-syms", library], env=env, text=True)
    lines = [line.strip() for line in text.splitlines()]
    machine = "AArch64" if target.startswith("aarch64-") else "X86-64"
    if not any(line.startswith("Machine:") and machine in line for line in lines):
        raise RuntimeError(f"wrong Android ELF machine: {library}")
    loads = [line.split() for line in lines if line.startswith("LOAD ")]
    if not loads or any(int(line[-1], 16) < 16384 for line in loads):
        raise RuntimeError(f"expected Android ELF LOAD alignment of at least 16 KiB: {library}")
    if not any(line.endswith(" shinki_emu_query") and " GLOBAL " in line and " UND " not in line for line in lines):
        raise RuntimeError(f"missing Android query export: {library}")
    print(f"Verified {machine} ELF layout and query export (no Android execution)")


def check_desktop(library, native_build, runtime_dirs, out, env):
    run(["cmake", "--build", native_build, "--config", "Release", "--target",
         "leaf_query_test", "leaf_title_logo_test", "leaf_voice_test"], env=env)
    windows = platform.system() == "Windows"
    suffix = ".exe" if windows else ""
    # Tests share one stable location with both single- and multi-config Ninja.
    tests = native_build / "tests"
    run([tests / f"leaf_title_logo_test{suffix}"], env=env)
    run([tests / f"leaf_voice_test{suffix}", out / "voices.json"], env=env)
    probe = [tests / f"leaf_query_test{suffix}", library]
    if windows:
        probe.extend(runtime_dirs)
    else:
        key = "DYLD_LIBRARY_PATH" if platform.system() == "Darwin" else "LD_LIBRARY_PATH"
        roots = [str(p) for p in runtime_dirs]
        if env.get(key):
            roots.append(env[key])
        env = env | {key: os.pathsep.join(roots)}
    result = subprocess.check_output(probe, cwd=ROOT, env=env, encoding="utf-8")
    display_name, plugin_id, family_id = result.splitlines()
    runtime = json.loads((ROOT / ".shinki/runtime.json").read_text(encoding="utf-8"))
    if runtime != {
        "display_name": display_name,
        "android_context": "optional",
        "implementations": [{"plugin_id": plugin_id, "family_id": family_id}],
    }:
        raise RuntimeError("Leaf runtime declaration differs from the native ABI descriptor")
    print("PASS native ABI v3 and runtime descriptor (no game opened)")


def main():
    if sys.argv[1:] == ["--github-matrix"]:
        print("targets=" + json.dumps(list(TARGETS), separators=(",", ":")))
        print("matrix=" + json.dumps({"include": [
            {"target": target, "runner": runner} for target, (runner, _) in TARGETS.items()
        ]}, separators=(",", ":")))
        return
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", required=True, choices=TARGETS)
    parser.add_argument("--mode", required=True, choices=("standalone",))
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    receipt = out / "cargo.jsonl"
    if receipt.exists():
        parser.error(f"build receipt already exists: {receipt}")
    env, readelf = prepare(args.target, out)
    temporary = out / "cargo.jsonl.tmp"
    try:
        with temporary.open("xb") as stream:
            run(["cargo", "build", "--locked", "--release", "--lib", "--target", args.target,
                 "--manifest-path", "shinki/Cargo.toml", "-p", PRODUCER, "--message-format=json"],
                env=env, stdout=stream)
    except subprocess.CalledProcessError:
        sys.stderr.write(temporary.read_text(encoding="utf-8"))
        raise
    library, native_build, runtime_dirs = cargo_reports(temporary, args.target)
    if readelf:
        check_android(readelf, args.target, library, env)
    else:
        check_desktop(library, native_build, runtime_dirs, out, env)
    temporary.rename(receipt)


if __name__ == "__main__":
    main()
