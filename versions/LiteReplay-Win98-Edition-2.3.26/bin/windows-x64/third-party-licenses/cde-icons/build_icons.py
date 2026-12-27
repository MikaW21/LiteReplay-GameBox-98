# Art attribution: The Open Group. Derived icon artwork is licensed CC BY-SA 3.0.
"""Build LiteReplay 1.7's CDE-derived icons. Requires Python 3 and Pillow."""
from io import BytesIO
from pathlib import Path
import re
import struct
from PIL import Image, ImageColor, ImageDraw

HERE = Path(__file__).resolve().parent
ASSETS = HERE.parent.parent / "assets"
NAMES = ("Dtterm", "Dtclock", "Dtmpeg", "DtdirY", "Dtaudio",
         "Dtload", "Dtstyle", "Dthelp", "Dtload")

# Per-icon color tables: classic sea glass, recording red, manila, and phosphor.
PALETTES = {
    0: {"#bdbdbd":"#c7bfa7", "#949494":"#a69f8c", "#636363":"#655f53", "#212121":"#212827"},
    1: {"#424242":"#153f41", "#adadad":"#d4c8b0", "#737373":"#9e9788"},
    2: {"#0000ff":"#14768b", "#adadad":"#a5b6ba", "#636363":"#416377"},
    3: {"#bdbdbd":"#e7bf70", "#dedede":"#fff2b0", "#949494":"#b08a49",
        "#737373":"#967040", "#424242":"#654c30", "#ffff00":"#f8d98e", "#212121":"#433a2c"},
    4: {"#bdbdbd":"#abcec7", "#949494":"#639491", "#636363":"#476d74", "#424242":"#344858"},
    5: {"#00ffff":"#7bde7b", "#adadad":"#1f4343", "#737373":"#4b7770"},
    7: {"#ff00ff":"#bdace1","#ff0000":"#ae6e96","#0000ff":"#7572be","#737373":"#706185"},
}
def load_xpm(path, palette):
    strings = re.findall(r'^\s*"(.*)"', path.read_text(encoding="ascii"), re.MULTILINE)
    width, height, count, step = map(int, strings[0].split()[:4])
    colors = {}
    for line in strings[1:count+1]:
        color = re.findall(r'(?:^|\s)c\s+(\S+)', line[step:])[-1].lower()
        if color == "none":
            rgba = (0, 0, 0, 0)
        else:
            if color.startswith("#") and len(color) == 13:
                color = "#" + color[1:3] + color[5:7] + color[9:11]
            # X11 green (as used by CDE) is full intensity.
            rgb = (0, 255, 0) if color == "green" else ImageColor.getrgb(color)
            source = "#%02x%02x%02x" % rgb
            rgba = (*ImageColor.getrgb(palette.get(source, source)), 255)
        colors[line[:step]] = rgba
    pixels = [colors[row[x:x+step]] for row in strings[1+count:1+count+height]
              for x in range(0, width*step, step)]
    image = Image.new("RGBA", (width, height))
    image.putdata(pixels)
    return image

def variant(index, name, size):
    image = load_xpm(HERE/"xpm"/(name+(".t.pm" if size == 16 else ".m.pm")), PALETTES.get(index, {}))
    if image.size != (size, size):
        raise ValueError(f"Unexpected dimensions for {name}: {image.size}")
    draw = ImageDraw.Draw(image)
    if index == 0:
        screen = (5,4,10,7) if size == 16 else (9,8,22,16)
        triangle = [(6,4),(6,7),(9,6)] if size == 16 else [(13,9),(13,15),(19,12)]
        draw.rectangle(screen, fill="#174f54")
        draw.polygon(triangle, fill="#a9f5c6")
    elif index == 1:
        light = (11,10,15,14) if size == 16 else (23,22,31,30)
        draw.ellipse(light, fill="#be382f", outline="#471c22")
        draw.point((light[0]+2, light[1]+1), fill="#ffe0b7")
    elif index == 8:
        # Reuse the beveled monitor frame with a dedicated command-prompt glyph.
        if size == 16:
            draw.rectangle((1,1,13,13), fill="#172020")
            draw.line([(3,4),(6,7),(3,10)], fill="#a0dcb2")
            draw.line([(7,10),(11,10)], fill="#a0dcb2")
        else:
            draw.rectangle((1,1,30,30), fill="#172020")
            draw.line([(6,8),(13,15),(6,22)], fill="#a0dcb2", width=2)
            draw.rectangle((15,22,24,23), fill="#a0dcb2")
        for corner in [(0,0),(size-1,0),(0,size-1),(size-1,size-1)]:
            draw.point(corner, fill=(0,0,0,0))
    return image

def dib(image):
    # Store Win32 DIB data and an explicit monochrome AND mask for windres/GDI.
    size = image.width
    stride = ((size + 31)//32)*4
    mask = bytearray(stride*size)
    rows = []
    for y in reversed(range(size)):
        for x in range(size):
            r,g,b,a = image.getpixel((x,y))
            rows.append(bytes((b,g,r,a)))
            if a == 0:
                mask[(size-1-y)*stride+x//8] |= 0x80 >> (x%8)
    header = struct.pack("<IiiHHIIiiII",40,size,size*2,1,32,0,size*size*4,0,0,0,0)
    return header + b"".join(rows) + mask

def save_ico(path, images):
    entries = BytesIO()
    data = BytesIO()
    start = 6 + 16*len(images)
    for image in images:
        raw = dib(image)
        entries.write(struct.pack("<BBBBHHII",image.width,image.height,0,0,1,32,len(raw),start+data.tell()))
        data.write(raw)
    path.write_bytes(struct.pack("<HHH",0,1,len(images)) + entries.getvalue() + data.getvalue())

if __name__ == "__main__":
    for index,name in enumerate(NAMES):
        small,large = (variant(index,name,size) for size in (16,32))
        images = [small,large]
        if index == 0:
            images.extend([large.resize((48,48),Image.Resampling.NEAREST),
                           large.resize((64,64),Image.Resampling.NEAREST)])
        save_ico(ASSETS/f"{index}.ico",images)

