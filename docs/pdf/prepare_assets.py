"""Copies and shrinks the brand images and fonts of the defence deck. Usage: prepare_assets.py <presentation dir>"""
import pathlib
import shutil
import sys

from PIL import Image

src, out = pathlib.Path(sys.argv[1]), pathlib.Path(__file__).parent
(out / 'assets').mkdir(exist_ok=True)
(out / 'fonts').mkdir(exist_ok=True)
for name in ('Unbounded', 'GolosText', 'JetBrainsMono'):
    shutil.copy(src / 'fonts' / f'{name}_var.ttf', out / 'fonts')
for name in ('cyberlink_icon_light', 'cyberlink_icon_dark'):
    shutil.copy(src / 'assets' / f'{name}.png', out / 'assets')
Image.open(src / 'assets/mk4_walkie_hero_rgba.png').save(out / 'assets/hero.png', optimize=True)
for name, target, box in (('cad_walkie_exploded', 'exploded', (150, 0, 1000, 846)),
                          ('cad_walkie_back', 'back', (250, 0, 860, 846)),
                          ('cad_walkie_front', 'liner', (250, 0, 860, 846)),
                          ('mk4_blueprint_plate', 'blueprint', None)):
    image = Image.open(src / 'assets' / f'{name}.png').convert('RGB')
    (image.crop(box) if box else image).save(out / 'assets' / f'{target}.jpg', quality=86, optimize=True)
print(*(f'{f.name} {f.stat().st_size // 1024} KB' for f in (out / 'assets').iterdir()), sep='\n')
