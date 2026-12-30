"""Converte .aseprite em PNG e .sprite.luau, sem precisar do Aseprite instalado.

    python3 tools/aseprite.py heroi.aseprite ../nome/assets/heroi --tall 1.8

Cada etiqueta vira um movimento. A fatia com pivô, se houver, diz onde ficam os pés; --tall é a altura do quadro
inteiro em metros. Lê camadas visíveis com a mistura normal. Camadas com outra mistura e mapas de blocos são
recusados: exporte pelo Aseprite.
"""

import argparse
import json
import math
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sprite import write  # noqa: E402


class Reader:
    def __init__(self, data, at=0):
        self.data, self.at = data, at

    def take(self, form):
        values = struct.unpack_from("<" + form, self.data, self.at)
        self.at += struct.calcsize("<" + form)
        return values if len(values) > 1 else values[0]

    def text(self):
        size = self.take("H")
        self.at += size
        return self.data[self.at - size:self.at].decode("utf8")


def parse(data):
    r = Reader(data)
    _, magic, count, w, h, depth, flags, _ = r.take("IHHHHHIH")
    if magic != 0xA5E0:
        raise ValueError("não é um arquivo .aseprite")
    r.at = 28
    clear = r.take("B")
    r.at = 128
    palette, layers, frames, tags, slices = {}, [], [], [], []
    for number in range(count):
        start = r.at
        size, _, old, ms, _, new = r.take("IHHHHI")
        frame = {"ms": ms, "cels": {}}
        frames.append(frame)
        last, owners = None, []  # a quem pertence o próximo "user data"
        for _ in range(new or old):
            begin = r.at
            length, kind = r.take("IH")
            end = begin + length
            if kind == 0x2004:  # camada
                flag, sort, level, _, _, blend, alpha, _, _, _ = r.take("HHHHHHBBBB")
                last = {"name": r.text(), "show": bool(flag & 1), "group": sort == 1, "level": level, "blend": blend,
                        "alpha": alpha if flags & 1 else 255, "data": "", "sort": sort}
                layers.append(last)
            elif kind == 0x2005:  # cel
                layer, x, y, alpha, sort, z = r.take("HhhBHh")
                r.at += 5
                if sort == 1:
                    last = dict(frames[r.take("H")]["cels"][layer], data="")
                    last["alpha"] = alpha
                elif sort in (0, 2):
                    cw, ch = r.take("HH")
                    raw = r.data[r.at:end]
                    last = {"x": x, "y": y, "alpha": alpha, "w": cw, "h": ch, "data": "",
                            "pixels": zlib.decompress(raw) if sort == 2 else raw}
                else:
                    raise ValueError("há um mapa de blocos: exporte pelo Aseprite")
                last["z"] = z
                frame["cels"][layer] = last
            elif kind == 0x2019:  # paleta
                _, first, final = r.take("III")
                r.at += 8
                for k in range(first, final + 1):
                    named, *color = r.take("HBBBB")
                    palette[k] = tuple(color)
                    if named & 1:
                        r.text()
            elif kind in (0x0004, 0x0011) and not palette:
                k = 0
                for _ in range(r.take("H")):
                    skip, many = r.take("BB")
                    k += skip
                    for _ in range(many or 256):
                        c = r.take("BBB")
                        palette[k] = (*(c if kind == 4 else [v * 255 // 63 for v in c]), 255)
                        k += 1
            elif kind == 0x2018:  # etiquetas
                many = r.take("H")
                r.at += 8
                for _ in range(many):
                    a, b, way, times = r.take("HHBH")
                    r.at += 10
                    tags.append({"name": r.text(), "from": a, "to": b, "direction":
                                 ("forward", "reverse", "pingpong", "pingpong_reverse")[way]}
                                | ({"repeat": str(times)} if times else {}))
                owners = [{"data": ""} for _ in tags]
            elif kind == 0x2022:  # fatia
                many, flag, _ = r.take("III")
                item = {"name": r.text(), "keys": []}
                for _ in range(many):
                    f, x, y, sw, sh = r.take("IiiII")
                    key = {"frame": f, "bounds": {"x": x, "y": y, "w": sw, "h": sh}}
                    if flag & 1:
                        r.at += 16
                    if flag & 2:
                        px, py = r.take("ii")
                        key["pivot"] = {"x": px, "y": py}
                    item["keys"].append(key)
                slices.append(item)
                last = {}
            elif kind == 0x2020:  # texto livre
                target = owners.pop(0) if owners else last
                if r.take("I") & 1 and target is not None:
                    target["data"] = r.text()
            r.at = end
        r.at = start + size
    return w, h, depth, clear, palette, layers, frames, tags, slices


def compose(w, h, depth, clear, palette, layers, frame):
    """Um quadro inteiro em RGBA, com as camadas visíveis na ordem."""
    out = bytearray(w * h * 4)
    above, seen = [], []  # visibilidade dos grupos acima
    for index, layer in enumerate(layers):
        del above[layer["level"]:]
        above.append(layer["show"] and all(above))
        cel = frame["cels"].get(index)
        if above[-1] and not layer["group"] and cel:
            seen.append((index + cel["z"], cel["z"], layer, cel))
    for _, _, layer, cel in sorted(seen, key=lambda item: item[:2]):
        if layer["blend"]:
            raise ValueError(f'a camada "{layer["name"]}" não usa a mistura normal: exporte pelo Aseprite')
        size, gain = depth // 8, layer["alpha"] * cel["alpha"] / 65025
        for y in range(max(0, -cel["y"]), min(cel["h"], h - cel["y"])):
            for x in range(max(0, -cel["x"]), min(cel["w"], w - cel["x"])):
                at = (y * cel["w"] + x) * size
                p = cel["pixels"][at:at + size]
                if size == 1:
                    if p[0] == clear:
                        continue
                    p = palette.get(p[0], (0, 0, 0, 0))
                elif size == 2:
                    p = (p[0], p[0], p[0], p[1])
                a = p[3] / 255 * gain
                if a <= 0:
                    continue
                to = ((cel["y"] + y) * w + cel["x"] + x) * 4
                below = out[to + 3] / 255 * (1 - a)
                total = a + below
                for c in range(3):
                    out[to + c] = round((p[c] * a + out[to + c] * below) / total)
                out[to + 3] = round(total * 255)
    return bytes(out)


def png(path, w, h, pixels):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    lines = b"".join(b"\0" + pixels[y * w * 4:(y + 1) * w * 4] for y in range(h))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(lines, 9)) + chunk(b"IEND", b""))


def convert(source, output, tall):
    w, h, depth, clear, palette, layers, frames, tags, slices = parse(source.read_bytes())
    pictures = [compose(w, h, depth, clear if depth == 8 else None, palette, layers, f) for f in frames]
    across = max(1, math.ceil(math.sqrt(len(frames) * h / w)))
    down = math.ceil(len(frames) / across)
    sheet = bytearray(across * w * down * h * 4)
    for k, picture in enumerate(pictures):
        for y in range(h):
            at = ((k // across * h + y) * across * w + k % across * w) * 4
            sheet[at:at + w * 4] = picture[y * w * 4:(y + 1) * w * 4]
    png(output.with_suffix(".png"), across * w, down * h, bytes(sheet))
    clips = {}
    for tag in tags or [{"name": "idle", "from": 0, "to": len(frames) - 1, "direction": "forward"}]:
        order = list(range(tag["from"], tag["to"] + 1))
        if tag["direction"].endswith("reverse"):
            order.reverse()
        if tag["direction"].startswith("pingpong"):
            order += order[-2:0:-1]
        # O arquivo da Adam tem um ritmo por movimento: um quadro mais demorado entra mais vezes.
        step = min(frames[k]["ms"] for k in order)
        order = [k for k in order for _ in range(max(1, round(frames[k]["ms"] / step)))]
        clips[tag["name"]] = (order, round(1000 / step, 2))
    pivot = next((s["keys"][0]["pivot"] | {"at": s["keys"][0]["bounds"]} for s in slices if "pivot" in s["keys"][0]), None)
    foot = h - pivot["at"]["y"] - pivot["y"] if pivot else 0
    middle = pivot["at"]["x"] + pivot["x"] - w / 2 if pivot else 0
    made = write(output, across, (w, h), clips, tall, foot, middle)
    lost = [layer["name"] for n, layer in enumerate(layers) if any(f["cels"].get(n, {}).get("data") for f in frames)]
    return {"output": made, "frames": len(frames), "size": [w, h], "clips": list(clips)} | (
        {"aviso": f"o texto livre das camadas {', '.join(lost)} não foi levado"} if lost else {})


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path, help="caminho sem extensão")
    parser.add_argument("--tall", type=float, default=1, help="altura do quadro inteiro, em metros")
    args = parser.parse_args()
    try:
        print(json.dumps(convert(args.source, args.output, args.tall), ensure_ascii=False))
    except (OSError, ValueError, struct.error, zlib.error, KeyError) as error:
        parser.error(f"{args.source}: {error}")


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf8")
    main()
