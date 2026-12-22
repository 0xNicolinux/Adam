"""Copy old UniGLTF files, correcting a non-root scene reference on import."""
import argparse
import json
from pathlib import Path
import struct


def prepare(src, dest):
    raw=src.read_bytes()
    magic,version,total,sz,chunk=struct.unpack_from("<4sIII4s",raw)
    if (magic,version,total,chunk)!=(b"glTF",2,len(raw),b"JSON"):
        raise ValueError("invalid GLB header")
    doc=json.loads(raw[20:20+sz])
    if doc["asset"].get("generator","").startswith("UniGLTF-"):
        for scene in doc.get("scenes",[]):
            for index,node in enumerate(doc["nodes"]):
                if node.get("name")=="tmpParent" and node.get("children")==scene.get("nodes"):
                    scene["nodes"]=[index]
        js=json.dumps(doc,separators=(",",":")).encode()
        js+=b" "*(-len(js)%4)
        raw=struct.pack("<4sIII4s",magic,2,total-sz+len(js),len(js),chunk)+js+raw[20+sz:]
    with dest.open("xb") as out:
        out.write(raw)


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("input",type=Path)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    prepare(args.input,args.output)
