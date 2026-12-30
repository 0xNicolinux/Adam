"""Escreve um .sprite.luau, o arquivo que diz à Adam onde está cada movimento em uma imagem."""

import re


def game_path(image):
    """O caminho a partir da pasta do jogo, que é a que tem game.luau."""
    image = image.resolve()
    for folder in image.parents:
        if (folder / "game.luau").exists():
            return image.relative_to(folder).as_posix()
    return image.name


def write(output, across, cell, clips, tall, foot, middle=0):
    """clips: {nome: (números dos quadros, quadros por segundo)}. A imagem tem across quadros por linha."""
    lines = []
    for name, (frames, rate) in clips.items():
        key = name if re.fullmatch(r"[A-Za-z_]\w*", name) else f'["{name}"]'
        spots = [f"{{ {k % across}, {k // across} }}" for k in frames]
        lines.append(f"\t\t{key} = {{ frames = {{ {', '.join(spots)} }}, rate = {rate:g} }},")
    image = output.with_suffix(".png")
    target = output.parent / (output.name + ".sprite.luau")
    target.write_text(f'return {{\n\timage = "{game_path(image)}",\n\tcell = {cell[1]}, cellWidth = {cell[0]},\n'
                      f"\ttall = {tall:.4g}, foot = {foot:g}, middle = {middle:g},\n\tclips = {{\n" + "\n".join(lines)
                      + "\n\t},\n}\n", encoding="utf8")
    return str(target)
