"""Living Water: a seamless, physically based replacement for GTA IV's water ripple texture (pc/textures/water.wtd ->
waterclear, 256 x 256 DXT5, grey wave luminance the water shader reads as small-scale relief).

The original is a photo with a visible tiling seam and a single mip level (shimmers at distance). This one is a
periodic short-wave sea (capillary-gravity spectrum k^-4 with a wind spread, the same as our RTX ripple normals),
lit from above like the photo so crests read bright, matched to the original's brightness statistics, with a full
mip chain.
Usage: python gen_waterclear.py <phone tools dir (rsc, dxt, genphone)> <out water.wtd> [preview.png]
"""
import sys, math, struct, zlib
import numpy as np
from PIL import Image

sys.path.insert(0, sys.argv[1])
import dxt
from genphone import build_wtd, write_rsc

N, L = 256, 4.0                 # texels, metres per tile
rng = np.random.default_rng(1913)
dk = 2 * math.pi / L
idx = np.fft.fftfreq(N, 1.0 / N)
kx, ky = np.meshgrid(idx * dk, idx * dk)
k = np.sqrt(kx ** 2 + ky ** 2)
kmin, kmax = 2 * math.pi / 1.0, 2 * math.pi / 0.05
ks = np.where(k > 0, k, 1.0)
wind = math.radians(90.0)  # crests run along the texture's x, like the original
th = np.arctan2(ky, kx) - wind
# wind waves: long crests across the wind (narrow directional spread, cos^10 one-sided + a little cross sea)
spread = np.maximum(np.cos(th), 0.0) ** 6 + 0.06
band = (k >= kmin) & (k <= kmax)
kp = 2 * math.pi / 0.25                                   # peak wavelength ~0.7 m (short wind waves)
peak = np.exp(-1.25 * (kp / ks) ** 2) * 3.0 ** np.exp(-((np.sqrt(ks / kp) - 1) ** 2) / (2 * 0.08 ** 2))
F = np.where(band, ks ** -4 * peak * spread, 0.0)
H = (rng.normal(size=k.shape) + 1j * rng.normal(size=k.shape)) * np.sqrt(F)
h = np.real(np.fft.ifft2(H))
sx = np.real(np.fft.ifft2(1j * kx * H)); sy = np.real(np.fft.ifft2(1j * ky * H))

# choppy crests (Tessendorf horizontal displacement): resample the sea at x - lambda * D(x), sharp crests, flat troughs
dxm = np.real(np.fft.ifft2(-1j * kx / ks * H)); dym = np.real(np.fft.ifft2(-1j * ky / ks * H))
lam = 0.45 / max(np.sqrt((dxm ** 2 + dym ** 2).mean()) * N / L, 1e-6)
def warp(f):
    yy, xx = np.mgrid[0:N, 0:N].astype(float)
    u = (xx - lam * dxm * N / L) % N; v = (yy - lam * dym * N / L) % N
    x0 = np.floor(u).astype(int); y0 = np.floor(v).astype(int); fx = u - x0; fy = v - y0
    x1 = (x0 + 1) % N; y1 = (y0 + 1) % N
    return (f[y0, x0] * (1 - fx) * (1 - fy) + f[y0, x1] * fx * (1 - fy) + f[y1, x0] * (1 - fx) * fy + f[y1, x1] * fx * fy)
h, sx, sy = warp(h), warp(sx), warp(sy)

# capillary ripples riding on the waves (1.5 - 6 cm, all directions, stronger on the crests where the wind bites)
C = np.where((k >= 2 * math.pi / 0.06) & (k <= 2 * math.pi / 0.015), ks ** -3.0, 0.0)
Hc = (rng.normal(size=k.shape) + 1j * rng.normal(size=k.shape)) * np.sqrt(C)
cx = np.real(np.fft.ifft2(1j * kx * Hc)); cy = np.real(np.fft.ifft2(1j * ky * Hc))
crest = np.clip((h - h.mean()) / h.std(), 0, None)
amp = np.sqrt((sx ** 2 + sy ** 2).mean()) / max(np.sqrt((cx ** 2 + cy ** 2).mean()), 1e-9) * 0.12
sx = sx + cx * amp * (0.6 + 0.8 * crest); sy = sy + cy * amp * (0.6 + 0.8 * crest)

# water is lit by what it reflects: seen from ~15 deg above the surface, a facet tilted toward the viewer mirrors the
# brighter sky higher up, one tilted away mirrors the dim horizon / the next wave; Fresnel makes grazing facets brighter
view_el = math.radians(15.0)
slope_toward = -sy                                       # facet tilt toward the viewer (looking along +y)
refl_el = view_el + 2.0 * np.arctan(slope_toward)        # elevation of the reflected ray
sky = np.clip(0.35 + 0.65 * np.sin(np.clip(refl_el, 0.0, math.pi / 2)) ** 0.6, 0.0, 1.0)
inc = np.clip(view_el + np.arctan(slope_toward), 0.02, math.pi / 2)   # local angle between view ray and facet
fres = 0.02 + 0.98 * (1.0 - np.sin(inc)) ** 5
lum = fres * sky + (1 - fres) * 0.18                   # + the dark body of the water
lum = lum + 0.04 * np.abs(sx)                          # a little sideways glint
lum = (lum - lum.mean()) / lum.std()
target_mean, target_std = 96.7, 18.6       # the original's statistics: the shader was tuned for this range
g = np.clip(target_mean + target_std * lum, 0, 255).astype(np.uint8)
img = Image.fromarray(np.dstack([g, g, g, np.full_like(g, 255)]), 'RGBA')
if len(sys.argv) > 3:
    img.save(sys.argv[3])

levels = []
cur = img
while True:
    levels.append(dxt.encode_dxt5(cur))
    if cur.size[0] <= 4:
        break
    cur = cur.resize((cur.size[0] // 2, cur.size[1] // 2), Image.LANCZOS)
virt, phys = build_wtd([('waterclear', b'DXT5', levels, N, N, N)])
write_rsc(sys.argv[2], 8, virt, phys, 0xC0000000)
print('wrote', sys.argv[2], len(levels), 'levels, mean', float(g.mean()), 'std', float(g.std()))
