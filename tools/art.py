from PIL import Image, ImageDraw
import os
S = 1024
im = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
d.rounded_rectangle((32, 32, S - 32, S - 32), 200, fill=(22, 101, 52, 255))
d.rounded_rectangle((412, 192, 612, 832), 48, fill="white")
d.rounded_rectangle((192, 412, 832, 612), 48, fill="white")
out = os.path.join(os.path.dirname(__file__), "..", "res", "icon.ico")
im.resize((256, 256), Image.LANCZOS).save(out, sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
