#!/usr/bin/env python3
"""Makes a stand-in for the games, so that the engine can be tested without them.

The result are two folders that look like those of Fallout 2 and of the first
Fallout on a computer, but nothing in them comes from the games. There is just
enough in them for the open-source mod Fallout Et Tu, which brings the rules, maps
and scripts of the first game. The pictures, fonts and descriptions it expects to
find in the games are drawn here: blocks for things, and blocks with heads for
people.

    git clone https://github.com/rotators/Fo1in2
    python3 tests/stand_in_game.py Fo1in2 games

Needs Pillow.
"""

import argparse
import hashlib
import math
import os
import re
import shutil
import struct
import zlib

from PIL import Image, ImageDraw, ImageFont

# How far a step in each of the six directions goes, in pixels.
HEXES = [(16, -12), (32, 0), (16, 12), (-16, 12), (-32, 0), (-16, -12)]


def lzss(data):
    """Compresses data the way it is done in the first Fallout."""
    result = bytearray()
    latest = {}
    position = 0
    while position < len(data):
        flags, group = 0, bytearray()
        for bit in range(8):
            if position >= len(data):
                break
            start, length = latest.get(data[position : position + 3], -1), 0
            if start >= 0 and position - start <= 4078 and position + 3 <= len(data):
                while length < 18 and position + length < len(data) and data[start + length] == data[position + length]:
                    length += 1
            if length >= 3:
                offset = (4078 + start) & 0xFFF
                group += bytes([offset & 0xFF, offset >> 4 & 0xF0 | length - 3])
            else:
                flags |= 1 << bit
                length = 1
                group.append(data[position])
            for index in range(position, position + length):
                latest[data[index : index + 3]] = index
            position += length
        result.append(flags)
        result += group
    return bytes(result)


def pack_in_chunks(content):
    """Files are cut into chunks, which can be compressed or not."""
    result = b""
    for start in range(0, len(content), 4096):
        chunk = content[start : start + 4096]
        packed = lzss(chunk)
        if len(packed) < len(chunk):
            result += struct.pack(">H", len(packed)) + packed
        else:
            result += struct.pack(">H", 0x8000 | len(chunk)) + chunk
    return result


def write_file(path, content):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as file:
        file.write(content)


class Folder:
    """Collects files by their lower case names. The first one wins."""

    def __init__(self):
        self.files = {}

    def add(self, name, content):
        if isinstance(content, str):
            content = content.encode("latin-1")
        self.files.setdefault(name.lower(), content)

    def add_tree(self, path, skip=()):
        for root, _, names in os.walk(path):
            for name in names:
                full = os.path.join(root, name)
                relative = os.path.relpath(full, path).replace(os.sep, "/").lower()
                if not relative.startswith(tuple(skip)):
                    with open(full, "rb") as file:
                        self.add(relative, file.read())

    def lines(self, name):
        return self.files[name].decode("latin-1").splitlines()

    def write(self, path):
        for name, content in self.files.items():
            write_file(os.path.join(path, name), content)

    def write_archive(self, path):
        """Writes a .dat file, which starts with the content of all files."""
        data, directory = [], []
        offset = 0
        for name in sorted(self.files):
            content = self.files[name]
            packed = zlib.compress(content)
            stored = min(packed, content, key=len)
            data.append(stored)
            name = name.replace("/", "\\").encode("latin-1")
            directory.append(struct.pack("<i", len(name)) + name + struct.pack("<Biii", stored is packed, len(content), len(stored), offset))
            offset += len(stored)
        directory = struct.pack("<i", len(directory)) + b"".join(directory)
        write_file(path, b"".join(data) + directory + struct.pack("<ii", len(directory), offset + len(directory) + 8))

    def write_old_archive(self, path):
        """Writes a .dat file of the first Fallout, which starts with the names."""
        folders = {}
        for name in sorted(self.files):
            folder, _, file = name.upper().replace("/", "\\").rpartition("\\")
            folders.setdefault(folder or ".", []).append((file, self.files[name]))

        def key(name):
            return bytes([len(name)]) + name.encode("latin-1")

        head = struct.pack(">4i", len(folders), len(folders), 0, 0) + b"".join(map(key, folders))
        size = len(head) + sum(16 + sum(len(key(file)) + 16 for file, _ in files) for files in folders.values())
        data = []
        for files in folders.values():
            head += struct.pack(">4i", len(files), len(files), 16, 0)
            for file, content in files:
                stored, flags = content, 0x20
                if 0 < len(content) < 10000:
                    stored, flags = pack_in_chunks(content), 0x40
                head += key(file) + struct.pack(">4i", flags, size, len(content), 0 if flags == 0x20 else len(stored))
                data.append(stored)
                size += len(stored)
        write_file(path, head + b"".join(data))


class Painter:
    """Draws in the colors of the game."""

    def __init__(self, palette_file):
        self.nearest = palette_file[768 : 768 + 32768]
        self.dark = self.color(20, 20, 20)
        self.white = self.color(255, 255, 255)
        self.red = self.color(200, 0, 0)

    def color(self, r, g, b):
        return self.nearest[(r >> 3) << 10 | (g >> 3) << 5 | (b >> 3)]

    def color_of(self, name, low=60, high=170):
        """A color of its own for everything."""
        digest = hashlib.md5(name.encode()).digest()
        span = high - low
        return self.color(low + digest[0] % span, low + digest[1] % span, low // 2 + digest[2] % span)

    @staticmethod
    def draw(width, height, function):
        image = Image.new("P", (width, height), 0)
        function(ImageDraw.Draw(image))
        return image

    def box(self, width, height, color):
        return self.draw(width, height, lambda d: d.rectangle([0, 0, width - 1, height - 1], fill=color, outline=self.dark))

    def person(self, name, lying):
        body, head = self.color_of(name, 70, 200), self.color(200, 160, 120)

        def lie(d):
            d.rectangle([2, 6, 47, 17], fill=body)
            d.rectangle([48, 6, 57, 15], fill=head)

        def stand(d):
            d.rectangle([6, 14, 23, 61], fill=body)
            d.rectangle([10, 2, 19, 13], fill=head)
            d.rectangle([4, 60, 25, 62], fill=self.dark)

        return self.draw(60, 20, lie) if lying else self.draw(30, 64, stand)


NOTHING = Image.new("P", (1, 1), 0)


def frm(image, frames=1, offset=(0, 0), hexes=0):
    """A picture. With `hexes` it is an animation that covers that distance."""
    width, height = image.size
    body, starts = b"", []
    for dx, dy in HEXES if hexes else [(0, 0)]:
        starts.append(len(body))
        x = y = 0
        for index in range(1, frames + 1):
            next_x, next_y = round(dx * hexes * index / frames), round(dy * hexes * index / frames)
            body += struct.pack(">hhihh", width, height, width * height, next_x - x, next_y - y) + image.tobytes()
            x, y = next_x, next_y
    starts = (starts * 6)[:6]
    head = struct.pack(">ihhh", 4, 10, 0, frames) + struct.pack(">6h", *[offset[0]] * 6) + struct.pack(">6h", *[offset[1]] * 6)
    return head + struct.pack(">6i", *starts) + struct.pack(">i", len(body)) + body


def glyphs(font_size, height, upper):
    font = ImageFont.load_default(font_size)
    baseline = height - 2 - font.getbbox("H")[3]
    for code in range(256):
        character = chr(code) if 32 < code < 127 else ""
        character = character.upper() if upper else character
        if not character:
            yield None
            continue
        width = max(1, math.ceil(font.getlength(character)))
        image = Image.new("L", (width, height), 0)
        ImageDraw.Draw(image).text((0, baseline), character, fill=255, font=font)
        yield image


def interface_font(font_size, height, spacing, upper=False):
    records, data = b"", b""
    for glyph in glyphs(font_size, height, upper):
        if glyph is None:
            records += struct.pack(">hhi", 0, 0, len(data))
            continue
        # Without the empty rows at the top.
        levels = glyph.point(lambda value: value * 8 // 256)
        top = (levels.getbbox() or (0, height - 1))[1]
        levels = levels.crop((0, top, levels.width, height))
        records += struct.pack(">hhi", levels.width, levels.height, len(data))
        data += levels.tobytes()
    return b"AAFF" + struct.pack(">4h", height, 1, spacing, 0) + records + data


def text_font(font_size, height):
    records, data = b"", b""
    for glyph in list(glyphs(font_size, height, False))[:128]:
        records += struct.pack("<ii", glyph.width if glyph else 3, len(data))
        data += glyph.point(lambda value: 255 * (value > 127), "1").tobytes() if glyph else bytes(height)
    return struct.pack("<iiiii", 128, height, 1, 0, 0) + records + data


def messages(name, count):
    return "".join("{%d}{}{%s %d}\r\n" % (index, name, index) for index in range(count))


def names_in(lines):
    return [re.split(r"[ ,;\t]", line)[0].strip().lower() for line in lines]


def add_pictures(folder, lists, painter):
    """Draws everything that is on a list of pictures but does not exist."""

    def fill(kind, make):
        for name in names_in(lists.lines("art/%s/%s.lst" % (kind, kind))):
            path = "art/%s/%s" % (kind, name)
            if name and path not in lists.files:
                folder.add(path, make(name))

    def box(width, height, *colors):
        return lambda name: frm(painter.box(width, height, painter.color_of(name, *colors)))

    fill("tiles", lambda name: frm(painter.draw(80, 36, lambda d: d.polygon([(0, 12), (32, 35), (79, 24), (48, 0)], fill=painter.color_of(name, 70, 110)))))
    fill("walls", box(32, 70, 90, 150))
    fill("scenery", lambda name: frm(painter.box(36, 40, painter.color_of(name)), 2))
    fill("items", box(24, 14))
    fill("inven", box(56, 36))
    fill("misc", lambda name: frm(NOTHING.resize((16, 16))))
    fill("backgrnd", box(388, 200))
    fill("skilldex", box(136, 180))
    fill("heads", box(200, 200))

    # The interface is laid out around the sizes of some pictures.
    sizes = {
        "iface.frm": (640, 100), "invbox.frm": (499, 377), "loot.frm": (537, 376), "trade.frm": (480, 180), "prefscrn.frm": (640, 480),
        "pip.frm": (640, 480), "edtrcrte.frm": (640, 480), "edtredt.frm": (640, 480), "helpscrn.frm": (640, 480), "skldxbox.frm": (185, 368),
        "selchr.frm": (640, 480), "opbase.frm": (164, 217), "opbtnoff.frm": (137, 34), "opbtnon.frm": (137, 34), "menuup.frm": (26, 26),
        "menudown.frm": (26, 26), "mainmenu.frm": (640, 480), "numbers.frm": (360, 24), "bignum.frm": (336, 24),
    }

    def arrow(mirrored):
        points = [(0, 0), (0, 20), (5, 15), (12, 27), (16, 25), (9, 13), (17, 13)]
        points = [(28 - x, y) for x, y in points] if mirrored else points
        return painter.draw(29, 28, lambda d: d.polygon(points, fill=painter.white, outline=painter.dark))

    def cross(d):
        d.ellipse([3, 3, 23, 23], outline=painter.red)
        d.line([13, 0, 13, 26], fill=painter.red)
        d.line([0, 13, 26, 13], fill=painter.red)

    hexagon = painter.draw(32, 16, lambda d: d.polygon([(16, 0), (31, 4), (31, 11), (16, 15), (0, 11), (0, 4)], outline=painter.red))
    special = {
        "actarrow.frm": frm(arrow(False), offset=(14, 27)),
        "actarrom.frm": frm(arrow(True), offset=(-14, 27)),
        "actpick.frm": frm(NOTHING.resize((70, 80)), offset=(35, 79)),
        "actmenu.frm": frm(NOTHING.resize((70, 280)), offset=(35, 279)),
        "acttohit.frm": frm(NOTHING.resize((65, 27)), offset=(19, 13)),
        "acrshair.frm": frm(painter.draw(27, 27, cross), offset=(0, 13)),
        "stdarrow.frm": frm(arrow(False)),
        "blank.frm": frm(NOTHING),
    }

    def interface(name):
        if name in special:
            return special[name]
        if name.startswith("msef"):
            return frm(hexagon)
        return frm(painter.box(*sizes.get(name, (22, 21)), painter.color_of(name)))

    fill("intrface", interface)


def add_people(folder, lists, painter):
    for name in names_in(lists.lines("art/critters/critters.lst")):
        if not name:
            continue
        standing, lying = painter.person(name, False), painter.person(name, True)
        pictures = {code: frm(standing, 4) for code in "aa ae ag ai aj ak al an ao ap aq ar as au ch cj".split()}
        pictures["ab"], pictures["at"] = frm(standing, 8, hexes=2), frm(standing, 8, hexes=4)
        for code in "abcdefghijklmnop":
            pictures["b" + code], pictures["r" + code] = frm(lying, 4), frm(lying)
        if name[:2] in ("hm", "hf", "ha", "na", "nm", "nf"):
            for weapon in "defghijklm":
                for code in "abcdefghijklmn":
                    pictures[weapon + code] = frm(standing, 8, hexes=2) if code == "b" else frm(standing, 4)
        for code, content in pictures.items():
            path = "art/critters/%s%s.frm" % (name, code)
            if path not in lists.files:
                folder.add(path, content)


AMMO = {29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 95, 111, 121, 163, 274, 357, 358, 359, 360, 361, 362, 363, 382}


def add_descriptions(folder, lists):
    """Describes everything the mod only knows from Fallout 2."""
    for kind, name in enumerate(("items", "critters", "scenery", "walls", "tiles", "misc")):
        art = len(names_in(lists.lines("art/%s/%s.lst" % (name, name))))
        for index, file in enumerate(names_in(lists.lines("proto/%s/%s.lst" % (name, name)))):
            path = "proto/%s/%s" % (name, file)
            if not file or path in lists.files:
                continue
            number = index + 1
            head = struct.pack(">iii", kind << 24 | number, number * 100, kind << 24 | index % art)
            if kind == 0:
                ammo = number in AMMO
                head += struct.pack(">iiIIiiiiiii", 0, 0, 8, 0xA000, -1, 4 if ammo else 5, 1, 1, 1, 10, 7 << 24) + b"0"
                head += struct.pack(">6i", 8, 24, 0, 0, 1, 1) if ammo else struct.pack(">iii", -1, 0, 0)
            elif kind == 2:
                head += struct.pack(">iiIIiii", 0, 0, 0x20000000, 0, -1, 5, 0) + b"0" + struct.pack(">i", 0)
            elif kind == 3:
                head += struct.pack(">iiIIii", 0, 0, 0, 0, -1, 0)
            elif kind == 4:
                head += struct.pack(">IIii", 0, 0, -1, 0)
            elif kind == 5:
                head += struct.pack(">iiII", 0, 0, 0x20000000, 0)
            else:
                continue
            folder.add(path, head)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mod", help="a copy of the Fallout Et Tu repository")
    parser.add_argument("output", help="where to put the folders of the games")
    parser.add_argument("--set-up", action="store_true", help="put the mod into the Fallout 2 folder, ready to play, like on a computer")
    arguments = parser.parse_args()

    et_tu = os.path.join(arguments.mod, "Fallout2", "Fallout1in2")
    base = os.path.join(et_tu, "mods", "fo1_base")

    # What there is already, to find out what is missing.
    mod = Folder()
    mod.add_tree(base, skip=("sound/",))
    painter = Painter(mod.files["color.pal"])

    # Fallout 2, as far as the mod needs it.
    master = Folder()
    master.add("color.pal", mod.files["color.pal"])
    for index in range(2):
        master.add("font%d.fon" % index, text_font(9, 11))
        master.add("font%d.aaf" % index, interface_font(9, 10, 3))
    master.add("font2.aaf", interface_font(11, 12, 4))
    master.add("font3.aaf", interface_font(13, 14, 5, upper=True))
    master.add("font4.aaf", interface_font(17, 18, 6, upper=True))
    for name in ("skilldex", "inventry", "item", "script", "lsgame", "automap", "dbox", "editor", "proto"):
        master.add("text/english/game/%s.msg" % name, messages(name, 1400))
    for kind in ("item", "crit", "scen", "wall", "tile", "misc"):
        master.add("text/english/game/pro_%s.msg" % kind, messages(kind, 4000))
    add_descriptions(master, mod)

    critter = Folder()
    add_people(critter, mod, painter)

    # What the installer of the mod gets from the first Fallout. Everything that
    # is not on its list has to be in Fallout 2.
    pictures = Folder()
    add_pictures(pictures, mod, painter)
    with open(os.path.join(arguments.mod, "Tools", "UndatUI", "undat_files.txt"), encoding="latin-1") as file:
        listed = [line.strip().lower().replace("\\", "/") for line in file if line.strip()]
    first = Folder()
    for name in listed:
        # Movies that are not there are skipped, while broken ones are not.
        if not name.endswith(".mve"):
            first.add(name, pictures.files.pop(name, b"a stand-in for " + name.encode("latin-1")))
    for name, content in pictures.files.items():
        master.add(name, content)

    fallout = os.path.join(arguments.output, "Fallout")
    fallout2 = os.path.join(arguments.output, "Fallout 2")
    for folder in (fallout, fallout2):
        shutil.rmtree(folder, ignore_errors=True)

    extra = Folder()
    extra.add("readme.txt", "This is not needed for the mod.")
    extra.files.update(first.files)
    extra.write_old_archive(os.path.join(fallout, "MASTER.DAT"))
    write_file(os.path.join(fallout, "CRITTER.DAT"), b"not needed for the mod")
    write_file(os.path.join(fallout, "falloutw.exe"), b"not needed on an iPad")

    master.write_archive(os.path.join(fallout2, "master.dat"))
    critter.write_archive(os.path.join(fallout2, "critter.dat"))
    # A bit of what else there is on a computer, which should stay there.
    for name in ("fallout2.exe", "Extras/Manual.pdf"):
        write_file(os.path.join(fallout2, name), b"not needed on an iPad")

    if not arguments.set_up:
        return

    target = os.path.join(fallout2, "Fallout1in2")
    for name in ("Fallout2.cfg", "ddraw.ini", "f2_res.ini", "config", os.path.join("data", "config"), os.path.join("mods", "mods_order.txt"), os.path.join("mods", "sfall-mods.ini")):
        source = os.path.join(et_tu, name)
        if os.path.isdir(source):
            shutil.copytree(source, os.path.join(target, name))
        elif os.path.exists(source):
            os.makedirs(os.path.dirname(os.path.join(target, name)), exist_ok=True)
            shutil.copyfile(source, os.path.join(target, name))
    mod.write(os.path.join(target, "mods", "fo1_base"))
    first.write(os.path.join(target, "data"))
    for name in ("Fallout2.exe", "ddraw.dll"):
        write_file(os.path.join(target, name), b"not needed on an iPad")


if __name__ == "__main__":
    main()
