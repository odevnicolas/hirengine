"""The app's pictures from the user's banner and logo (arte/, icones/logo.png's cleaning): app/icon0.png, the icon on the home screen;
app/pic1.dds, what the console shows while the app starts; app/banner.png, on its screen. Run by hand after icones/desenhar.py.
SPDX-License-Identifier: GPL-3.0-or-later"""
import struct, sys
from pathlib import Path
import numpy as np
from PIL import Image

HERE = Path(__file__).parent
sys.path.insert(0, str(HERE.parent / "icones"))
from desenhar import square   # the logo, without the specks around it

banner = Image.open(HERE.parent / "arte" / "banner.png").convert("RGB")
banner.resize((1520, 380), Image.LANCZOS).save(HERE / "banner.png", optimize=True)

y, x = np.mgrid[-1:1:512j, -1:1:512j]
near = np.clip(1 - np.hypot(x, y) / 1.3, 0, 1)[..., None]
icon = Image.fromarray((np.array([4, 8, 16]) * (1 - near) + np.array([14, 62, 116]) * near).astype("uint8")).convert("RGBA")
icon.alpha_composite(square.resize((476, 476), Image.LANCZOS), (18, 18))
icon.convert("RGB").save(HERE / "icon0.png", optimize=True)

W, H, WIDE = 3840, 2160, 2560
page = Image.new("RGB", (W, H), (3, 6, 11))
page.paste(banner.resize((WIDE, WIDE // 4), Image.LANCZOS), ((W - WIDE) // 2, (H - WIDE // 4) // 2))
page.paste((0, 153, 255), ((W - WIDE) // 2, (H + WIDE // 4) // 2, (W + WIDE) // 2, (H + WIDE // 4) // 2 + 12))

# BC7, as the console wants it: every block in mode 6, 16 steps along the line that its colours lie closest to.
pixels = np.asarray(page, dtype=np.float32).reshape(H // 4, 4, W // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3)
middle = pixels.mean(1, keepdims=True); off = pixels - middle
along = np.ones((len(pixels), 3), np.float32) + np.array([.1, 0, .2], np.float32)
spread = np.einsum("bpi,bpj->bij", off, off)
for _ in range(8): along = np.einsum("bij,bj->bi", spread, along) + 1e-6; along /= np.linalg.norm(along, axis=1, keepdims=True)
place = np.einsum("bpi,bi->bp", off, along)
low, high = (np.clip(np.rint((np.clip(middle[:, 0] + along * at[:, None], 0, 255) - 1) / 2), 0, 127).astype(np.uint64) for at in (place.min(1), place.max(1)))   # 7 bits, and an eighth that is 1
a, b = low * 2. + 1, high * 2. + 1
step = np.clip(np.rint(np.einsum("bpi,bi->bp", pixels - a[:, None], b - a) / np.maximum(((b - a) ** 2).sum(1), 1)[:, None] * 15), 0, 15).astype(np.uint64)
turned = step[:, 0] > 7   # (the first may only have 3 bits)
step = np.where(turned[:, None], 15 - step, step); low, high = np.where(turned[:, None], high, low), np.where(turned[:, None], low, high)
u = np.uint64
one = np.full(len(pixels), 64 | 127 << 49 | 127 << 56 | 1 << 63, u)
for i in range(3): one |= low[:, i] << u(7 + 14 * i) | high[:, i] << u(14 + 14 * i)
two = u(1) | step[:, 0] << u(1)
for i in range(1, 16): two |= step[:, i] << u(4 * i)
head = struct.pack("<4s7I44x8I5I", b"DDS ", 124, 0xa1007, H, W, W * H, 1, 1, 32, 4, 0x30315844, 0, 0, 0, 0, 0, 0x1000, 0, 0, 0, 0) + struct.pack("<5I", 98, 3, 0, 1, 1)
(HERE / "pic1.dds").write_bytes(head + np.stack([one, two], 1).astype("<u8").tobytes())

seen = np.asarray(Image.open(HERE / "pic1.dds").convert("RGBA")).astype(int)
wrong = np.abs(seen[..., :3] - np.asarray(page).astype(int))
assert seen.shape == (H, W, 4) and (seen[..., 3] == 255).all() and wrong.mean() < 1, wrong.mean()
print("start screen: off by", round(float(wrong.mean()), 3), "on average")
