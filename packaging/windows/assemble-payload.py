#!/usr/bin/env python3
"""Assembles the Windows payload and the Inno Setup file list from a cross build.

windeployqt.exe cannot run here (it needs Windows; it crashes under wine), so the
payload is the explicit set the application actually loads: the executable, Qt's
modules and the plugins it uses, the reviewed QML import manifest
(qml-imports.json), the MinGW runtime DLLs, the pinned mpv DLL, the generated
benchmark clips, shaders, translations and licence material. Every file is copied
by name — no recursive source glob — and the installer list is generated from
what was copied, so the two cannot disagree.

Usage:
  assemble-payload.py --build-dir DIR --qt PREFIX --runtime-dlls DIR \
      --mpv-archive FILE --source DIR --out DIR --iss FILE --version VERSION
"""
import argparse
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys

SYSTEM = {
    "kernel32.dll", "user32.dll", "gdi32.dll", "advapi32.dll", "shell32.dll", "ole32.dll",
    "oleaut32.dll", "comdlg32.dll", "comctl32.dll", "ws2_32.dll", "wsock32.dll", "winmm.dll", "avicap32.dll",
    "imm32.dll", "mpr.dll", "netapi32.dll", "userenv.dll", "version.dll", "uxtheme.dll",
    "shlwapi.dll", "crypt32.dll", "bcrypt.dll", "bcryptprimitives.dll", "ncrypt.dll", "dnsapi.dll", "iphlpapi.dll",
    "secur32.dll", "wldap32.dll", "dbghelp.dll", "psapi.dll", "powrprof.dll", "setupapi.dll",
    "cfgmgr32.dll", "dwmapi.dll", "dwrite.dll", "d3d11.dll", "d3d12.dll", "d3d9.dll", "dxgi.dll", "d2d1.dll",
    "d3dcompiler_47.dll", "opengl32.dll", "vulkan-1.dll", "glu32.dll", "msvcrt.dll", "ucrtbase.dll", "msimg32.dll",
    "winspool.drv", "wtsapi32.dll", "authz.dll", "normaliz.dll", "mscms.dll", "mswsock.dll", "ntdll.dll",
    "kernelbase.dll", "wevtapi.dll", "wintrust.dll", "runtimeobject.dll", "propsys.dll",
    "dcomp.dll", "windowscodecs.dll", "pdh.dll", "hid.dll", "dxva2.dll", "evr.dll", "mf.dll",
    "mfplat.dll", "mfreadwrite.dll", "shcore.dll", "avrt.dll", "oleacc.dll", "gdiplus.dll",
    "dbgeng.dll", "winhttp.dll", "wininet.dll", "wlanapi.dll", "credui.dll", "netutils.dll",
    "srvcli.dll", "samcli.dll", "slc.dll", "tbs.dll", "mgmtapi.dll", "snmpapi.dll",
}

# The benchmark catalogue's five generated clips. They are copied by name into
# benchmarks/ beside the executable, which is where the application looks; a
# missing clip stops packaging instead of leaving a resolution that reports
# "clip not found" after installation. Keep in sync with
# cmake/MikaiBenchmarks.cmake and src/app/dialogs/settings/SettingsBenchmarkTab.cpp.
BENCHMARKS = [
    "480x360.mp4",
    "640x480.mp4",
    "768x576.mp4",
    "1280x720.mp4",
    "1920x1080.mp4",
]
BENCHMARK_SOURCE_DIR = "resources/benchmarks"

PLUGINS = [
    "platforms/qwindows.dll",
    "imageformats/qjpeg.dll",
    "imageformats/qwebp.dll",
    "imageformats/qgif.dll",
    "imageformats/qico.dll",
    "imageformats/qsvg.dll",
    "iconengines/qsvgicon.dll",
    "tls/qschannelbackend.dll",
    "tls/qcertonlybackend.dll",
    "styles/qmodernwindowsstyle.dll",
    "networkinformation/qnetworklistmanager.dll",
]

# The QML engine lives in the app's Qt Quick player, but that import closure is
# invisible to the executable's PE import table. The reviewed manifest names
# every runtime file by Qt-prefix-relative path (qmldir, plugin DLL, style QML);
# it must never be replaced by a recursive SDK copy.
QML_MANIFEST_NAME = "qml-imports.json"
QML_MANIFEST_SCHEMA = "mikai.qt.qml-imports/1"
QML_IMPORT_ROOT = "qml"


def load_qml_imports(manifest_path=None):
    """Return the reviewed manifest's Qt-prefix-relative runtime paths."""
    if manifest_path is None:
        manifest_path = pathlib.Path(__file__).with_name(QML_MANIFEST_NAME)
    manifest = json.loads(pathlib.Path(manifest_path).read_text(encoding="utf-8"))
    if not isinstance(manifest, dict):
        raise ValueError(f"{manifest_path}: QML import manifest must be a JSON object")
    if manifest.get("schema") != QML_MANIFEST_SCHEMA:
        raise ValueError(f"{manifest_path}: unsupported QML import manifest schema")
    qt_version = manifest.get("qtVersion")
    if not isinstance(qt_version, str) or not qt_version.strip():
        raise ValueError(f"{manifest_path}: qtVersion must be a non-empty string")
    files = manifest.get("files")
    if not isinstance(files, list) or not files:
        raise ValueError(f"{manifest_path}: files must be a non-empty list")
    seen = set()
    for entry in files:
        if not isinstance(entry, str) or not entry:
            raise ValueError(f"{manifest_path}: invalid QML import entry {entry!r}")
        path = pathlib.PurePosixPath(entry)
        if (entry != path.as_posix() or path.is_absolute() or "\\" in entry
                or any(part in ("", ".", "..") for part in path.parts)):
            raise ValueError(f"{manifest_path}: unsafe QML import entry {entry!r}")
        if path.parts[0] != QML_IMPORT_ROOT:
            raise ValueError(
                f"{manifest_path}: QML import entry is outside {QML_IMPORT_ROOT}/: {entry}")
        if entry in seen:
            raise ValueError(f"{manifest_path}: duplicate QML import entry {entry}")
        seen.add(entry)
    return files


def copy_qml_imports(qt_root, out, imports):
    """Copy the named QML files; a missing entry stops packaging by name."""
    copied = []
    missing = []
    for relative in imports:
        source = pathlib.Path(qt_root) / relative
        if not source.is_file():
            missing.append(relative)
            continue
        target = pathlib.Path(out) / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
        copied.append(target)
    if missing:
        sys.exit("QML imports missing from the Qt SDK: " + ", ".join(missing))
    return copied


def close_imports(out, search, roots):
    """Copy the complete non-system DLL closure of every deployed PE root.

    QML plugin DLLs and libmpv are not reachable from the executable's import
    table, so they are roots too and their imports are walked in the same pass.
    """
    out = pathlib.Path(out)
    copied = {}
    queue = [str(root) for root in roots
             if pathlib.Path(root).suffix.lower() in (".dll", ".exe")]
    inspected = set()

    def take(name, importer):
        key = name.casefold()
        if key in SYSTEM or key.startswith(("api-ms-win-", "ext-ms-win-")):
            return
        if key in copied:
            return
        source = find(name, search)
        if not source:
            sys.exit(f"unresolved non-system PE import {name} required by {importer}")
        target = out / os.path.basename(source)
        if target.exists():
            if pathlib.Path(source).resolve() != target.resolve():
                if pathlib.Path(source).stat().st_size != target.stat().st_size:
                    sys.exit(f"conflicting deployed dependency {name}: {source}")
                if pathlib.Path(source).read_bytes() != target.read_bytes():
                    sys.exit(f"conflicting deployed dependency {name}: {source}")
        else:
            shutil.copy2(source, target)
        copied[key] = str(target)
        queue.append(str(target))

    while queue:
        image = queue.pop()
        image_key = os.path.normcase(os.path.abspath(image))
        if image_key in inspected:
            continue
        inspected.add(image_key)
        for dependency in imports(image):
            take(dependency, image)
    return copied


def write_qt_conf(out):
    """qt.conf must resolve the deployed qml/ tree, not the developer SDK."""
    (pathlib.Path(out) / "qt.conf").write_text(
        "[Paths]\nPrefix=.\nPlugins=.\nQmlImports=qml\nTranslations=translations\n",
        encoding="utf-8")


def imports(path):
    result = subprocess.run(["objdump", "-p", path], capture_output=True, text=True)
    if result.returncode:
        sys.exit(f"cannot inspect PE imports for {path}: {result.stderr.strip()}")
    return [line.split(":", 1)[1].strip().lower() for line in result.stdout.splitlines()
            if line.strip().startswith("DLL Name:")]


def find(name, directories):
    for directory in directories:
        candidate = os.path.join(directory, name)
        if os.path.exists(candidate):
            return candidate
        try:
            for entry in os.listdir(directory):
                if entry.lower() == name.lower():
                    return os.path.join(directory, entry)
        except OSError:
            pass
    return None


def import_table_symbols(output):
    imports = {}
    in_import_table = False
    found_import_table = False
    current_dll = None
    for line in output.splitlines():
        if line.startswith("The Import Tables"):
            in_import_table = True
            found_import_table = True
            continue
        if in_import_table and line.startswith("The "):
            in_import_table = False
        if not in_import_table:
            continue
        match = re.search(r"DLL Name: (.+)$", line)
        if match:
            current_dll = match.group(1).casefold()
            imports.setdefault(current_dll, set())
            continue
        if current_dll:
            # Binutils prints either "vma Hint/Ord Member-Name" or the newer
            # "vma Ordinal Hint Member-Name". Both are shipped by CI toolchains;
            # silently dropping the older rows bypassed the Qt/runtime ABI gate.
            match = re.match(
                r"^\s*[0-9a-fA-F]+\s+(?:(?:<none>|\d+)\s+)?[0-9a-fA-F]+\s+([^\s]+)(?:\s+\S+)?\s*$", line)
            if match:
                imports[current_dll].add(match.group(1))
    if not found_import_table:
        raise ValueError("objdump output has no PE import table")
    return imports


def export_table_symbols(output):
    exports = set()
    in_export_table = False
    found_export_table = False
    for line in output.splitlines():
        if line.startswith("The Export Tables"):
            in_export_table = True
            found_export_table = True
            continue
        if in_export_table and line.startswith("The "):
            in_export_table = False
        if in_export_table:
            match = re.search(r"\s([^\s]+)$", line)
            if match:
                exports.add(match.group(1))
    if not found_export_table:
        raise ValueError("objdump output has no PE export table")
    return exports


def validate_qt_mingw_runtime(payload):
    payload = pathlib.Path(payload)
    for name in ("libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"):
        if not (payload / name).is_file():
            sys.exit(f"deployed Qt compiler runtime is missing: {payload / name}")

    qt_core = payload / "Qt6Core.dll"
    if not qt_core.is_file():
        sys.exit(f"deployed Qt core library is missing: {qt_core}")
    core_output = subprocess.run(
        ["objdump", "-p", str(qt_core)], capture_output=True, text=True, check=True).stdout
    if "__cxa_call_terminate" in import_table_symbols(core_output).get(
            "libstdc++-6.dll".casefold(), set()):
        runtime = payload / "libstdc++-6.dll"
        runtime_output = subprocess.run(
            ["objdump", "-p", str(runtime)], capture_output=True, text=True, check=True).stdout
        if "__cxa_call_terminate" not in export_table_symbols(runtime_output):
            sys.exit(
                "Qt6Core.dll imports __cxa_call_terminate from libstdc++-6.dll, "
                "but the deployed runtime does not export it")

    # Verify every imported symbol of every deployed PE binary against the
    # export table of its corresponding deployed DLL so an older runtime DLL
    # can never cause an "Entry Point Not Found" crash on Windows.
    dll_map = {p.name.casefold(): p for p in payload.rglob("*.dll")}
    export_cache = {}
    pe_files = sorted(list(payload.rglob("*.exe")) + list(payload.rglob("*.dll")))
    missing_entries = []
    for pe in pe_files:
        out = subprocess.run(
            ["objdump", "-p", str(pe)], capture_output=True, text=True, check=True).stdout
        try:
            pe_imports = import_table_symbols(out)
        except ValueError:
            continue
        for dll_name, symbols in pe_imports.items():
            if dll_name not in dll_map:
                continue
            if dll_name not in export_cache:
                dll_out = subprocess.run(
                    ["objdump", "-p", str(dll_map[dll_name])],
                    capture_output=True, text=True, check=True).stdout
                try:
                    export_cache[dll_name] = export_table_symbols(dll_out)
                except ValueError:
                    export_cache[dll_name] = set()
            missing = sorted(sym for sym in symbols if sym not in export_cache[dll_name])
            if missing:
                missing_entries.append(
                    f"{pe.relative_to(payload)} -> {dll_name}: {', '.join(missing[:8])}")
    if missing_entries:
        sys.exit(
            "Deployed PE import/export mismatch (would fail with Entry Point Not Found):\n  "
            + "\n  ".join(missing_entries))


def copy_benchmarks(source, out):
    """Copy the benchmark clips by name; an incomplete set is a packaging error."""
    original = source / BENCHMARK_SOURCE_DIR
    if not original.is_dir():
        sys.exit(f'benchmark clip directory is missing: {original}')
    target = out / "benchmarks"
    target.mkdir(exist_ok=True)
    for name in BENCHMARKS:
        clip = original / name
        if not clip.is_file():
            sys.exit(f'benchmark clip is missing from the source tree: {clip}')
        if clip.stat().st_size == 0:
            sys.exit(f'benchmark clip is empty: {clip}')
        shutil.copy2(clip, target / name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=pathlib.Path, required=True)
    parser.add_argument("--qt", type=pathlib.Path, required=True)
    parser.add_argument("--runtime-dlls", type=pathlib.Path, required=True)
    parser.add_argument("--mpv-archive", type=pathlib.Path, required=True)
    parser.add_argument("--source", type=pathlib.Path, required=True)
    parser.add_argument("--out", type=pathlib.Path, required=True)
    parser.add_argument("--iss", type=pathlib.Path, required=True)
    parser.add_argument("--version", required=True)
    args = parser.parse_args()

    executable = args.build_dir / f"mikai.exe-{args.version}"
    if not executable.is_file():
        sys.exit(f"cross build did not produce {executable}")

    if args.out.exists():
        shutil.rmtree(args.out)
    args.out.mkdir(parents=True)

    # Prefer the compiler toolchain's runtime DLLs (--runtime-dlls) over the
    # Qt SDK's bundled MinGW runtime so symbols from newer GCC / mingw-w64
    # (e.g. pthread_cond_timedwait64, _ZSt15__get_once_callv) are always present.
    search = [str(args.runtime_dlls), str(args.qt / "bin"), str(args.qt)]

    app = args.out / "mikai.exe"
    shutil.copy2(executable, app)

    runtime_roots = [app]
    missing = []
    for relative in PLUGINS:
        source = args.qt / "plugins" / relative
        if not source.is_file():
            missing.append(relative)
            continue
        target = args.out / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
        runtime_roots.append(target)
    if missing:
        sys.exit(f"Qt plugins missing from the SDK: {missing}")

    runtime_roots.extend(copy_qml_imports(
        args.qt, args.out, load_qml_imports()))
    extract = args.out.parent / "_mpv-extract"
    if extract.exists():
        shutil.rmtree(extract)
    subprocess.run(["7z", "x", "-y", "-bso0", "-bsp0", str(args.mpv_archive),
                    f"-o{extract}"], check=True)
    dlls = list(extract.rglob("libmpv-2.dll"))
    if len(dlls) != 1:
        sys.exit(f"pinned archive must contain exactly one libmpv-2.dll (found {len(dlls)})")
    (args.out / "mpv").mkdir(exist_ok=True)
    mpv_dll = args.out / "mpv" / "libmpv-2.dll"
    shutil.copy2(dlls[0], mpv_dll)
    detector = dlls[0].with_name("ajn-mvtools.dll")
    if not detector.is_file():
        sys.exit("pinned mpv archive is missing ajn-mvtools.dll")
    staged_detector = args.out / "mpv" / detector.name
    shutil.copy2(detector, staged_detector)
    for name in ("LICENSE", "UPSTREAM.md"):
        notice = extract / "licenses" / "mvtools" / name
        if not notice.is_file():
            sys.exit(f"pinned mpv archive is missing mvtools notice: {name}")
        destination = args.out / "licenses" / "mvtools" / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(notice, destination)
    search.append(str(extract))
    runtime_roots.extend((mpv_dll, staged_detector))
    close_imports(args.out, search, runtime_roots)
    validate_qt_mingw_runtime(args.out)
    shutil.rmtree(extract)

    staged_shaders = args.build_dir / "shaders"
    if not staged_shaders.is_dir():
        staged_shaders = args.source / "shaders"
    shutil.copytree(staged_shaders, args.out / "shaders")
    copy_benchmarks(args.source, args.out)
    (args.out / "translations").mkdir(exist_ok=True)
    for name in ("qt_uk.qm", "qtbase_uk.qm"):
        source = args.qt / "translations" / name
        if source.is_file():
            shutil.copy2(source, args.out / "translations" / name)
    built_translation = args.build_dir / "mikai_uk.qm"
    if built_translation.is_file():
        shutil.copy2(built_translation, args.out / "translations" / "mikai_uk.qm")

    shutil.copy2(args.source / "LICENSE", args.out / "LICENSE")
    shutil.copy2(args.source / "packaging/third-party.json", args.out / "third-party.json")
    shutil.copytree(args.source / "packaging/licenses", args.out / "licenses", dirs_exist_ok=True)
    write_qt_conf(args.out)
    (args.out / "run.bat").write_bytes(b'@echo off\r\nstart "" "%~dp0mikai.exe" %*\r\n')
    revision = subprocess.run(["git", "-C", str(args.source), "rev-parse", "--short", "HEAD"],
                              capture_output=True, text=True).stdout.strip()
    (args.out / "VERSION").write_text(f"{revision}\n", encoding="utf-8")

    payload = sorted(
        path.relative_to(args.out).as_posix()
        for path in args.out.rglob("*") if path.is_file())
    lines = []
    for relative in payload:
        destination = "{app}"
        if "/" in relative:
            directory = relative.rsplit("/", 1)[0].replace("/", "\\")
            destination = "{app}\\" + directory
        lines.append(f'Source: "{{#StageDir}}\\{relative.replace("/", chr(92))}"; '
                     f'DestDir: "{destination}"; Flags: ignoreversion')
    lines.sort()
    args.iss.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"files: {len(payload)}")
    print(f"installer list: {args.iss}")


if __name__ == "__main__":
    main()
