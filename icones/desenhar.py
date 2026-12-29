"""Draws the menu's pictures, icones/<name>.png: the user's banner and logo (arte/) at the size they are shown, and our own white
signs, 64 by 64. Run by hand when one changes: python icones/desenhar.py. SPDX-License-Identifier: GPL-3.0-or-later"""
import math
from pathlib import Path
from PIL import Image, ImageDraw

here = Path(__file__).parent
S = 8   # drawn eight times larger
W, NONE, BLUE = '#ffffff', (0, 0, 0, 0), '#0099ff'
icons = {}

class Pen:
    def __init__(self): self.im = Image.new('RGBA', (64 * S, 64 * S)); self.d = ImageDraw.Draw(self.im)
    def k(self, v): return [round(a * S) for a in v]
    def line(self, *v, fill=W, w=6):
        p = self.k(v); self.d.line(p, fill, round(w * S), joint='curve')
        for i in (0, len(p) - 2): r = w * S / 2; self.d.ellipse((p[i] - r, p[i + 1] - r, p[i] + r, p[i + 1] + r), fill)
    def poly(self, *v, fill=W): self.d.polygon(self.k(v), fill)
    def box(self, x, y, x2, y2, fill=W, r=3): self.d.rounded_rectangle(self.k((x, y, x2, y2)), r * S, fill)
    def disc(self, x, y, r, fill=W): self.d.ellipse(self.k((x - r, y - r, x + r, y + r)), fill)
    def arc(self, x, y, r, a, b, fill=W, w=6): self.d.arc(self.k((x - r, y - r, x + r, y + r)), a, b, fill, round(w * S))

def icon(draw):
    p = Pen(); draw(p)
    icons[draw.__name__] = p.im.resize((64, 64), Image.LANCZOS)

@icon
def buscar(p): p.line(41, 41, 56, 56, w=9); p.disc(27, 27, 21); p.disc(27, 27, 14, NONE)
@icon
def achados(p):
    for y in (14, 32, 50): p.disc(10, y, 5); p.line(24, y, 56, y, w=7)
@icon
def cheats(p): p.poly(38, 3, 9, 37, 28, 37, 23, 61, 54, 26, 35, 26)
@icon
def filtrar(p): p.poly(5, 8, 59, 8, 38, 34, 38, 58, 26, 50, 26, 34)
@icon
def desfazer(p): p.arc(34, 36, 18, 200, 90, w=8); p.poly(3, 29, 31, 31, 14, 51)
@icon
def limpar(p): p.arc(32, 33, 22, 320, 250, w=8); p.poly(27, 1, 48, 12, 27, 24)
@icon
def parar(p): p.box(11, 11, 53, 53, r=6)
@icon
def teclado(p):
    p.box(9, 4, 55, 60, r=6); p.box(16, 11, 48, 21, NONE, 1)
    for i in range(9): p.box(16 + i % 3 * 12, 27 + i // 3 * 10, 24 + i % 3 * 12, 33 + i // 3 * 10, NONE, 1)
@icon
def tipo(p): p.box(3, 14, 61, 50, r=6); p.box(9, 20, 55, 44, NONE, 2); p.line(17, 27, 21, 25, 21, 39, w=4); p.line(31, 28, 34, 25, 38, 28, 31, 39, 39, 39, w=4); p.disc(47, 38, 2.6)
@icon
def ligar(p): p.arc(32, 35, 23, 305, 235, w=8); p.line(32, 7, 32, 31, w=8)
@icon
def lapis(p): p.poly(7, 57, 12, 39, 25, 52); p.poly(15, 36, 41, 10, 54, 23, 28, 49); p.poly(44, 7, 49, 3, 61, 15, 57, 20)
@icon
def etiqueta(p): p.poly(5, 7, 31, 7, 59, 35, 35, 59, 5, 31); p.disc(18, 20, 5.5, NONE)
@icon
def lixeira(p):
    p.poly(12, 22, 52, 22, 48, 60, 16, 60); p.box(7, 11, 57, 18, r=2); p.box(24, 4, 40, 12, r=2)
    for x in (24, 32, 40): p.line(x, 29, x, 52, fill=NONE, w=3.5)
@icon
def aviso(p): p.poly(32, 4, 62, 58, 2, 58, fill='#ffc62e'); p.line(32, 24, 32, 40, fill='#111111', w=6.5); p.disc(32, 49.5, 3.8, '#111111')
@icon
def info(p): p.disc(32, 32, 28, BLUE); p.disc(32, 18, 4.6); p.line(32, 30, 32, 46, w=7.5)
@icon
def certo(p): p.line(10, 34, 25, 49, 54, 15, w=10)
@icon
def apagar(p): p.poly(3, 32, 21, 11, 61, 11, 61, 53, 21, 53); p.line(32, 24, 48, 40, fill=NONE, w=5.5); p.line(48, 24, 32, 40, fill=NONE, w=5.5)
@icon
def setas(p): p.poly(32, 5, 52, 27, 12, 27); p.poly(12, 37, 52, 37, 32, 59)
@icon
def dinheiro(p): p.disc(32, 32, 28); p.arc(32, 32, 23, 0, 360, NONE, 3); p.arc(32, 25, 7.5, 160, 90, NONE, 5); p.arc(32, 39, 7.5, 340, 270, NONE, 5); p.line(32, 13, 32, 51, fill=NONE, w=3.5)
@icon
def vida(p):
    v = []
    for i in range(80):
        t = 2 * math.pi * i / 80; v += [32 + 1.78 * 16 * math.sin(t) ** 3, 30 - 1.85 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t))]
    p.poly(*v)
@icon
def municao(p):
    for x in (7, 25.5, 44): p.d.pieslice(p.k((x, 3, x + 13, 39)), 180, 360, W); p.box(x, 24, x + 13, 50, r=1); p.box(x, 53, x + 13, 60, r=1)
@icon
def energia(p):
    p.box(3, 16, 54, 48, r=6); p.box(56, 25, 62, 39, r=2); p.box(9, 22, 48, 42, NONE, 2)
    for x in (13, 25, 37): p.box(x, 26, x + 8, 38, r=1)
@icon
def experiencia(p): p.poly(*[c for i in range(10) for c in (32 + (30 if i % 2 == 0 else 13) * math.sin(math.pi * i / 5), 34 - (30 if i % 2 == 0 else 13) * math.cos(math.pi * i / 5))])
@icon
def pontos(p):   # a cup
    p.arc(15, 19, 11, 90, 290, w=5); p.arc(49, 19, 11, 250, 90, w=5); p.d.pieslice(p.k((14, -20, 50, 42)), 0, 180, W); p.box(13, 5, 51, 13, r=1); p.box(28, 38, 36, 50, r=0); p.box(17, 50, 47, 59, r=2)
@icon
def itens(p):   # a chest
    p.d.pieslice(p.k((5, 7, 59, 47)), 180, 360, W); p.box(5, 31, 59, 57, r=3); p.box(5, 26, 59, 31, NONE, 0); p.box(25, 23, 39, 42, NONE, 3); p.box(28, 26, 36, 39, r=2)
@icon
def tempo(p): p.disc(32, 35, 26); p.disc(32, 35, 19, NONE); p.line(32, 23, 32, 35, 41, 41, w=5); p.box(26, 1, 38, 7, r=1)
@icon
def outro(p): p.box(5, 5, 59, 59, r=9); p.arc(32, 25, 9.5, 180, 45, NONE, 6.5); p.line(32, 41, 39, 32, fill=NONE, w=6.5); p.disc(32, 50, 4, NONE)

def button(p): p.disc(32, 32, 31, '#5b6472'); p.disc(32, 32, 28, '#15181e')
@icon
def cruz(p): button(p); p.line(21, 21, 43, 43, fill='#9cc3ff', w=5.5); p.line(43, 21, 21, 43, fill='#9cc3ff', w=5.5)
@icon
def circulo(p): button(p); p.arc(32, 32, 16, 0, 360, '#ff8f8f', 5.5)
@icon
def quadrado(p): button(p); p.box(17, 17, 47, 47, '#f0a5de', 2); p.box(22.5, 22.5, 41.5, 41.5, '#15181e', 0)
@icon
def triangulo(p): button(p); p.line(32, 15, 48, 42, 16, 42, 32, 15, 48, 42, fill='#7fe0b8', w=5.5)
@icon
def options(p):
    p.box(14, 1, 50, 63, '#5b6472', 18); p.box(17, 4, 47, 60, '#15181e', 15)
    for y in (22, 32, 42): p.line(25, y, 39, y, w=4)

# The logo without the specks around it: only what holds together with its middle.
logo = Image.open(here.parent / 'arte' / 'icon.png').convert('RGBA'); logo.thumbnail((640, 640), Image.LANCZOS)
solid = logo.getchannel('A').point(lambda v: 255 if v > 100 else 0)
ImageDraw.floodfill(solid, (logo.width // 2, logo.height // 2), 128)
clean = Image.new('L', logo.size); a, m = logo.getchannel('A').load(), solid.load(); c = clean.load()
for y in range(logo.height):
    for x in range(logo.width):
        if any(m[i, j] == 128 for i in (max(x - 1, 0), x, min(x + 1, logo.width - 1)) for j in (max(y - 1, 0), y, min(y + 1, logo.height - 1))): c[x, y] = a[x, y]
logo.putalpha(clean); logo = logo.crop(clean.getbbox())
square = Image.new('RGBA', (max(logo.size),) * 2); square.paste(logo, ((square.width - logo.width) // 2, (square.height - logo.height) // 2))
icons['logo'] = square.resize((128, 128), Image.LANCZOS)
icons['banner'] = Image.open(here.parent / 'arte' / 'banner.png').convert('RGBA').resize((1360, 340), Image.LANCZOS)   # (twice the size on a 1080p screen: it may be a 4K one)

if __name__ == '__main__':
    for old in here.glob('*.png'): old.unlink()
    for name, im in icons.items(): im.save(here / f'{name}.png', optimize=True)
    small = {n: i for n, i in icons.items() if n != 'banner'}
    sheet = Image.new('RGB', (9 * 80, -(-len(small) // 9) * 80), '#101418')
    for i, im in enumerate(small.values()): im = im.resize((64, 64)); sheet.paste(im, (i % 9 * 80 + 8, i // 9 * 80 + 8), im)
    (here.parent / 'out').mkdir(exist_ok=True); sheet.save(here.parent / 'out' / 'icones.png')
    print(len(icons), 'pictures,', sum((here / f'{n}.png').stat().st_size for n in icons), 'bytes'); print(' '.join(f'X({n})' for n in icons))
