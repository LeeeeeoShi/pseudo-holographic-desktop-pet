"""Pack the transparent portrait for the K10 LVGL color layout."""

from pathlib import Path
import struct

from PIL import Image

root = Path(__file__).resolve().parents[1]
image = Image.open(root / "artwork/luo-jianyao.png").convert("RGBA")
image.thumbnail((188, 200), Image.Resampling.LANCZOS)
frame = Image.new("RGBA", (188, 200), (0, 0, 0, 255))
frame.alpha_composite(image, ((frame.width - image.width) // 2, frame.height - image.height))
rgb = frame.convert("RGB")
pixels = zip(*[iter(rgb.tobytes())] * 3)
# DFRobot's LVGL port enables LV_COLOR_16_SWAP.
asset = b"".join(struct.pack(">H", (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)) for r, g, b in pixels)
(root / "firmware/assets/jianyao.rgb565").write_bytes(asset)
