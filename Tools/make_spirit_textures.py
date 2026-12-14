"""Paint the forest spirits' mask (numpy, no Unreal): ivory, two closed crescent eyes, a soft blush,
and a mark on the forehead kept in the alpha channel (the material lights it in the god's colour).

    "C:/Program Files/Side Effects Software/Houdini 22.0.429/python313/python.exe" Tools/make_spirit_textures.py

Writes Media/Spirits/T_IWB_SpiritMask.png (RGBA).  u goes from the mask's left to its right, v from top to bottom.
"""
import os
import struct
import zlib

import numpy as np

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Media", "Spirits")


def write_png(path, rgba):
    srgb = rgba.copy()
    rgb = srgb[..., :3]
    srgb[..., :3] = np.where(rgb <= 0.0031308, rgb * 12.92, 1.055 * np.power(np.clip(rgb, 0, None), 1 / 2.4) - 0.055)
    data = (np.clip(srgb, 0, 1) * 255 + 0.5).astype(np.uint8)
    h, w, _ = data.shape
    raw = b"".join(b"\x00" + data[y].tobytes() for y in range(h))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as handle:
        handle.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def smooth(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def mask(size=1024):
    v, u = np.mgrid[0:size, 0:size].astype(np.float64) / size
    # Ivory, a little warmer towards the chin, faintly shaded at the edges.
    ivory = np.array([0.93, 0.9, 0.84])
    warm = np.array([0.95, 0.86, 0.8])
    colour = ivory + (warm - ivory) * smooth(0.4, 1.0, v)[..., None]
    edge = np.sqrt((u - 0.5) ** 2 + (v - 0.52) ** 2)
    colour *= (1.0 - 0.12 * smooth(0.3, 0.5, edge))[..., None]
    # Two closed eyes: thin crescents curving downwards, like a smile asleep.
    ink = np.zeros_like(u)
    for cx in (0.33, 0.67):
        cy = 0.47
        d = np.sqrt(((u - cx) / 1.15) ** 2 + (v - cy) ** 2)
        ring = 1.0 - smooth(0.006, 0.013, np.abs(d - 0.07))
        lower = smooth(cy - 0.005, cy + 0.02, v)
        across = 1.0 - smooth(0.06, 0.075, np.abs(u - cx))
        ink = np.maximum(ink, ring * lower * across)
        # Lashes: three tiny strokes under each eye.
        for k in (-0.035, 0.0, 0.035):
            lx, ly = cx + k, cy + 0.085
            stroke = (1.0 - smooth(0.003, 0.006, np.abs(u - lx - (v - ly) * 0.3 * np.sign(k + 1e-6)))) * \
                     (1.0 - smooth(0.0, 0.012, np.abs(v - ly)))
            ink = np.maximum(ink, stroke * 0.85)
    colour = colour * (1.0 - ink[..., None]) + np.array([0.12, 0.1, 0.12]) * ink[..., None]
    # A soft blush on each cheek.
    for cx in (0.27, 0.73):
        blush = np.exp(-(((u - cx) / 0.075) ** 2 + ((v - 0.63) / 0.045) ** 2))
        colour = colour * (1.0 - 0.35 * blush[..., None]) + np.array([0.95, 0.55, 0.55]) * 0.35 * blush[..., None]
    # The mark on the forehead (alpha): a small drop with a thin crescent above it.
    mark = np.exp(-(((u - 0.5) / 0.03) ** 2 + ((v - 0.26) / 0.045) ** 2)) ** 2
    arc = np.sqrt((u - 0.5) ** 2 + (v - 0.27) ** 2)
    mark = np.maximum(mark, (1.0 - smooth(0.004, 0.009, np.abs(arc - 0.085))) * smooth(0.25, 0.2, v))
    mark = np.clip(mark, 0, 1)
    colour = colour * (1.0 - 0.6 * mark[..., None]) + 0.6 * mark[..., None]
    return np.concatenate([np.clip(colour, 0, 1), mark[..., None]], axis=-1)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    write_png(os.path.join(OUT, "T_IWB_SpiritMask.png"), mask())
    print("written", OUT)
