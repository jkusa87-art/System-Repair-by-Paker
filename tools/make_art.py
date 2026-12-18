#!/usr/bin/env python3
"""Grafika programu z jednego źródła (klatki w art/klatki): ikona .ico, animacja dla strony i obrazy instalatora.
Wymaga tylko Pillow. Użycie: python tools/make_art.py"""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')


def keyframes():
    d = os.path.join(ROOT, 'art', 'klatki')
    names = sorted(n for n in os.listdir(d) if n.startswith('klatka-') and n.endswith('.png'))
    return [Image.open(os.path.join(d, n)).convert('RGBA').resize((512, 512), Image.LANCZOS) for n in names]


def anim_sequence(keys, size=256, hold=320, hold_last=1100, steps=3, step_ms=55):
    ks = [k.resize((size, size), Image.LANCZOS) for k in keys]
    seq, dur = [], []
    for i, a in enumerate(ks):
        seq.append(a)
        dur.append(hold_last if i == len(ks) - 1 else hold)
        b = ks[(i + 1) % len(ks)]
        for s in range(1, steps + 1):
            seq.append(Image.blend(a, b, s / (steps + 1)))
            dur.append(step_ms)
    return seq, dur


def vgrad(w, h, top, bot):
    g = Image.new('RGB', (w, h))
    d = ImageDraw.Draw(g)
    for y in range(h):
        t = y / (h - 1)
        d.line([(0, y), (w, y)], fill=tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3)))
    return g


def font(size, bold=False):
    names = ['DejaVuSans-Bold.ttf', 'segoeuib.ttf', 'arialbd.ttf'] if bold else ['DejaVuSans.ttf', 'segoeui.ttf', 'arial.ttf']
    dirs = ['/usr/share/fonts/truetype/dejavu', 'C:\\Windows\\Fonts', '']
    for n in names:
        for dd in dirs:
            try:
                return ImageFont.truetype(os.path.join(dd, n), size)
            except OSError:
                pass
    return ImageFont.load_default()


def welcome(frame):
    w, h = 328, 628
    im = vgrad(w, h, (24, 117, 229), (8, 50, 140))
    f = frame.resize((250, 250), Image.LANCZOS)
    im.paste(f, (39, 50), f)
    d = ImageDraw.Draw(im)

    def ctext(y, txt, fn):
        d.text(((w - d.textlength(txt, font=fn)) / 2, y), txt, font=fn, fill=(255, 255, 255))
    ctext(372, 'System Repair', font(28, True))
    ctext(416, 'by Paker', font(21))
    d.line([(124, 462), (204, 462)], fill=(255, 255, 255), width=1)
    for i, t in enumerate(['naprawa Windows,', 'który się nie uruchamia']):
        ctext(494 + i * 28, t, font(17))
    return im


def main():
    keys = keyframes()
    ic = keys[0]
    ic.resize((256, 256), Image.LANCZOS).save(os.path.join(ROOT, 'res', 'icon.ico'), sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
    ic.resize((256, 256), Image.LANCZOS).save(os.path.join(ROOT, 'installer', 'icon.ico'), sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
    inst = os.path.join(ROOT, 'installer')
    welcome(keys[0]).save(os.path.join(inst, 'welcome.bmp'))
    for i, f in enumerate([keys[0], keys[2], keys[3], keys[-1]], 1):
        welcome(f).save(os.path.join(inst, 'welcome-%d.bmp' % i))
    hd = Image.new('RGB', (300, 114), (255, 255, 255))
    s = ic.resize((96, 96), Image.LANCZOS)
    hd.paste(s, (198, 9), s)
    hd.save(os.path.join(inst, 'header.bmp'))
    seq, dur = anim_sequence(keys)
    out = os.path.join(ROOT, 'art', 'icon-anim.webp')
    seq[0].save(out, save_all=True, append_images=seq[1:], duration=dur, loop=0, lossless=False, quality=86, method=6)
    ic.quantize(256, method=Image.Quantize.FASTOCTREE).save(os.path.join(ROOT, 'art', 'icon.png'))
    print('Art done.')


if __name__ == '__main__':
    main()
