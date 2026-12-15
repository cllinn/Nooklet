"""Regenerate the committed application icon with Python 3 and Pillow."""
from pathlib import Path
from PIL import Image, ImageDraw

unit = 16
image = Image.new("RGBA", (64*unit, 64*unit))
draw = ImageDraw.Draw(image)


def scaled(points):
    return [(x*unit, y*unit) for x, y in points]


def line(points, thickness):
    draw.line(scaled(points), fill="white", width=thickness*unit, joint="curve")
    for x, y in scaled([points[0], points[-1]]):
        radius = thickness * unit // 2
        draw.ellipse((x-radius, y-radius, x+radius, y+radius), fill="white")


draw.rounded_rectangle((0, 0, 64*unit-1, 64*unit-1), 16*unit, fill="#202020")
line([(16, 39), (16, 23)], 4)
draw.arc((16*unit-2*unit, 13*unit, 36*unit, 35*unit), 180, 270, fill="white", width=4*unit)
line([(25, 15), (40, 15)], 4)
draw.arc((30*unit, 13*unit, 50*unit, 33*unit), 270, 360, fill="white", width=4*unit)
line([(48, 23), (48, 32), (32, 48), (25, 48)], 4)
draw.arc((14*unit, 28*unit, 36*unit, 50*unit), 90, 180, fill="white", width=4*unit)
line([(25, 30), (31, 36), (40, 26)], 4)
image.save(Path(__file__).with_name("nooklet.ico"), sizes=[(s, s) for s in (16, 20, 24, 32, 40, 48, 64, 128, 256)])
