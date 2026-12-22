"""Fails if a street picture is mostly blank sky: the left and right thirds must be dark, detailed walls."""
import sys
from PIL import Image, ImageStat
bad = 0
for path in sys.argv[1:]:
    im = Image.open(path).convert("RGB"); w, h = im.size; im.save(path[:-4] + ".png")
    for name, box in {"left": (0, h // 4, w // 4, h), "right": (w * 3 // 4, h // 4, w, h)}.items():
        s = ImageStat.Stat(im.crop(box).convert("L")); ok = s.mean[0] < 170 and s.stddev[0] > 15; bad += not ok
        print("PASS" if ok else "FAIL", path, name, f"brightness {s.mean[0]:.0f}, detail {s.stddev[0]:.0f}")
sys.exit(bad)
