from argparse import ArgumentParser
from pathlib import Path
from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parents[2] / "assets" / "branding"
INK = "#151F21"
GOLD = "#E5B771"
PALE = "#F7DC9E"
BRONZE = "#A17342"
COPPER = "#F18243"
SIZE = 112
ICON_SIZES = (16, 24, 32, 48, 64, 128, 256)


def gate():
    shapes = []
    for right in (False, True):
        def side(color, *vertices):
            points = [(SIZE - x if right else x, y) for x, y in vertices]
            shapes.append((color, points))

        side("#C69550" if right else GOLD, (50, 15), (52, 25), (36, 45),
             (27, 67), (27, 83), (17, 91), (17, 63), (29, 39))
        side(BRONZE if right else "#C69550", (50, 15), (29, 39), (17, 63),
             (17, 91), (22, 84), (22, 65), (33, 42))
        side(PALE if not right else "#E7BC7D", (24, 89), (33, 82), (32, 90),
             (16, 99), (7, 98))
    shapes.extend([
        (PALE, [(56, 4), (61, 16), (56, 26), (51, 16)]),
        (BRONZE, [(56, 4), (61, 16), (56, 26)]),
        (COPPER, [(56, 35), (61, 54), (66, 49), (70, 64), (67, 75),
                  (56, 86), (46, 79), (41, 68), (44, 56), (49, 62),
                  (54, 50)]),
        ("#FFD690", [(55, 57), (59, 65), (62, 61), (63, 69),
                     (56, 81), (50, 73), (50, 68), (53, 70)]),
        (GOLD, [(43, 96), (56, 89), (69, 96), (56, 93)]),
    ])
    return shapes


def raster(shapes):
    scale = 16
    icon = Image.new("RGBA", (SIZE * scale, SIZE * scale))
    draw = ImageDraw.Draw(icon)
    draw.rounded_rectangle((scale, scale, 111 * scale, 111 * scale), radius=20 * scale, fill=INK)
    draw.rounded_rectangle((3 * scale, 3 * scale, 109 * scale, 109 * scale),
                           radius=18 * scale, outline="#554D3A", width=scale)
    for color, shape in shapes:
        points = [((x * .87 + 7.28) * scale, (y * .87 + 10) * scale) for x, y in shape]
        draw.polygon(points, fill=color)
    return icon.resize((256, 256), Image.Resampling.LANCZOS)


def vector(shapes):
    paths = []
    for color, shape in shapes:
        path = " ".join(f"{x},{y}" for x, y in shape)
        paths.append(f'  <polygon fill="{color}" points="{path}"/>')
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="4 2 104 101">'
            '\n  <title>The Ashen Wilds</title>\n' + "\n".join(paths) + "\n</svg>\n")


def main():
    parser = ArgumentParser()
    parser.add_argument("--web-brand", type=Path)
    web = parser.parse_args().web_brand
    OUT.mkdir(parents=True, exist_ok=True)
    shapes = gate()
    icon = raster(shapes)
    sizes = [(edge, edge) for edge in ICON_SIZES]
    icon.save(OUT / "AshenWilds.png", optimize=True)
    icon.save(OUT / "AshenWilds.ico", sizes=sizes)
    if web:
        web.mkdir(parents=True, exist_ok=True)
        (web / "mark.svg").write_text(vector(shapes), encoding="utf-8")
        (web / "favicon.ico").write_bytes((OUT / "AshenWilds.ico").read_bytes())


if __name__ == "__main__":
    main()
