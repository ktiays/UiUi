#!/usr/bin/env python3
# Created by ktiays on 2026/11/11.
# Copyright (c) 2026 ktiays. All rights reserved.
"""Unit tests for script/web/build.py."""

import contextlib
import gzip
import http.client
import io
import os
import socket
import sys
import tempfile
import threading
import unittest
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "resources"))
import build as web_build  # noqa: E402
import build_resources  # noqa: E402


def populate_sdk(ipr):
    emsdk = ipr / "External/emsdk"
    (emsdk / "upstream/emscripten/cmake/Modules/Platform").mkdir(parents=True, exist_ok=True)
    (emsdk / ".emscripten").write_text("LLVM_ROOT = ''\n", encoding="utf-8")
    (emsdk / "upstream/emscripten/emcc.py").write_text("# stub\n", encoding="utf-8")
    toolchain = emsdk / "upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"
    toolchain.write_text("# toolchain\n", encoding="utf-8")
    dawn = ipr / "External/emdawnwebgpu/emdawnwebgpu_pkg"
    dawn.mkdir(parents=True, exist_ok=True)
    (dawn / "emdawnwebgpu.port.py").write_text("# port\n", encoding="utf-8")
    return toolchain


def write_cache(build_dir, root, ipr, toolchain, build_type="Release", backend="webgpu"):
    build_dir.mkdir(parents=True, exist_ok=True)
    (build_dir / "build.ninja").write_text("# ninja\n", encoding="utf-8")
    (build_dir / "CMakeCache.txt").write_text(
        "\n".join([
            f"CMAKE_BUILD_TYPE:STRING={build_type}",
            "CMAKE_CXX_FLAGS_RELEASE:STRING=-Os -DNDEBUG",
            f"CMAKE_TOOLCHAIN_FILE:UNINITIALIZED={toolchain}",
            f"UIUI_IPR_SOURCE_DIR:PATH={ipr}",
            "UIUI_BUILD_WEB:BOOL=ON",
            f"IPR_WEBGPU:BOOL={'ON' if backend == 'webgpu' else 'OFF'}",
            f"IPR_WEBGL:BOOL={'ON' if backend == 'webgl' else 'OFF'}",
            f"CMAKE_HOME_DIRECTORY:INTERNAL={root}",
        ]) + "\n",
        encoding="utf-8",
    )


class LoopbackDummyServer:
    server_name = "localhost"
    server_port = 8780


def request_handler(directory, method, path, build_state=None, extra_headers=None):
    client_sock, server_sock = socket.socketpair()
    try:
        done = threading.Event()

        def handle():
            try:
                with contextlib.redirect_stderr(io.StringIO()):
                    web_build.Handler(
                        server_sock,
                        ("127.0.0.1", 0),
                        LoopbackDummyServer(),
                        directory=str(directory),
                        build_state=build_state,
                    )
            finally:
                try:
                    server_sock.shutdown(socket.SHUT_WR)
                except OSError:
                    pass
                server_sock.close()
                done.set()

        worker = threading.Thread(target=handle, daemon=True)
        worker.start()
        header_lines = ["Host: 127.0.0.1:8780", "Connection: close"]
        for name, value in (extra_headers or {}).items():
            header_lines.append(f"{name}: {value}")
        request_bytes = f"{method} {path} HTTP/1.1\r\n" + "\r\n".join(header_lines) + "\r\n\r\n"
        client_sock.sendall(request_bytes.encode("ascii"))
        response = http.client.HTTPResponse(client_sock)
        response.begin()
        body = response.read()
        done.wait(timeout=2.0)
        return response.status, response.headers, body
    finally:
        client_sock.close()


class WebBuildScriptTests(unittest.TestCase):
    def test_skips_cmake_configure_when_cache_and_ninja_file_match(self):
        with tempfile.TemporaryDirectory() as workspace:
            base = Path(workspace)
            root = base / "UiUi"
            ipr = base / "IPR"
            build_dir = root / ".build/Web"
            root.mkdir()
            (ipr / "Scripts").mkdir(parents=True)
            ipr.mkdir(parents=True, exist_ok=True)
            (ipr / "CMakeLists.txt").write_text("# ipr\n", encoding="utf-8")
            toolchain = populate_sdk(ipr)
            write_cache(build_dir, root, ipr, toolchain, build_type="Release")

            commands = []

            def fake_runner(arguments, environment=None, cwd=None):
                commands.append([str(item) for item in arguments])
                return 0

            with contextlib.redirect_stdout(io.StringIO()):
                code = web_build.build_gallery(
                    build_dir,
                    ipr,
                    environment={},
                    debug=False,
                    reconfigure=False,
                    root=root,
                    runner=fake_runner,
                )
            self.assertEqual(code, 0)
            self.assertEqual(commands, [["cmake", "--build", str(build_dir), "--target", "KitGalleryWeb"]])

    def test_reconfigures_when_build_type_differs_or_toolchain_moved(self):
        with tempfile.TemporaryDirectory() as workspace:
            base = Path(workspace)
            root = base / "UiUi"
            ipr = base / "IPR"
            build_dir = root / ".build/Web"
            root.mkdir()
            ipr.mkdir()
            toolchain = populate_sdk(ipr)
            write_cache(build_dir, root, ipr, base / "OldIPR/Emscripten.cmake", build_type="Release")
            (build_dir / "CMakeFiles").mkdir()
            (build_dir / "CMakeFiles/marker").write_text("stale", encoding="utf-8")

            commands = []

            def fake_runner(arguments, environment=None, cwd=None):
                commands.append([str(item) for item in arguments])
                return 0

            with contextlib.redirect_stdout(io.StringIO()):
                code = web_build.build_gallery(
                    build_dir,
                    ipr,
                    environment={},
                    debug=True,
                    reconfigure=False,
                    root=root,
                    runner=fake_runner,
                )
            self.assertEqual(code, 0)
            self.assertEqual(len(commands), 2)
            self.assertEqual(commands[0][:3], ["cmake", "-S", str(root)])
            self.assertIn("-DCMAKE_BUILD_TYPE=Debug", commands[0])
            self.assertFalse((build_dir / "CMakeFiles/marker").exists())

    def test_auto_fetches_missing_emsdk_and_dawn_port(self):
        with tempfile.TemporaryDirectory() as workspace:
            ipr = Path(workspace) / "IPR"
            (ipr / "Scripts").mkdir(parents=True)
            ipr.mkdir(parents=True, exist_ok=True)
            (ipr / "CMakeLists.txt").write_text("# ipr\n", encoding="utf-8")
            (ipr / "Scripts/fetch-emsdk.py").write_text("# fetch emsdk\n", encoding="utf-8")
            (ipr / "Scripts/fetch-dawn.py").write_text("# fetch dawn\n", encoding="utf-8")

            calls = []

            def fake_runner(arguments, environment=None, cwd=None):
                calls.append((arguments[1], cwd))
                populate_sdk(ipr)
                return 0

            with contextlib.redirect_stderr(io.StringIO()):
                self.assertIsNone(web_build.ensure_sdk(ipr, allow_fetch=False, runner=fake_runner))
            self.assertEqual(calls, [])

            with contextlib.redirect_stdout(io.StringIO()):
                environment = web_build.ensure_sdk(ipr, allow_fetch=True, runner=fake_runner)
            self.assertIsNotNone(environment)
            self.assertEqual(calls[0], ("Scripts/fetch-emsdk.py", ipr))
            self.assertIn("EM_CONFIG", environment)

    def test_auto_fetches_missing_default_ipr_checkout(self):
        with tempfile.TemporaryDirectory() as workspace:
            root = Path(workspace) / "UiUi"
            (root / "script").mkdir(parents=True)
            (root / "script/fetch_ipr.py").write_text("# fetch ipr\n", encoding="utf-8")
            ipr = root / "External/IPR"

            calls = []

            def fake_runner(arguments, environment=None, cwd=None):
                calls.append(([str(item) for item in arguments], cwd))
                (ipr / "Scripts").mkdir(parents=True, exist_ok=True)
                (ipr / "CMakeLists.txt").write_text("# ipr\n", encoding="utf-8")
                populate_sdk(ipr)
                return 0

            with contextlib.redirect_stderr(io.StringIO()):
                self.assertIsNone(web_build.ensure_sdk(ipr, allow_fetch=False, runner=fake_runner, root=root))
            self.assertEqual(calls, [])

            with contextlib.redirect_stdout(io.StringIO()):
                environment = web_build.ensure_sdk(ipr, allow_fetch=True, runner=fake_runner, root=root)
            self.assertIsNotNone(environment)
            self.assertEqual(calls[0][0][1], str(root / "script/fetch_ipr.py"))
            self.assertIn("EM_CONFIG", environment)

    def test_handler_serves_gallery_at_root_and_preserves_direct_routes(self):
        with tempfile.TemporaryDirectory() as directory:
            build_dir = Path(directory)
            html = b"<!doctype html><html><body>KitGallery</body></html>"
            wasm = b"\x00asm\x01\x00\x00\x00" + b"\x00" * 256
            wasm_file = build_dir / "KitGalleryWeb.wasm"
            (build_dir / "KitGalleryWeb.html").write_bytes(html)
            wasm_file.write_bytes(wasm)

            for route in ("/", "/?component=Tab%20Bar", "/KitGalleryWeb.html"):
                status, headers, body = request_handler(build_dir, "GET", route)
                self.assertEqual(status, 200)
                self.assertEqual(headers.get("Cache-Control"), "no-cache")
                self.assertIsNotNone(headers.get("ETag"))
                self.assertEqual(body, html)

            status, headers, body = request_handler(build_dir, "GET", "/KitGalleryWeb.wasm")
            self.assertEqual(status, 200)
            self.assertEqual(headers.get("Content-Type"), "application/wasm")
            self.assertEqual(headers.get("Cache-Control"), "no-cache")
            etag = headers.get("ETag")
            self.assertIsNotNone(etag)
            self.assertEqual(body, wasm)

            status, headers, body = request_handler(
                build_dir, "GET", "/KitGalleryWeb.wasm", extra_headers={"If-None-Match": etag}
            )
            self.assertEqual(status, 304)
            self.assertEqual(body, b"")

            status, headers, gz_body = request_handler(
                build_dir, "GET", "/KitGalleryWeb.wasm", extra_headers={"Accept-Encoding": "gzip"}
            )
            self.assertEqual(status, 200)
            self.assertEqual(headers.get("Content-Encoding"), "gzip")
            self.assertNotEqual(headers.get("ETag"), etag)
            self.assertEqual(gzip.decompress(gz_body), wasm)

            wasm_file.write_bytes(wasm + b"\x01")
            status, headers, body = request_handler(
                build_dir, "GET", "/KitGalleryWeb.wasm", extra_headers={"If-None-Match": etag}
            )
            self.assertEqual(status, 200)
            self.assertNotEqual(headers.get("ETag"), etag)
            self.assertEqual(body, wasm + b"\x01")

    def test_watched_handler_injects_reload_script_and_reports_build_version(self):
        with tempfile.TemporaryDirectory() as directory:
            build_dir = Path(directory)
            original = b"<!doctype html><html><body>Gallery</body></html>"
            html_file = build_dir / "KitGalleryWeb.html"
            html_file.write_bytes(original)
            state = web_build.BuildState()

            status, headers, body = request_handler(build_dir, "GET", "/", build_state=state)
            self.assertEqual(status, 200)
            self.assertEqual(headers.get("Cache-Control"), "no-cache")
            self.assertEqual(int(headers["Content-Length"]), len(body))
            self.assertIn(b"/__version", body)
            self.assertEqual(html_file.read_bytes(), original)
            watched_etag = headers.get("ETag")

            status, version_headers, version_body = request_handler(
                build_dir, "GET", "/__version", build_state=state
            )
            self.assertEqual(status, 200)
            self.assertEqual(version_headers.get("Cache-Control"), "no-store")
            self.assertEqual(version_body, b"1")

            state.advance()
            status, _, version_body = request_handler(build_dir, "GET", "/__version", build_state=state)
            self.assertEqual(status, 200)
            self.assertEqual(version_body, b"2")

            status, headers, _ = request_handler(
                build_dir, "GET", "/", build_state=state, extra_headers={"If-None-Match": watched_etag}
            )
            self.assertEqual(status, 200)
            self.assertNotEqual(headers.get("ETag"), watched_etag)

    def test_watch_sources_detects_edits_and_ignores_hidden_and_swap_files(self):
        with tempfile.TemporaryDirectory() as directory:
            source_dir = Path(directory) / "Source"
            source_dir.mkdir()
            tracked = source_dir / "View.cpp"
            tracked.write_text("int v = 1;\n", encoding="utf-8")

            stop_event = threading.Event()
            observed = []
            triggered = threading.Event()

            def rebuild(changes):
                observed.append(changes)
                triggered.set()
                stop_event.set()

            watcher = threading.Thread(
                target=web_build.watch_sources,
                args=([source_dir], stop_event, rebuild),
                kwargs={"poll_interval": 0.02, "settle_interval": 0.01},
                daemon=True,
            )
            watcher.start()
            try:
                (source_dir / ".DS_Store").write_bytes(b"ignored")
                (source_dir / "View.cpp.swp").write_bytes(b"ignored")
                self.assertFalse(triggered.wait(timeout=0.08))

                tracked.write_text("int v = 22;\n", encoding="utf-8")
                self.assertTrue(triggered.wait(timeout=1.0))
            finally:
                stop_event.set()
                watcher.join(timeout=1.0)

            self.assertEqual(observed, [[str(tracked)]])

    def test_cli_flags_allow_run_web_wrapper_overrides(self):
        parsed = web_build.parse_arguments(["--serve", "--watch", "--no-watch", "--port", "8780", "--port", "9000"])
        self.assertTrue(parsed.serve)
        self.assertFalse(parsed.watch)
        self.assertEqual(parsed.port, 9000)

        build_only = web_build.parse_arguments(["--serve", "--watch", "--build-only"])
        self.assertTrue(build_only.build_only)
        self.assertEqual(build_only.backend, "both")

        webgl_only = web_build.parse_arguments(["--backend", "webgl"])
        self.assertEqual(webgl_only.backend, "webgl")

    def test_webgl_backend_configures_without_dawn_and_stages_dual_artifacts(self):
        with tempfile.TemporaryDirectory() as workspace:
            base = Path(workspace)
            root = base / "UiUi"
            ipr = base / "IPR"
            (root / "KitGallery/Web").mkdir(parents=True)
            (root / "KitGallery/Web/shell.html").write_text(
                '<script>var B={webgpu:@UIUI_WEB_HAS_WEBGPU@,webgl:@UIUI_WEB_HAS_WEBGL@};'
                'var A={webgpu:"KitGalleryWebGPU.js",webgl:"KitGalleryWebGL.js"};</script>\n',
                encoding="utf-8",
            )
            ipr.mkdir(parents=True, exist_ok=True)
            (ipr / "CMakeLists.txt").write_text("# ipr\n", encoding="utf-8")
            emsdk = ipr / "External/emsdk"
            (emsdk / "upstream/emscripten/cmake/Modules/Platform").mkdir(parents=True, exist_ok=True)
            (emsdk / ".emscripten").write_text("LLVM_ROOT = ''\n", encoding="utf-8")
            (emsdk / "upstream/emscripten/emcc.py").write_text("# stub\n", encoding="utf-8")
            toolchain = emsdk / "upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"
            toolchain.write_text("# toolchain\n", encoding="utf-8")

            # WebGL-only SDK check does not require Dawn emdawnwebgpu.
            environment = web_build.ensure_sdk(ipr, allow_fetch=False, needs_webgpu=False)
            self.assertIsNotNone(environment)
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertIsNone(web_build.ensure_sdk(ipr, allow_fetch=False, needs_webgpu=True))

            webgl_dir = root / ".build/Web/webgl"
            commands = []

            def fake_runner(arguments, environment=None, cwd=None):
                commands.append([str(item) for item in arguments])
                return 0

            with contextlib.redirect_stdout(io.StringIO()):
                code = web_build.build_gallery(
                    webgl_dir,
                    ipr,
                    environment={},
                    debug=False,
                    reconfigure=False,
                    backend="webgl",
                    root=root,
                    runner=fake_runner,
                )
            self.assertEqual(code, 0)
            self.assertIn("-DIPR_WEBGL=ON", commands[0])
            self.assertIn("-DIPR_WEBGPU=OFF", commands[0])

            # Stage both WebGPU and WebGL 2 artifacts together and verify stamping and distribution.
            webgpu_dir = root / ".build/Web/webgpu"
            webgpu_dir.mkdir(parents=True)
            webgl_dir.mkdir(parents=True, exist_ok=True)
            (webgpu_dir / "KitGalleryWebGPU.js").write_text('locateFile("KitGalleryWebGPU.wasm")', encoding="utf-8")
            (webgpu_dir / "KitGalleryWebGPU.wasm").write_bytes(b"\x00asm\x01\x00\x00\x00gpu")
            (webgl_dir / "KitGalleryWebGL.js").write_text('locateFile("KitGalleryWebGL.wasm")', encoding="utf-8")
            (webgl_dir / "KitGalleryWebGL.wasm").write_bytes(b"\x00asm\x01\x00\x00\x00gl")

            stage_dir = root / ".build/Web"
            (stage_dir / "KitGalleryWeb.js").write_text("legacy", encoding="utf-8")
            (stage_dir / "KitGalleryWeb.wasm").write_bytes(b"\x00asm")
            with contextlib.redirect_stdout(io.StringIO()):
                web_build.stage_backends(stage_dir, webgpu_dir=webgpu_dir, webgl_dir=webgl_dir, root=root)
            self.assertFalse((stage_dir / "KitGalleryWeb.js").exists())
            self.assertFalse((stage_dir / "KitGalleryWeb.wasm").exists())

            staged_html = (stage_dir / "KitGalleryWeb.html").read_text(encoding="utf-8")
            self.assertIn("webgpu:true,webgl:true", staged_html)
            self.assertIn('"KitGalleryWebGPU.js?v=', staged_html)
            self.assertIn('"KitGalleryWebGL.js?v=', staged_html)
            self.assertIn('locateFile("KitGalleryWebGPU.wasm?v=', (stage_dir / "KitGalleryWebGPU.js").read_text(encoding="utf-8"))
            self.assertIn('locateFile("KitGalleryWebGL.wasm?v=', (stage_dir / "KitGalleryWebGL.js").read_text(encoding="utf-8"))

            dist_dir = base / "dist"
            with contextlib.redirect_stdout(io.StringIO()):
                web_build.stage_distribution(stage_dir, dist_dir)
            self.assertTrue((dist_dir / "index.html").is_file())
            self.assertTrue((dist_dir / "KitGalleryWebGPU.js").is_file())
            self.assertTrue((dist_dir / "KitGalleryWebGPU.wasm").is_file())
            self.assertTrue((dist_dir / "KitGalleryWebGL.js").is_file())
            self.assertTrue((dist_dir / "KitGalleryWebGL.wasm").is_file())

    def test_stamp_asset_versions_adds_content_hashes_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as directory:
            build_dir = Path(directory)
            html_file = build_dir / "KitGalleryWeb.html"
            js_file = build_dir / "KitGalleryWeb.js"
            wasm_file = build_dir / "KitGalleryWeb.wasm"

            html_file.write_text("<html><body><script async src=KitGalleryWeb.js></script></body></html>\n", encoding="utf-8")
            js_file.write_text('function findWasmBinary(){return locateFile("KitGalleryWeb.wasm")}\n', encoding="utf-8")
            wasm_file.write_bytes(b"\x00asm\x01\x00\x00\x00")

            web_build.stamp_asset_versions(html_file)
            first_js = js_file.read_text(encoding="utf-8")
            first_html = html_file.read_text(encoding="utf-8")
            self.assertIn('locateFile("KitGalleryWeb.wasm?v=', first_js)
            self.assertIn('src="KitGalleryWeb.js?v=', first_html)

            # Re-stamping unchanged files keeps identical hashes.
            web_build.stamp_asset_versions(html_file)
            self.assertEqual(js_file.read_text(encoding="utf-8"), first_js)
            self.assertEqual(html_file.read_text(encoding="utf-8"), first_html)

            # Updating .wasm updates BOTH the .wasm query hash and the outer .js query hash!
            wasm_file.write_bytes(b"\x00asm\x01\x00\x00\x00\x00")
            web_build.stamp_asset_versions(html_file)
            self.assertNotEqual(js_file.read_text(encoding="utf-8"), first_js)
            self.assertNotEqual(html_file.read_text(encoding="utf-8"), first_html)

    def test_stage_distribution_copies_artifacts_and_removes_stale_files(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            build_dir = base / "build"
            dist_dir = base / "dist"
            build_dir.mkdir()
            dist_dir.mkdir()
            (dist_dir / "stale.txt").write_text("stale", encoding="utf-8")

            (build_dir / "KitGalleryWeb.html").write_text("<html>ok</html>", encoding="utf-8")
            (build_dir / "KitGalleryWeb.js").write_text("var Module={};", encoding="utf-8")
            (build_dir / "KitGalleryWeb.wasm").write_bytes(b"\x00asm\x01\x00\x00\x00")

            with contextlib.redirect_stdout(io.StringIO()):
                web_build.stage_distribution(build_dir, dist_dir)

            self.assertEqual((dist_dir / "index.html").read_text(encoding="utf-8"), "<html>ok</html>")
            self.assertTrue((dist_dir / "KitGalleryWeb.js").is_file())
            self.assertTrue((dist_dir / "KitGalleryWeb.wasm").is_file())
            self.assertFalse((dist_dir / "stale.txt").exists())

    def test_referenced_symbol_scanner_ignores_comments(self):
        source = (
            '// Image::systemNamed("unused.line.comment")\n'
            '/* Image::systemNamed("unused.block.comment") */\n'
            'auto used = Image::systemNamed("chevron.forward");\n'
        )
        literals = build_resources.string_literals_in_source(source)
        self.assertIn("chevron.forward", literals)
        self.assertNotIn("unused.line.comment", literals)
        self.assertNotIn("unused.block.comment", literals)


if __name__ == "__main__":
    unittest.main()
