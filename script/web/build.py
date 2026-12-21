#!/usr/bin/env python3
# Created by ktiays on 2026/11/10.
# Copyright (c) 2026 ktiays. All rights reserved.
"""Builds KitGallery for the browser (UiUi over IPR's WebGPU and/or WebGL 2 backends) and optionally serves it.

    ./script/run_web.sh [--backend {both,webgpu,webgl}] [--debug] [--port 8780] [--no-watch] [--open]
    python3 script/web/build.py [--backend {both,webgpu,webgl}] [--debug] [--serve] [--watch] [--port 8780] [--ipr External/IPR] [--build-dir DIR]

The build resolves IPR in UiUi's ignored External/IPR directory by default (fetching it automatically with
`script/fetch_ipr.py` unless `--no-fetch` is passed, or using `--ipr` / `UIUI_IPR_SOURCE_DIR`). It then uses
the Emscripten SDK (and Dawn's emdawnwebgpu port when building WebGPU) in IPR's ignored External/ directory,
running IPR's `Scripts/fetch-emsdk.py` and `Scripts/fetch-dawn.py` automatically when missing (unless
`--no-fetch` is passed). As IPR's own browser build does, it puts the SDK's tools first on
PATH and points EM_CONFIG at the SDK's configuration for the build's processes only: no emsdk_env script,
shell profile or ~/.emscripten is involved. CMake configuration is skipped when the build directory's cache
already matches (`--reconfigure` forces it). CMake, Ninja and Python are the host's tools.

Each backend compiles into its own separate `.js` and `.wasm` artifact (`KitGalleryWebGPU` and
`KitGalleryWebGL`) in `<build-dir>/webgpu` and `<build-dir>/webgl` and is staged alongside the unified
`KitGalleryWeb.html` loader in `<build-dir>` (.build/Web, or .build/Web-Debug with --debug). Open
http://127.0.0.1:<port>/ (append `?backend=webgl` or `?backend=webgpu` to force a backend).
"""
import argparse
import functools
import gzip
import hashlib
import http.server
import os
import re
import shutil
import subprocess
import sys
import threading
import urllib.parse
import webbrowser
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent

IGNORED_SUFFIXES = ("~", ".swp", ".tmp", ".pyc")

RELOAD_SCRIPT = (
    '<script>(function(){var version=null;function poll(){if(document.hidden)return;'
    'fetch("/__version",{cache:"no-store"}).then(function(r){return r.ok?r.text():null})'
    '.then(function(v){if(!v)return;if(version===null)version=v;else if(v!==version)location.reload()})'
    '.catch(function(){})}poll();setInterval(poll,1000);'
    'document.addEventListener("visibilitychange",poll)})();</script>'
)


def first(directory, pattern):
    matches = sorted(directory.glob(pattern))
    return matches[-1] if matches else None


def sdk_environment(emsdk):
    """The environment of IPR's SDK, as `emsdk_env` would set it for one process."""
    config = emsdk / ".emscripten"
    emscripten = emsdk / "upstream/emscripten"
    if not config.is_file() or not (emscripten / "emcc.py").is_file():
        return None
    environment = dict(os.environ)
    environment["EMSDK"] = str(emsdk)
    environment["EM_CONFIG"] = str(config)
    # Never fall back to a user-level cache or configuration.
    environment.pop("EM_CACHE", None)
    paths = [str(emsdk), str(emscripten)]
    node = first(emsdk, "node/*/bin/node")
    if node:
        environment["EMSDK_NODE"] = str(node)
        paths.append(str(node.parent))
    python = first(emsdk, "python/*/bin/python3")
    if python:
        environment["EMSDK_PYTHON"] = str(python)
        paths.append(str(python.parent))
        certificates = first(emsdk, "python/*/lib/python3*/site-packages/certifi/cacert.pem")
        if certificates:
            environment["SSL_CERT_FILE"] = str(certificates)
    environment["PATH"] = os.pathsep.join(paths + [environment.get("PATH", "")])
    return environment


def run(arguments, environment=None, cwd=None):
    command = " ".join(str(argument) for argument in arguments)
    prefix = f"(cd {cwd} && {command})" if cwd is not None else command
    print(f"+ {prefix}", flush=True)
    return subprocess.run(
        [str(argument) for argument in arguments],
        env=environment,
        cwd=str(cwd) if cwd is not None else None,
    ).returncode


def ensure_sdk(ipr, allow_fetch=True, needs_webgpu=True, runner=run, root=ROOT):
    """Returns the Emscripten environment for `ipr`, fetching IPR and SDK components if permitted."""
    default_ipr = (Path(root) / "External/IPR").resolve()
    if not (ipr / "CMakeLists.txt").is_file():
        fetch_ipr = Path(root) / "script/fetch_ipr.py"
        if allow_fetch and ipr.resolve() == default_ipr and fetch_ipr.is_file():
            print(f"Fetching IPR into {ipr}...", flush=True)
            if runner([sys.executable, str(fetch_ipr), "--dest", str(ipr)], cwd=root) != 0:
                return None
        if not (ipr / "CMakeLists.txt").is_file():
            print(
                f"IPR checkout not found at {ipr}; run `python3 script/fetch_ipr.py`, pass --ipr, or set UIUI_IPR_SOURCE_DIR",
                file=sys.stderr,
            )
            return None
    emsdk = ipr / "External/emsdk"
    environment = sdk_environment(emsdk)
    if environment is None:
        fetch_emsdk = ipr / "Scripts/fetch-emsdk.py"
        if allow_fetch and fetch_emsdk.is_file():
            print(f"Fetching the Emscripten SDK into {emsdk}...", flush=True)
            if runner([sys.executable, "Scripts/fetch-emsdk.py"], cwd=ipr) != 0:
                return None
            environment = sdk_environment(emsdk)
        if environment is None:
            print(
                f"the Emscripten SDK is not installed in {emsdk}; run `python3 Scripts/fetch-emsdk.py` in IPR",
                file=sys.stderr,
            )
            return None
    if needs_webgpu:
        dawn_port = ipr / "External/emdawnwebgpu/emdawnwebgpu_pkg/emdawnwebgpu.port.py"
        if not dawn_port.is_file():
            fetch_dawn = ipr / "Scripts/fetch-dawn.py"
            if allow_fetch and fetch_dawn.is_file():
                print(f"Fetching the emdawnwebgpu port into {ipr / 'External/emdawnwebgpu'}...", flush=True)
                if runner([sys.executable, "Scripts/fetch-dawn.py"], cwd=ipr) != 0:
                    return None
            if not dawn_port.is_file():
                print(
                    f"the emdawnwebgpu port is missing in {ipr}; run `python3 Scripts/fetch-dawn.py` in IPR or pass `--backend webgl`",
                    file=sys.stderr,
                )
                return None
    return environment


def read_cmake_cache(cache_path):
    entries = {}
    try:
        lines = cache_path.read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError:
        return entries
    for line in lines:
        if not line or line.startswith("#") or line.startswith("//"):
            continue
        separator = line.find("=")
        if separator <= 0:
            continue
        key = line[:separator].split(":", 1)[0]
        entries[key] = line[separator + 1:]
    return entries


def same_path(first_path, second_path):
    if not first_path or not second_path:
        return False
    try:
        return Path(first_path).resolve() == Path(second_path).resolve()
    except OSError:
        return False


BACKEND_ARTIFACTS = {
    "webgpu": "KitGalleryWebGPU",
    "webgl": "KitGalleryWebGL",
}


def is_configured(build, build_type, ipr, toolchain, backend="webgpu", root=ROOT):
    cache_path = build / "CMakeCache.txt"
    if not cache_path.is_file():
        return False
    if not (build / "build.ninja").is_file() and not (build / "Makefile").is_file():
        return False
    cache = read_cmake_cache(cache_path)
    if cache.get("CMAKE_BUILD_TYPE") != build_type:
        return False
    if build_type == "Release" and cache.get("CMAKE_CXX_FLAGS_RELEASE") != "-Os -DNDEBUG":
        return False
    if cache.get("UIUI_BUILD_WEB") != "ON":
        return False
    if backend == "webgl":
        if cache.get("IPR_WEBGL") != "ON" or cache.get("IPR_WEBGPU") == "ON":
            return False
    else:
        if cache.get("IPR_WEBGPU") != "ON" or cache.get("IPR_WEBGL") == "ON":
            return False
    node_executable = cache.get("NODE_JS_EXECUTABLE")
    if node_executable and not Path(node_executable).is_file():
        return False
    return (
        same_path(cache.get("CMAKE_HOME_DIRECTORY"), root)
        and same_path(cache.get("UIUI_IPR_SOURCE_DIR"), ipr)
        and same_path(cache.get("CMAKE_TOOLCHAIN_FILE"), toolchain)
    )


def clear_stale_cache_if_incompatible(build, toolchain, root=ROOT):
    cache_path = build / "CMakeCache.txt"
    if not cache_path.is_file():
        return
    has_build_file = (build / "build.ninja").is_file() or (build / "Makefile").is_file()
    cache = read_cmake_cache(cache_path)
    source_matches = same_path(cache.get("CMAKE_HOME_DIRECTORY"), root)
    toolchain_matches = same_path(cache.get("CMAKE_TOOLCHAIN_FILE"), toolchain)
    if has_build_file and source_matches and toolchain_matches:
        return
    cache_path.unlink(missing_ok=True)
    cmake_files = build / "CMakeFiles"
    if cmake_files.is_dir():
        shutil.rmtree(cmake_files)


def _stamp_single_artifact(html_text, directory, stem):
    js_path = directory / f"{stem}.js"
    wasm_path = directory / f"{stem}.wasm"
    if not js_path.is_file() or not wasm_path.is_file():
        return html_text, False
    wasm_hash = hashlib.sha256(wasm_path.read_bytes()).hexdigest()[:12]
    js_text = js_path.read_text(encoding="utf-8")
    updated_js, wasm_count = re.subn(
        rf'(["\']){re.escape(stem)}\.wasm(?:\?v=[0-9a-f]+)?\1',
        rf"\g<1>{stem}.wasm?v={wasm_hash}\g<1>",
        js_text,
    )
    if wasm_count == 0:
        raise RuntimeError(f"could not locate {stem}.wasm reference in {js_path}")
    if updated_js != js_text:
        js_path.write_text(updated_js, encoding="utf-8")

    js_hash = hashlib.sha256(js_path.read_bytes()).hexdigest()[:12]
    updated_html, js_count = re.subn(
        rf'(["\']){re.escape(stem)}\.js(?:\?v=[0-9a-f]+)?\1',
        rf'\g<1>{stem}.js?v={js_hash}\g<1>',
        html_text,
    )
    if js_count == 0:
        updated_html, js_count = re.subn(
            rf'src=(?:"{re.escape(stem)}\.js(?:\?v=[0-9a-f]+)?"|\'{re.escape(stem)}\.js(?:\?v=[0-9a-f]+)?\'|{re.escape(stem)}\.js(?:\?v=[0-9a-f]+)?)',
            f'src="{stem}.js?v={js_hash}"',
            html_text,
        )
    if js_count == 0:
        raise RuntimeError(f"could not locate {stem}.js reference in HTML")
    return updated_html, True


def stamp_asset_versions(html_path):
    """Appends SHA-256 content hashes (?v=...) to the generated .js and .wasm URLs so browsers and
    CDNs never pair a cached script with a newer WebAssembly binary (or vice versa)."""
    html_path = Path(html_path)
    if not html_path.is_file():
        return
    directory = html_path.parent
    html_text = html_path.read_text(encoding="utf-8")
    updated_html = html_text
    stamped_any = False
    for stem in ("KitGalleryWebGPU", "KitGalleryWebGL"):
        updated_html, stamped = _stamp_single_artifact(updated_html, directory, stem)
        stamped_any = stamped_any or stamped
    if not stamped_any and html_path.stem not in ("KitGalleryWebGPU", "KitGalleryWebGL"):
        updated_html, _ = _stamp_single_artifact(updated_html, directory, html_path.stem)
    if updated_html != html_text:
        html_path.write_text(updated_html, encoding="utf-8")


def stage_backends(stage_dir, webgpu_dir=None, webgl_dir=None, root=ROOT):
    """Stages the built WebGPU and/or WebGL 2 artifacts beside the unified KitGalleryWeb.html loader."""
    stage_dir = Path(stage_dir)
    stage_dir.mkdir(parents=True, exist_ok=True)
    for suffix in (".js", ".wasm"):
        (stage_dir / f"KitGalleryWeb{suffix}").unlink(missing_ok=True)
    has_webgpu = False
    has_webgl = False
    for backend, source_dir in (("webgpu", webgpu_dir), ("webgl", webgl_dir)):
        stem = BACKEND_ARTIFACTS[backend]
        if source_dir is None:
            for suffix in (".js", ".wasm"):
                (stage_dir / f"{stem}{suffix}").unlink(missing_ok=True)
            continue
        source_dir = Path(source_dir)
        for suffix in (".js", ".wasm"):
            artifact = source_dir / f"{stem}{suffix}"
            if not artifact.is_file():
                raise FileNotFoundError(f"missing built artifact: {artifact}")
            shutil.copy2(artifact, stage_dir / f"{stem}{suffix}")
        if backend == "webgpu":
            has_webgpu = True
        else:
            has_webgl = True
    shell_path = Path(root) / "KitGallery/Web/shell.html"
    shell = shell_path.read_text(encoding="utf-8")
    shell = shell.replace("@UIUI_WEB_HAS_WEBGPU@", "true" if has_webgpu else "false")
    shell = shell.replace("@UIUI_WEB_HAS_WEBGL@", "true" if has_webgl else "false")
    html_path = stage_dir / "KitGalleryWeb.html"
    html_path.write_text(shell, encoding="utf-8")
    stamp_asset_versions(html_path)
    print(f"Staged {html_path}", flush=True)


def stage_distribution(build, dist_dir):
    """Copies only the deployable static assets (index.html and built .js/.wasm artifacts) into
    `dist_dir`, removing stale generated files."""
    build = Path(build)
    dist_dir = Path(dist_dir)
    html_src = build / "KitGalleryWeb.html"
    if not html_src.is_file():
        raise FileNotFoundError(f"missing built artifact: {html_src}")
    artifacts = []
    for stem in ("KitGalleryWebGPU", "KitGalleryWebGL", "KitGalleryWeb"):
        js_src = build / f"{stem}.js"
        wasm_src = build / f"{stem}.wasm"
        if js_src.is_file() or wasm_src.is_file():
            if not js_src.is_file():
                raise FileNotFoundError(f"missing built artifact: {js_src}")
            if not wasm_src.is_file():
                raise FileNotFoundError(f"missing built artifact: {wasm_src}")
            artifacts.extend((js_src, wasm_src))
    if not artifacts:
        raise FileNotFoundError(f"missing built .js/.wasm artifacts in {build}")
    dist_dir.mkdir(parents=True, exist_ok=True)
    preserved = {"index.html"} | {path.name for path in artifacts}
    for existing in list(dist_dir.iterdir()):
        if existing.name in preserved:
            continue
        if existing.is_dir() and not existing.is_symlink():
            shutil.rmtree(existing)
        else:
            existing.unlink()
    shutil.copy2(html_src, dist_dir / "index.html")
    for artifact in artifacts:
        shutil.copy2(artifact, dist_dir / artifact.name)
    print(f"Staged {dist_dir}", flush=True)


def build_gallery(build, ipr, environment, debug=False, reconfigure=False, backend="webgpu", root=ROOT, runner=run):
    build_type = "Debug" if debug else "Release"
    toolchain = ipr / "External/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"
    if reconfigure or not is_configured(build, build_type, ipr, toolchain, backend=backend, root=root):
        clear_stale_cache_if_incompatible(build, toolchain, root=root)
        configure = [
            "cmake", "-S", root, "-B", build,
            f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
            f"-DCMAKE_BUILD_TYPE={build_type}",
            "-DCMAKE_CXX_FLAGS_RELEASE=-Os -DNDEBUG",
            f"-DUIUI_IPR_SOURCE_DIR={ipr}",
            f"-DIPR_WEBGPU={'ON' if backend == 'webgpu' else 'OFF'}",
            f"-DIPR_WEBGL={'ON' if backend == 'webgl' else 'OFF'}",
            "-DUIUI_BUILD_TESTS=OFF",
            "-DUIUI_BUILD_WEB=ON",
        ]
        if shutil.which("ninja") and not (build / "CMakeCache.txt").exists():
            configure[5:5] = ["-G", "Ninja"]
        if runner(configure, environment) != 0:
            return 1
    compile_command = ["cmake", "--build", build, "--target", "KitGalleryWeb"]
    if (build / "Makefile").is_file() and not (build / "build.ninja").is_file():
        compile_command.extend(["--parallel", str(os.cpu_count() or 8)])
    if runner(compile_command, environment) != 0:
        return 1
    stamp_asset_versions(build / "KitGalleryWeb.html")
    print(f"Built {build / 'KitGalleryWeb.html'} ({backend})", flush=True)
    return 0


class BuildState:
    def __init__(self):
        self._lock = threading.Lock()
        self._version = 1

    @property
    def version(self):
        with self._lock:
            return self._version

    def advance(self):
        with self._lock:
            self._version += 1
            return self._version


def watched_roots(root, ipr):
    candidates = [
        root / "CMakeLists.txt",
        root / "cmake",
        root / "include",
        root / "Source",
        root / "Typeset",
        root / "Platform/Web",
        root / "Resources",
        root / "script/resources",
        root / "KitGallery/Web",
        root / "KitGallery/Darwin/KitGallery",
        root / "KitGallery/Darwin/KitGalleryIOS/Gallery",
        ipr / "CMakeLists.txt",
        ipr / "cmake",
        ipr / "include",
        ipr / "Source",
    ]
    return [path for path in candidates if path.exists()]


def should_ignore_name(name):
    return name.startswith(".") or name == "__pycache__" or name.endswith(IGNORED_SUFFIXES)


def scan_tree(directory, snapshot, excluded=None):
    try:
        entries = list(os.scandir(directory))
    except OSError:
        return
    for entry in entries:
        if should_ignore_name(entry.name):
            continue
        try:
            entry_path = Path(entry.path)
            if excluded is not None and entry_path.resolve() == excluded:
                continue
            if entry.is_dir(follow_symlinks=False):
                scan_tree(entry.path, snapshot, excluded=excluded)
            elif entry.is_file(follow_symlinks=False):
                stat = entry.stat(follow_symlinks=False)
                snapshot[entry.path] = (stat.st_mtime_ns, stat.st_size)
        except OSError:
            continue


def source_snapshot(roots, excluded=None):
    resolved_excluded = excluded.resolve() if excluded is not None and excluded.exists() else None
    snapshot = {}
    for target in roots:
        path = Path(target)
        if should_ignore_name(path.name):
            continue
        try:
            if path.is_file():
                stat = path.stat()
                snapshot[str(path)] = (stat.st_mtime_ns, stat.st_size)
            elif path.is_dir():
                scan_tree(path, snapshot, excluded=resolved_excluded)
        except OSError:
            continue
    return snapshot


def changed_paths(previous, current):
    changed = [path for path, state in current.items() if previous.get(path) != state]
    changed.extend(path for path in previous if path not in current)
    return sorted(changed)


def format_changes(paths, root, ipr):
    labels = []
    for raw_path in paths[:3]:
        candidate = Path(raw_path)
        rendered = None
        for base, prefix in ((root, ""), (ipr, "IPR/")):
            try:
                rendered = prefix + str(candidate.relative_to(base))
                break
            except ValueError:
                continue
        labels.append(rendered or str(candidate))
    summary = ", ".join(labels)
    if len(paths) > 3:
        summary += f" (+{len(paths) - 3} more)"
    return summary


def watch_sources(roots, stop_event, rebuild, excluded=None, poll_interval=0.6, settle_interval=0.15):
    previous = source_snapshot(roots, excluded=excluded)
    while not stop_event.wait(poll_interval):
        current = source_snapshot(roots, excluded=excluded)
        changes = changed_paths(previous, current)
        if not changes:
            continue
        if settle_interval > 0 and stop_event.wait(settle_interval):
            return
        current = source_snapshot(roots, excluded=excluded)
        changes = changed_paths(previous, current)
        if not changes:
            continue
        previous = current
        rebuild(changes)


COMPRESSIBLE_SUFFIXES = (".html", ".js", ".wasm", ".json", ".css", ".svg")
_GZIP_CACHE = {}
_GZIP_CACHE_LOCK = threading.Lock()


def _accepts_gzip(accept_encoding):
    if not accept_encoding:
        return False
    for item in accept_encoding.split(","):
        parts = [part.strip() for part in item.split(";")]
        if parts[0].lower() in ("gzip", "x-gzip"):
            for parameter in parts[1:]:
                if parameter.lower().startswith("q="):
                    try:
                        if float(parameter[2:]) <= 0:
                            return False
                    except ValueError:
                        pass
            return True
    return False


def _etag_matches(if_none_match, etag):
    if not if_none_match:
        return False
    candidates = [item.strip() for item in if_none_match.split(",")]
    return "*" in candidates or etag in candidates


def _gzip_bytes_for_file(file_path, stat_result):
    key = (str(file_path), stat_result.st_mtime_ns, stat_result.st_size)
    with _GZIP_CACHE_LOCK:
        cached = _GZIP_CACHE.get(key)
    if cached is not None:
        return cached
    compressed = gzip.compress(file_path.read_bytes(), compresslevel=1)
    with _GZIP_CACHE_LOCK:
        if len(_GZIP_CACHE) >= 8:
            _GZIP_CACHE.clear()
        _GZIP_CACHE[key] = compressed
    return compressed


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".wasm": "application/wasm",
        ".js": "text/javascript",
    }

    def __init__(self, *args, build_state=None, **kwargs):
        self.build_state = build_state
        self._cache_control = "no-cache"
        super().__init__(*args, **kwargs)

    def end_headers(self):
        # Static assets use `no-cache` with strong ETags so rebuilds revalidate immediately while
        # browsers retain cached bytes and compiled WebAssembly code across unchanged reloads.
        self.send_header("Cache-Control", self._cache_control)
        super().end_headers()

    def log_message(self, format_string, *args):
        if urllib.parse.urlsplit(self.path).path == "/__version":
            return
        super().log_message(format_string, *args)

    def translate_path(self, path):
        if urllib.parse.urlsplit(path).path == "/":
            return str(Path(self.directory) / "KitGalleryWeb.html")
        return super().translate_path(path)

    def _send_revalidated_payload(self, content_type, etag_base, body_provider, compressible, send_body):
        use_gzip = compressible and _accepts_gzip(self.headers.get("Accept-Encoding"))
        etag = f'"{etag_base}{"-gzip" if use_gzip else ""}"'
        if _etag_matches(self.headers.get("If-None-Match"), etag):
            self.send_response(304)
            self.send_header("ETag", etag)
            if compressible:
                self.send_header("Vary", "Accept-Encoding")
            self.end_headers()
            return
        payload = body_provider(use_gzip)
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("ETag", etag)
        if compressible:
            self.send_header("Vary", "Accept-Encoding")
        if use_gzip:
            self.send_header("Content-Encoding", "gzip")
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        if send_body:
            self.wfile.write(payload)

    def _serve_watched_route(self, send_body):
        if self.build_state is None:
            return False
        request_path = urllib.parse.urlsplit(self.path).path
        if request_path == "/__version":
            self._cache_control = "no-store"
            payload = str(self.build_state.version).encode("ascii")
            self.send_response(200)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            if send_body:
                self.wfile.write(payload)
            return True
        if request_path in ("/", "/KitGalleryWeb.html"):
            html_path = Path(self.directory) / "KitGalleryWeb.html"
            try:
                stat_result = html_path.stat()
            except OSError:
                return False
            if not html_path.is_file():
                return False
            version = self.build_state.version
            etag_base = f"{stat_result.st_mtime_ns:x}-{stat_result.st_size:x}-w{version}"

            def load_watched_html(use_gzip):
                content = html_path.read_bytes()
                injection = RELOAD_SCRIPT.encode("utf-8")
                if b"</body>" in content:
                    content = content.replace(b"</body>", injection + b"</body>", 1)
                else:
                    content += injection
                return gzip.compress(content, compresslevel=1) if use_gzip else content

            self._send_revalidated_payload(
                "text/html; charset=utf-8",
                etag_base,
                load_watched_html,
                compressible=True,
                send_body=send_body,
            )
            return True
        return False

    def _serve_static_file(self, send_body):
        resolved = Path(self.translate_path(self.path))
        try:
            if not resolved.is_file():
                return False
            stat_result = resolved.stat()
        except OSError:
            return False
        compressible = resolved.suffix.lower() in COMPRESSIBLE_SUFFIXES
        etag_base = f"{stat_result.st_mtime_ns:x}-{stat_result.st_size:x}"

        def load_static(use_gzip):
            if use_gzip:
                return _gzip_bytes_for_file(resolved, stat_result)
            return resolved.read_bytes()

        self._send_revalidated_payload(
            self.guess_type(str(resolved)),
            etag_base,
            load_static,
            compressible=compressible,
            send_body=send_body,
        )
        return True

    def do_GET(self):
        if self._serve_watched_route(send_body=True):
            return
        if self._serve_static_file(send_body=True):
            return
        super().do_GET()

    def do_HEAD(self):
        if self._serve_watched_route(send_body=False):
            return
        if self._serve_static_file(send_body=False):
            return
        super().do_HEAD()


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True


def serve(directory, port, build_state=None, open_browser=False):
    url = f"http://127.0.0.1:{port}/"
    handler = functools.partial(Handler, directory=str(directory), build_state=build_state)
    try:
        server = Server(("0.0.0.0", port), handler)
    except OSError as error:
        detail = error.strerror or str(error)
        print(
            f"cannot listen on 0.0.0.0:{port}: {detail} (pass --port to choose another port)",
            file=sys.stderr,
        )
        return 1
    with server:
        suffix = " (watching sources for changes)" if build_state is not None else ""
        print(f"Serving {directory}{suffix} on 0.0.0.0:{port}\nOpen {url} (Ctrl-C stops)", flush=True)
        if open_browser:
            webbrowser.open(url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            print(flush=True)
    return 0


def parse_arguments(argv=None):
    default_ipr = os.environ.get("UIUI_IPR_SOURCE_DIR") or str(ROOT / "External/IPR")
    default_port = int(os.environ.get("UIUI_WEB_PORT", "8780"))
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--backend",
        choices=("both", "webgpu", "webgl"),
        default="both",
        help="which IPR browser backend(s) to build (default: both)",
    )
    parser.add_argument("--debug", action="store_true", help="a Debug build (IPR_DEBUG, -O0) instead of Release")
    parser.add_argument("--serve", action="store_true", help="serve the build directory after building")
    parser.add_argument("--serve-only", action="store_true", help="serve the existing build without building")
    parser.add_argument("--build-only", action="store_true", help="build and exit without serving or watching")
    parser.add_argument(
        "--watch",
        action=argparse.BooleanOptionalAction,
        default=False,
        help="watch UiUi and IPR sources while serving and rebuild on changes",
    )
    parser.add_argument("--open", action="store_true", help="open the served page in the default browser")
    parser.add_argument(
        "--reconfigure",
        action="store_true",
        help="run CMake configuration even when the build directory is already configured",
    )
    parser.add_argument(
        "--no-fetch",
        action="store_true",
        help="do not run IPR's SDK fetch scripts when Emscripten or emdawnwebgpu is missing",
    )
    parser.add_argument("--port", type=int, default=default_port, help="the port --serve listens on (default 8780)")
    parser.add_argument("--ipr", default=default_ipr, help="the IPR checkout (default External/IPR)")
    parser.add_argument("--build-dir", help="the build directory (default .build/Web or .build/Web-Debug)")
    parser.add_argument("--dist", help="stage clean deployable assets (index.html, .js, .wasm) into this directory")
    parser.add_argument("--stamp", help=argparse.SUPPRESS)
    return parser.parse_args(argv)


def main(argv=None):
    arguments = parse_arguments(argv)
    if arguments.stamp:
        stamp_asset_versions(arguments.stamp)
        return 0
    default_name = "Web-Debug" if arguments.debug else "Web"
    build = Path(arguments.build_dir) if arguments.build_dir else ROOT / ".build" / default_name
    build = build if build.is_absolute() else ROOT / build

    if arguments.serve_only:
        if not (build / "KitGalleryWeb.html").is_file():
            print(f"no build in {build}; run without --serve-only first", file=sys.stderr)
            return 1
        return serve(build, arguments.port, open_browser=arguments.open)

    ipr = Path(arguments.ipr).resolve()
    needs_webgpu = arguments.backend in ("both", "webgpu")
    needs_webgl = arguments.backend in ("both", "webgl")
    environment = ensure_sdk(ipr, allow_fetch=not arguments.no_fetch, needs_webgpu=needs_webgpu)
    if environment is None:
        return 1

    webgpu_build = build / "webgpu" if needs_webgpu else None
    webgl_build = build / "webgl" if needs_webgl else None

    def build_selected(reconfigure=False):
        if webgpu_build is not None:
            if build_gallery(
                webgpu_build,
                ipr,
                environment,
                debug=arguments.debug,
                reconfigure=reconfigure,
                backend="webgpu",
            ) != 0:
                return 1
        if webgl_build is not None:
            if build_gallery(
                webgl_build,
                ipr,
                environment,
                debug=arguments.debug,
                reconfigure=reconfigure,
                backend="webgl",
            ) != 0:
                return 1
        stage_backends(build, webgpu_dir=webgpu_build, webgl_dir=webgl_build)
        return 0

    if build_selected(reconfigure=arguments.reconfigure) != 0:
        return 1
    if arguments.dist:
        dist = Path(arguments.dist)
        dist = dist if dist.is_absolute() else ROOT / dist
        stage_distribution(build, dist)

    should_watch = arguments.watch and not arguments.build_only
    should_serve = (arguments.serve or should_watch) and not arguments.build_only
    if not should_serve:
        return 0

    stop_event = threading.Event()
    build_state = None
    watcher = None
    if should_watch:
        build_state = BuildState()
        roots = watched_roots(ROOT, ipr)

        def rebuild(changes):
            print(f"\n[watch] Rebuilding ({format_changes(changes, ROOT, ipr)})...", flush=True)
            if build_selected(reconfigure=False) == 0:
                build_state.advance()
            else:
                print("[watch] Build failed; waiting for changes...", file=sys.stderr, flush=True)

        watcher = threading.Thread(
            target=watch_sources,
            args=(roots, stop_event, rebuild),
            kwargs={"excluded": build},
            daemon=True,
        )
        watcher.start()

    try:
        return serve(build, arguments.port, build_state=build_state, open_browser=arguments.open)
    finally:
        stop_event.set()
        if watcher is not None:
            watcher.join(timeout=1.0)


if __name__ == "__main__":
    sys.exit(main())
