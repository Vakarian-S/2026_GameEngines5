"""Opens model-viewer.html in the browser with every model of assets/models.

A web page cannot read a folder by itself, so this script hands it the files. It answers this computer only, and it gives
out nothing but the viewer, its art and assets/models. Python 3.10 or newer, no packages.

    python tools/view-models.py              open the viewer
    python tools/view-models.py --port 8017  use this port, and do not open the browser
"""

import argparse
import json
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlsplit

TOOLS = Path(__file__).resolve().parent
MODELS = TOOLS.parent / "assets" / "models"
FOLDERS = {"models": MODELS, "model-viewer-art": TOOLS / "model-viewer-art"}
TYPES = {".html": "text/html; charset=utf-8", ".webp": "image/webp", ".jpg": "image/jpeg", ".png": "image/png",
         ".svg": "image/svg+xml", ".woff2": "font/woff2"}


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        path = unquote(urlsplit(self.path).path).strip("/")
        if path == "models":
            names = sorted(file.name for file in MODELS.iterdir() if file.is_file()) if MODELS.is_dir() else []
            return self.answer(json.dumps(names).encode(), "application/json")
        folder, _, name = path.rpartition("/")
        file = TOOLS / "model-viewer.html" if not path else FOLDERS.get(folder, TOOLS / "missing") / name
        # Only a plain file name may follow a folder, so no path leads out of it
        if (path and (not name or name != Path(name).name or ":" in name)) or not file.is_file():
            return self.send_error(404)
        self.answer(file.read_bytes(), TYPES.get(file.suffix.lower(), "application/octet-stream"))

    def answer(self, data, kind):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        # A converted model must show up on the next reload
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *_):
        pass


def main():
    options = argparse.ArgumentParser(description="Opens the model viewer with every model of assets/models.")
    options.add_argument("--port", type=int, default=0)
    port = options.parse_args().port
    server = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    address = f"http://127.0.0.1:{server.server_port}/"
    print(f"The model viewer is at {address}\nClose this window to stop it.", flush=True)
    if not port:
        webbrowser.open(address)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
