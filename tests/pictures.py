"""Fails when a picture is one flat colour or nearly black. Also saves each as PNG."""
import sys
from PIL import Image, ImageStat
bad = 0
for path in sys.argv[1:]:
    im = Image.open(path).convert("L")
    st = ImageStat.Stat(im)
    ok = st.mean[0] > 18 and st.stddev[0] > 12
    bad += not ok
    print("ok  " if ok else "FAIL", path, "brightness %.0f, contrast %.0f" % (st.mean[0], st.stddev[0]))
    Image.open(path).save(path[:-3] + "png")
sys.exit(bad > 0)
