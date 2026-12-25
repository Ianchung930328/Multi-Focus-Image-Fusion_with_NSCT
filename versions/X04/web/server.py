"""Serve the studio on loopback and run the existing Windows fusion engine."""

import argparse
import base64
import binascii
import json
import hashlib
import struct
import subprocess
import tempfile
import threading
import webbrowser
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


WEB = Path(__file__).resolve().parent
ROOT = WEB.parent
ENGINE = ROOT / "bin" / "mfif_studio.exe"
PAGE = WEB / "index.html"
MAX_PIXELS = 4_194_304
MAX_BODY = 52 * 1024 * 1024
RUN_SLOT = threading.Lock()
PROTOCOL = "cpp-x04-v1"


def engine_identity():
    return {"protocol": PROTOCOL, "method": "C_G_W111_X04",
            "package_root": str(ROOT), "executable": str(ENGINE),
            "sha256": hashlib.sha256(ENGINE.read_bytes()).hexdigest()}



def read_png(encoded):
    if not isinstance(encoded, str):
        raise ValueError("請選擇兩張輸入圖。")
    try:
        image = base64.b64decode(encoded, validate=True)
    except binascii.Error as error:
        raise ValueError("PNG 影像資料格式錯誤。") from error
    if len(image) < 33 or image[:16] != b"\x89PNG\r\n\x1a\n\x00\x00\x00\x0dIHDR":
        raise ValueError("無法讀取 PNG 影像。")
    width, height, depth = struct.unpack(">IIB", image[16:25])
    if min(width, height) < 8 or width * height > MAX_PIXELS or depth != 8:
        raise ValueError("每張影像至少 8 × 8、最多 4,194,304 像素，並使用 8 位元色深。")
    return image, (width, height)


def run_fusion(request):
    if not isinstance(request, dict):
        raise ValueError("請選擇兩張輸入圖。")
    if any(key not in ("a", "b") for key in request):
        raise ValueError("融合僅接受 A/B。")
    a, size_a = read_png(request.get("a"))
    b, size_b = read_png(request.get("b"))
    if size_a != size_b:
        raise ValueError("近焦圖與遠焦圖的尺寸必須相同。")

    with tempfile.TemporaryDirectory(prefix="mfif-web-") as temp:
        run_dir = Path(temp)
        near = run_dir / "near.png"
        far = run_dir / "far.png"
        near.write_bytes(a)
        far.write_bytes(b)
        result = subprocess.run(
            [str(ENGINE), str(near), str(far), "--out", str(run_dir), "--nogui"],
            cwd=ROOT,
            capture_output=True,
            timeout=300,
            creationflags=subprocess.CREATE_NO_WINDOW,
        )
        if result.returncode:
            error = result.stderr.decode("utf-8", errors="replace").strip()
            if "two source regions" in error:
                raise ValueError("決策圖沒有可區分的前、背景區域。")
            print(error or f"MFIF Studio exited with code {result.returncode}.", flush=True)
            raise RuntimeError("融合程式無法處理這組影像。")

        outputs = {}
        for name, filename in (
            ("fused", "fused.png"),
            ("fg", "foreground_mask.png"),
            ("bg", "background_mask.png"),
        ):
            encoded = base64.b64encode((run_dir / filename).read_bytes()).decode("ascii")
            outputs[name] = f"data:image/png;base64,{encoded}"
        outputs["engine"] = engine_identity()
        return outputs


class StudioHandler(BaseHTTPRequestHandler):
    def send_data(self, status, content_type, body):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def send_json(self, status, data):
        self.send_data(status, "application/json; charset=utf-8", json.dumps(data).encode())

    def do_GET(self):
        if self.path == "/api/status":
            self.send_json(HTTPStatus.OK, {"application": "mfif-studio", **engine_identity()})
            return
        if self.path == "/native_masks.js":
            self.send_data(HTTPStatus.OK, "text/javascript; charset=utf-8",
                           (WEB / "native_masks.js").read_bytes())
            return
        if self.path != "/":
            self.send_error(HTTPStatus.NOT_FOUND)
            return
        try:
            body = PAGE.read_bytes()
        except FileNotFoundError:
            self.send_error(HTTPStatus.NOT_FOUND)
            return
        self.send_data(HTTPStatus.OK, "text/html; charset=utf-8", body)

    def do_POST(self):
        if self.path != "/api/fuse":
            self.send_error(HTTPStatus.NOT_FOUND)
            return
        if self.headers.get("Host") != f"127.0.0.1:{self.server.server_port}" or (
            self.headers.get("Origin") not in (None, self.server.origin)
        ):
            self.send_json(HTTPStatus.FORBIDDEN, {"error": "請從本機工作站開啟網站。"})
            return
        if self.headers.get_content_type() != "application/json":
            self.send_json(HTTPStatus.UNSUPPORTED_MEDIA_TYPE, {"error": "影像請求格式錯誤。"})
            return
        try:
            length = int(self.headers.get("Content-Length", 0))
        except ValueError:
            length = 0
        if not 0 < length <= MAX_BODY:
            self.send_json(HTTPStatus.REQUEST_ENTITY_TOO_LARGE, {"error": "影像資料過大或為空。"})
            return
        if not RUN_SLOT.acquire(blocking=False):
            self.send_json(HTTPStatus.CONFLICT, {"error": "另一組影像正在重建，請稍候再試。"})
            return
        try:
            request = json.loads(self.rfile.read(length))
            output = run_fusion(request)
            status = HTTPStatus.OK
        except (json.JSONDecodeError, UnicodeError):
            output, status = {"error": "影像請求格式錯誤。"}, HTTPStatus.BAD_REQUEST
        except ValueError as error:
            output, status = {"error": str(error)}, HTTPStatus.BAD_REQUEST
        except subprocess.TimeoutExpired:
            output, status = {"error": "重建逾時，請使用較小的影像。"}, HTTPStatus.GATEWAY_TIMEOUT
        except (OSError, RuntimeError) as error:
            print(error, flush=True)
            output, status = {"error": "無法完成融合，請檢查 MFIF Studio。"}, HTTPStatus.INTERNAL_SERVER_ERROR
        finally:
            RUN_SLOT.release()
        self.send_json(status, output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--open", action="store_true", help="Open the browser after starting")
    args = parser.parse_args()
    if not PAGE.is_file():
        parser.exit(1, f"Missing website page: {PAGE}\n")
    with ThreadingHTTPServer(("127.0.0.1", args.port), StudioHandler) as server:
        server.origin = f"http://127.0.0.1:{server.server_port}"
        print(f"MFIF Studio: {server.origin}/", flush=True)
        if args.open:
            webbrowser.open(server.origin + "/")
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
