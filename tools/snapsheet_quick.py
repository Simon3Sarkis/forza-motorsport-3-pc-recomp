"""Contact sheet of snaps in a folder, in the given order: python tools/snapsheet_quick.py <dir> <out.png> name ..."""
import os, sys
from PIL import Image, ImageDraw

d, out, names = sys.argv[1], sys.argv[2], sys.argv[3:]
W, H, cols = 640, 360, 3
rows = (len(names) + cols - 1) // cols
sheet = Image.new('RGB', (W * cols, H * rows))
for i, n in enumerate(names):
    im = Image.open(os.path.join(d, n + '.png')).convert('RGB').resize((W, H))
    ImageDraw.Draw(im).text((6, 6), n, fill=(255, 255, 0))
    sheet.paste(im, ((i % cols) * W, (i // cols) * H))
sheet.save(out)
