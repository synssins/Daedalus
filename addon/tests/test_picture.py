"""Pictures made to size.   uv run --with-requirements addon/requirements.txt python addon/tests/test_picture.py"""
import io
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from PIL import Image

from server.main import NOT_FETCHED, shrink

wide = io.BytesIO()
Image.new("RGBA", (400, 200), (0, 160, 255, 0)).save(wide, "PNG")  # a sign with nothing behind it
out = Image.open(io.BytesIO(shrink(wide.getvalue(), 132, 132)))
assert out.format == "JPEG" and out.size == (132, 132) and not out.info.get("progressive"), (out.format, out.size)
assert max(out.getpixel((66, 66))) < 48, out.getpixel((66, 66))  # laid on dark, not on white
big = io.BytesIO()
Image.new("RGB", (1500, 1000), (200, 30, 30)).save(big, "JPEG")
assert Image.open(io.BytesIO(shrink(big.getvalue(), 220, 146))).size == (220, 146)
for host in ("supervisor", "localhost:8123", "127.0.0.1", "172.30.32.2", "[::1]:80"):
    assert NOT_FETCHED.match(host), host
for host in ("10.0.0.20:8095", "i.scdn.co"):
    assert not NOT_FETCHED.match(host), host
print("all passed")
