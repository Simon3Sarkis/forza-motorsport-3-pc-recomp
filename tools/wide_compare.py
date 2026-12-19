"""Same-spot sheets for wide pictures: for each snap name, the 16:9 run's picture above the wider runs' pictures
(each scaled to the same height), so the sides can be checked against what 16:9 shows.
Usage: python tools/wide_compare.py OUT_DIR RUN_16x9 RUN_WIDE [RUN_WIDE ...]   (runs = work/snaps/<name>)"""
import os, re, sys
from PIL import Image, ImageDraw
out, base, wides = sys.argv[1], sys.argv[2], sys.argv[3:]
os.makedirs(out, exist_ok=True)
H = 360
names = sorted(f for f in os.listdir(os.path.join('work/snaps', base)) if f.endswith('.png'))
for n in names:
    ims = []
    for r in [base] + wides:
        p = os.path.join('work/snaps', r, n)
        if os.path.exists(p):
            im = Image.open(p).convert('RGB')
            # Snaps are the frame as drawn (the X scale rounded up to a whole number): shown at the run's
            # shape, named in the run ("..._21x9" -> 64:27, the 21:9 of displays).
            m = re.search(r'(\d+)x(\d+)$', r)
            shape = im.width / im.height
            if m:
                a, b = int(m.group(1)), int(m.group(2))
                shape = 64 / 27 if (a, b) == (21, 9) else a / b
            ims.append((r, im.resize((max(1, round(shape * H)), H))))
    W = max(im.width for _, im in ims)
    sheet = Image.new('RGB', (W, H * len(ims)), (40, 40, 40))
    d = ImageDraw.Draw(sheet)
    for i, (r, im) in enumerate(ims):
        sheet.paste(im, ((W - im.width) // 2, i * H))
        d.text(((W - im.width) // 2 + 4, i * H + 4), r, fill=(255, 255, 0))
    sheet.save(os.path.join(out, n))
print(len(names), 'sheets in', out)
