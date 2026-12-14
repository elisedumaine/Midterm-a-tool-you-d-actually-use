"""Paint the night sky's textures: the Milky Way and the Moon (numpy, no Unreal).

Both are equirectangular maps (u = azimuth, v = elevation from +90 at the top
to -90 at the bottom), matching the UV spheres made by lowpoly_sky.py.
Unreal's Python has no numpy, so run this with Houdini's Python:

    "C:/Program Files/Side Effects Software/Houdini 22.0.429/python313/python.exe" Tools/make_sky_textures.py

Writes Media/Sky/T_IWB_MilkyWay.png and Media/Sky/T_IWB_Moon.png.
"""
import os
import struct
import zlib

import numpy as np

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Media", "Sky")


def write_png(path, rgb):
    """rgb: float array (H, W, 3) in 0..1, written as 8-bit sRGB."""
    srgb = np.where(rgb <= 0.0031308, rgb * 12.92, 1.055 * np.power(np.clip(rgb, 0, None), 1 / 2.4) - 0.055)
    data = (np.clip(srgb, 0, 1) * 255 + 0.5).astype(np.uint8)
    h, w, _ = data.shape
    raw = b"".join(b"\x00" + data[y].tobytes() for y in range(h))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as handle:
        handle.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def directions(w, h):
    """Unit direction of every pixel centre."""
    az = (np.arange(w) + 0.5) / w * 2 * np.pi
    el = np.pi / 2 - (np.arange(h) + 0.5) / h * np.pi
    az, el = np.meshgrid(az, el)
    return np.stack([np.cos(el) * np.cos(az), np.cos(el) * np.sin(az), np.sin(el)], axis=-1)


def value_noise(points, scale, seed):
    """Smooth 3D value noise at points (..., 3), roughly in -1..1."""
    rng = np.random.default_rng(seed)
    size = 64
    lattice = rng.uniform(-1, 1, (size, size, size))
    p = points * scale + 1000.0
    i = np.floor(p).astype(np.int64)
    f = p - i
    f = f * f * (3 - 2 * f)
    total = 0.0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                weight = (np.where(dx, f[..., 0], 1 - f[..., 0]) * np.where(dy, f[..., 1], 1 - f[..., 1])
                          * np.where(dz, f[..., 2], 1 - f[..., 2]))
                total = total + weight * lattice[(i[..., 0] + dx) % size, (i[..., 1] + dy) % size, (i[..., 2] + dz) % size]
    return total


def fbm(points, scale, seed, octaves=5):
    total, amplitude, norm = 0.0, 1.0, 0.0
    for octave in range(octaves):
        total = total + amplitude * value_noise(points, scale * 2 ** octave, seed + octave)
        norm += amplitude
        amplitude *= 0.5
    return total / norm


def milky_way(w=4096, h=2048):
    d = directions(w, h)
    # The galactic plane: a great circle tilted across the sky.
    normal = np.array([0.35, -0.55, 0.76]); normal /= np.linalg.norm(normal)
    e1 = np.cross(normal, [0.0, 0.0, 1.0]); e1 /= np.linalg.norm(e1)
    e2 = np.cross(normal, e1)
    b = np.arcsin(np.clip(d @ normal, -1, 1))                 # galactic latitude
    l = np.arctan2(d @ e2, d @ e1)                            # galactic longitude, core at 0
    core = np.exp(-(l / 0.55) ** 2)
    clouds = fbm(d, 3.0, 11)
    fine = fbm(d, 14.0, 23, 4)
    warp = 0.05 * fbm(d, 2.0, 5, 3)
    width = 0.13 + 0.10 * core + 0.04 * clouds
    band = np.exp(-((b + warp) / width) ** 2)
    glow = band * (0.45 + 0.55 * np.clip(0.5 + clouds, 0, 1)) * (0.6 + 0.4 * np.clip(0.5 + fine, 0, 1))
    glow *= 0.55 + 1.8 * core
    # The dark rift: dust lanes along the middle, torn by noise.
    lane = np.exp(-((b - 0.015 + 0.04 * fbm(d, 6.0, 41, 3)) / (0.035 + 0.03 * core)) ** 2)
    torn = np.clip(0.55 + 1.2 * fbm(d, 9.0, 43, 4), 0, 1)
    glow *= 1.0 - 0.85 * lane * torn
    # A faint wide halo around the band.
    glow += 0.05 * np.exp(-(b / (0.45 + 0.2 * core)) ** 2) * (0.7 + 0.3 * clouds)
    warm = np.array([1.0, 0.82, 0.62]); cool = np.array([0.66, 0.76, 1.0])
    colour = glow[..., None] * (cool + (warm - cool) * np.clip(core * 1.3, 0, 1)[..., None])
    # Little pink and teal nebulae scattered in the band.
    pink = np.clip(fbm(d, 20.0, 61, 3) * 3.0 - 1.1, 0, 1) * band
    teal = np.clip(fbm(d, 16.0, 67, 3) * 3.0 - 1.2, 0, 1) * band
    colour += pink[..., None] * np.array([0.9, 0.25, 0.45]) * 0.6 + teal[..., None] * np.array([0.2, 0.6, 0.7]) * 0.35
    # Thousands of faint stars, crowded in the band.
    rng = np.random.default_rng(7)
    chance = (0.004 + 0.05 * band) * np.cos(np.arcsin(d[..., 2])) ** 0.0
    mask = rng.random((h, w)) < chance
    stars = np.where(mask, rng.random((h, w)) ** 3 * 1.6, 0.0)
    tint = rng.uniform(-1, 1, (h, w))
    star_colour = np.stack([1 + 0.25 * tint, np.ones_like(tint), 1 - 0.3 * tint], axis=-1)
    colour += stars[..., None] * star_colour
    return np.clip(colour * 0.75, 0, 1)


def moon(w=1024, h=512):
    d = directions(w, h)
    rng = np.random.default_rng(3)
    base = 0.66 + 0.07 * fbm(d, 8.0, 101, 5)
    # Maria: big dark smooth seas, mostly on one side.
    seas = np.clip(fbm(d, 1.6, 111, 4) * 2.4 + 0.25 * d[..., 0] - 0.05, 0, 1)
    albedo = base * (1.0 - 0.55 * np.clip(seas * 1.4, 0, 1))
    # Craters: dark floors, bright rims, a few with bright rays.
    for index in range(260):
        centre = rng.normal(size=3); centre /= np.linalg.norm(centre)
        radius = 0.015 + 0.11 * rng.random() ** 3
        distance = np.arccos(np.clip(d @ centre, -1, 1)) / radius
        floor = np.clip(1 - distance, 0, 1) ** 0.5
        rim = np.exp(-((distance - 1.0) / 0.18) ** 2)
        albedo = albedo * (1 - 0.12 * floor) + 0.05 * rim
        if index < 6:
            rays = np.clip(np.sin(np.arctan2(d @ np.cross(centre, [0, 0, 1]), d[..., 2]) * 23.0), 0, 1)
            albedo += 0.08 * rays * np.exp(-distance / 6.0) * (distance > 1)
    albedo += 0.04 * fbm(d, 40.0, 131, 3)
    colour = np.clip(albedo, 0, 1)[..., None] * np.array([1.0, 0.97, 0.92])
    return np.clip(colour, 0, 1)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    write_png(os.path.join(OUT, "T_IWB_MilkyWay.png"), milky_way())
    write_png(os.path.join(OUT, "T_IWB_Moon.png"), moon())
    print("written", OUT)
