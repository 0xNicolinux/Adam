"""Escreve modelos .glb e imagens .png pequenos, e lê as capturas."""
import json
import struct
import zlib


def figura(largura, altura, cor):
    """Um .png em que cor(x, y) dá vermelho, verde, azul e opacidade."""
    def bloco(nome, dados):
        return struct.pack(">I", len(dados)) + nome + dados + struct.pack(">I", zlib.crc32(nome + dados))
    # Sem filtro: maior no disco, mas le_png abre na hora.
    cru = b"".join(b"\0" + b"".join(bytes(cor(x, y)) for x in range(largura)) for y in range(altura))
    return (b"\x89PNG\r\n\x1a\n" + bloco(b"IHDR", struct.pack(">IIBBBBB", largura, altura, 8, 6, 0, 0, 0)) +
            bloco(b"IDAT", zlib.compress(cru, 9)) + bloco(b"IEND", b""))


def le_png(caminho):
    """Largura, altura e linhas de (r, g, b), para os PNGs que a Adam grava."""
    dados = caminho.read_bytes()
    largura, altura, bits, tipo = struct.unpack(">IIBB", dados[16:26])
    canais = 4
    assert (bits, tipo) == (8, 6)
    corpo, i = b"", 8
    while i < len(dados):
        tamanho, nome = struct.unpack(">I4s", dados[i:i + 8])
        if nome == b"IDAT":
            corpo += dados[i + 8:i + 8 + tamanho]
        i += tamanho + 12
    cru, passo = zlib.decompress(corpo), largura * canais
    linhas, antes = [], bytearray(passo)
    for y in range(altura):
        filtro, linha = cru[y * (passo + 1)], bytearray(cru[y * (passo + 1) + 1:(y + 1) * (passo + 1)])
        for x in range(passo if filtro else 0):  # com --raw não há filtro, e abrir é imediato
            a = linha[x - canais] if x >= canais else 0
            b, c = antes[x], antes[x - canais] if x >= canais else 0
            if filtro == 1:
                linha[x] = (linha[x] + a) & 255
            elif filtro == 2:
                linha[x] = (linha[x] + b) & 255
            elif filtro == 3:
                linha[x] = (linha[x] + (a + b) // 2) & 255
            elif filtro == 4:
                p = a + b - c
                perto = min((a, b, c), key=lambda v: abs(p - v))
                linha[x] = (linha[x] + perto) & 255
        linhas.append(list(zip(linha[0::4], linha[1::4], linha[2::4])))
        antes = linha
    return largura, altura, linhas


def malha(pontos, faces, uv=()):
    """Um .glb com uma peça só. Todo normal olha para +z: aqui a luz não importa."""
    pontos_soltos = [n for ponto in pontos for n in ponto]
    indices = [i for face in faces for i in face]
    blocos = [struct.pack(f"<{len(pontos_soltos)}f", *pontos_soltos),
              struct.pack(f"<{len(pontos_soltos)}f", *(0, 0, 1) * len(pontos)),
              struct.pack(f"<{len(indices)}I", *indices)]
    if uv:
        blocos.append(struct.pack(f"<{len(uv) * 2}f", *(n for par in uv for n in par)))
    corpo = b"".join(blocos)
    tipos = [(5126, len(pontos), "VEC3"), (5126, len(pontos), "VEC3"), (5125, len(indices), "SCALAR")] + [(5126, len(uv), "VEC2")] * bool(uv)
    atributos = {"POSITION": 0, "NORMAL": 1, **({"TEXCOORD_0": 3} if uv else {})}
    texto = json.dumps({
        "asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": [{"attributes": atributos, "indices": 2}]}],
        "buffers": [{"byteLength": len(corpo)}],
        "bufferViews": [{"buffer": 0, "byteOffset": sum(map(len, blocos[:i])), "byteLength": len(bloco)}
                        for i, bloco in enumerate(blocos)],
        "accessors": [{"bufferView": i, "componentType": tipo, "count": quantos, "type": forma}
                      for i, (tipo, quantos, forma) in enumerate(tipos)]}).encode()
    texto += b" " * (-len(texto) % 4)
    return (struct.pack("<4sIIII", b"glTF", 2, 28 + len(texto) + len(corpo), len(texto), 0x4E4F534A) + texto +
            struct.pack("<II", len(corpo), 0x004E4942) + corpo)
