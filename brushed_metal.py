"""Génère des textures de métal brossé raccordables (tileable) : albedo + rugosité.

Brossage horizontal (axe U). Toutes les convolutions sont circulaires (FFT),
donc les textures se raccordent sans couture en U et en V.
"""
import sys
import numpy as np
from PIL import Image

SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 2048
OUT = sys.argv[2] if len(sys.argv) > 2 else "out"
rng = np.random.default_rng(42)


def circ_blur(img, sx, sy):
    """Flou gaussien anisotrope circulaire (sigma en pixels) via FFT."""
    h, w = img.shape
    fy = np.fft.fftfreq(h)[:, None]
    fx = np.fft.fftfreq(w)[None, :]
    k = np.exp(-2 * (np.pi ** 2) * ((fx * sx) ** 2 + (fy * sy) ** 2))
    return np.real(np.fft.ifft2(np.fft.fft2(img) * k))


def norm(a):
    a = a - a.mean()
    return a / (a.std() + 1e-9)


def brushed_field(size):
    # Stries fines : bruit fortement étiré en U
    fine = norm(circ_blur(rng.standard_normal((size, size)), 220, 0.6))
    # Stries moyennes
    mid = norm(circ_blur(rng.standard_normal((size, size)), 600, 2.5))
    # Ondulation lente basse fréquence (variations d'éclairage du brossage)
    low = norm(circ_blur(rng.standard_normal((size, size)), size / 6, size / 10))
    # Rayures rares plus marquées
    scratches = np.zeros((size, size))
    for _ in range(size // 12):
        y = rng.integers(0, size)
        x0 = rng.integers(0, size)
        length = rng.integers(size // 8, size // 2)
        xs = (x0 + np.arange(length)) % size
        scratches[y, xs] += rng.uniform(0.5, 1.0) * np.hanning(length)
    scratches = norm(circ_blur(scratches, 1.5, 0.5))
    # Micro-grain isotrope
    grain = norm(circ_blur(rng.standard_normal((size, size)), 0.7, 0.7))
    return fine * 0.55 + mid * 0.30 + low * 0.25 + scratches * 0.12 + grain * 0.06


def srgb_to_lin(c):
    c = np.asarray(c, dtype=float) / 255.0
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lin_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


FINISHES = {
    # nom: (couleur de base sRGB, amplitude de variation, rugosité moyenne, amplitude rugosité)
    "noir":      ((28, 28, 30),    0.30, 0.42, 0.10),
    "argent":    ((178, 180, 183), 0.10, 0.32, 0.08),
    "champagne": ((196, 176, 140), 0.10, 0.34, 0.08),
    "acajou":    ((104, 44, 30),   0.22, 0.48, 0.10),
}

field = brushed_field(SIZE)
for name, (rgb, amp, rough, rough_amp) in FINISHES.items():
    base = srgb_to_lin(rgb)
    lum = 1.0 + amp * np.clip(field / 3.0, -1, 1) * 1.6
    albedo = lin_to_srgb(base[None, None, :] * lum[..., None])
    Image.fromarray((albedo * 255 + 0.5).astype(np.uint8), "RGB").save(
        f"{OUT}/metal_brosse_{name}_{SIZE}.png", optimize=True)
    r = np.clip(rough - rough_amp * np.clip(field / 3.0, -1, 1), 0, 1)
    Image.fromarray((r * 255 + 0.5).astype(np.uint8), "L").save(
        f"{OUT}/metal_brosse_{name}_{SIZE}_rugosite.png", optimize=True)

# Carte de normales commune (dérivées circulaires -> raccordable)
height = circ_blur(field, 1.0, 1.0)
dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5
dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.5
strength = 0.35
n = np.dstack([-dx * strength, -dy * strength, np.ones_like(dx)])
n /= np.linalg.norm(n, axis=2, keepdims=True)
Image.fromarray(((n * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8), "RGB").save(
    f"{OUT}/metal_brosse_{SIZE}_normales.png", optimize=True)
print("ok")
