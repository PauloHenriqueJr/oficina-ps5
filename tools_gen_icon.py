import base64, hashlib, json, math, struct, zlib

# Generates an original 256x256 RGBA PNG icon for Oficina:
# PS5-native obsidian rounded square + sleek open toolbox + 3 crisp floating mini-badges
# (emerald Save card, cyan Download arrow, bright Tool/Gear badge).
W = H = 256

def png_chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)

def sd_rrect(px, py, cx, cy, hw, hh, r):
    dx = abs(px - cx) - (hw - r)
    dy = abs(py - cy) - (hh - r)
    return math.hypot(max(dx, 0.0), max(dy, 0.0)) + min(max(dx, dy), 0.0) - r

def sd_capsule(px, py, ax, ay, bx, by, r):
    vx, vy = bx - ax, by - ay
    wx, wy = px - ax, py - ay
    l2 = vx * vx + vy * vy
    u = max(0.0, min(1.0, (wx * vx + wy * vy) / l2))
    return math.hypot(px - (ax + u * vx), py - (ay + u * vy)) - r

def sd_gear_small(px, py, cx, cy, r_base, r_tooth, r_hole, teeth=6):
    dx, dy = px - cx, py - cy
    dist = math.hypot(dx, dy)
    ang = math.atan2(dy, dx)
    t = 0.5 + 0.5 * math.cos(teeth * ang)
    t = max(0.0, min(1.0, (t - 0.22) / 0.56))
    t = t * t * (3.0 - 2.0 * t)
    return max(dist - (r_base + r_tooth * t), r_hole - dist)

def blend(dst, src):
    sa = src[3] / 255.0
    da = dst[3] / 255.0
    oa = sa + da * (1.0 - sa)
    if oa <= 0.0001:
        return (0, 0, 0, 0)
    r = (src[0] * sa + dst[0] * da * (1.0 - sa)) / oa
    g = (src[1] * sa + dst[1] * da * (1.0 - sa)) / oa
    b = (src[2] * sa + dst[2] * da * (1.0 - sa)) / oa
    return (int(max(0, min(255, r))), int(max(0, min(255, g))), int(max(0, min(255, b))), int(max(0, min(255, oa * 255))))

def cov(d):
    return max(0.0, min(1.0, 0.5 - d))

def lerp(a, b, t):
    return a + (b - a) * t

rows = []
for y in range(H):
    row = bytearray()
    row.append(0)
    for x in range(W):
        px, py = x + 0.5, y + 0.5

        # 1. Rounded obsidian PS5 card background with subtle top glow
        d_bg = sd_rrect(px, py, 128, 128, 118, 118, 46)
        c_bg = cov(d_bg)
        gt = max(0.0, min(1.0, (y * 0.7 + x * 0.3) / 255.0))
        glow = math.exp(-(((px - 128.0) / 115.0) ** 2 + ((py - 84.0) / 100.0) ** 2))
        br = int(min(255, lerp(13, 6, gt) + 16 * glow))
        bg = int(min(255, lerp(25, 11, gt) + 46 * glow))
        bb = int(min(255, lerp(52, 24, gt) + 86 * glow))
        pxc = (br, bg, bb, int(c_bg * 255))

        # Subtle luminous inner border
        d_ring = abs(sd_rrect(px, py, 128, 128, 110, 110, 40)) - 1.6
        c_ring = cov(d_ring)
        if c_ring > 0:
            rt = max(0.0, min(1.0, (px + py) / 512.0))
            pxc = blend(pxc, (int(lerp(56, 37, rt)), int(lerp(189, 99, rt)), int(lerp(248, 235, rt)), int(c_ring * 150)))

        # 2. Three floating circular mini-badges neatly arced above the open toolbox
        # Left: SAVE (emerald floppy/card icon)
        sx, sy = 76.0, 88.0
        d_sb = math.hypot(px - sx, py - sy) - 21.0
        c_sb = cov(d_sb)
        if c_sb > 0:
            pxc = blend(pxc, (16, 185, 129, int(c_sb * 245)))
            # Floppy outline inside (clean dark-emerald cutout style in white)
            d_fl = sd_rrect(px, py, sx, sy, 9.5, 9.5, 2.2)
            # Top notch (label slot) + bottom inner bar
            d_fl_top = sd_rrect(px, py, sx - 1.0, sy - 5.2, 4.8, 3.0, 0.8)
            d_fl_bot = sd_rrect(px, py, sx, sy + 4.5, 5.8, 3.2, 0.9)
            d_save_ico = max(d_fl, -d_fl_top, -d_fl_bot)
            cs = cov(d_save_ico)
            if cs > 0:
                pxc = blend(pxc, (240, 253, 248, int(cs * 255)))

        # Right: GEAR / TOOLS (ice-blue badge with crisp 6-tooth gear)
        gx, gy = 180.0, 88.0
        d_gb = math.hypot(px - gx, py - gy) - 21.0
        c_gb = cov(d_gb)
        if c_gb > 0:
            pxc = blend(pxc, (59, 130, 246, int(c_gb * 245)))
            d_gi = sd_gear_small(px, py, gx, gy, 8.2, 3.2, 3.8, 6)
            cg = cov(d_gi)
            if cg > 0:
                pxc = blend(pxc, (240, 248, 255, int(cg * 255)))

        # Center: DOWNLOAD (slightly larger cyan pill/circle pointing into the toolbox)
        dx, dy = 128.0, 74.0
        d_db = math.hypot(px - dx, py - dy) - 24.5
        c_db = cov(d_db)
        if c_db > 0:
            gt2 = max(0.0, min(1.0, (dy + 25.0 - py) / 50.0))
            pxc = blend(pxc, (int(lerp(2, 34, gt2)), int(lerp(132, 211, gt2)), int(lerp(199, 238, gt2)), int(c_db * 255)))
            # Crisp white downward arrow
            d_sh = sd_capsule(px, py, dx, dy - 9.5, dx, dy + 6.5, 3.1)
            d_al = sd_capsule(px, py, dx - 7.8, dy + 0.5, dx, dy + 8.5, 3.1)
            d_ar = sd_capsule(px, py, dx + 7.8, dy + 0.5, dx, dy + 8.5, 3.1)
            cd = cov(min(d_sh, d_al, d_ar))
            if cd > 0:
                pxc = blend(pxc, (248, 252, 255, int(cd * 255)))

        # 3. Sleek metallic Toolbox (main emblem anchored in lower half)
        # Back interior recess behind the open rim
        d_inside = sd_rrect(px, py, 128.0, 126.0, 62.0, 12.0, 5.0)
        c_ins = cov(d_inside)
        if c_ins > 0:
            pxc = blend(pxc, (12, 28, 56, int(c_ins * 245)))

        # Toolbox body (front rounded container, ice-white / sleek steel-blue)
        d_body = sd_rrect(px, py, 128.0, 166.0, 70.0, 40.0, 15.0)
        c_body = cov(d_body)
        if c_body > 0:
            tb = max(0.0, min(1.0, (206.0 - py) / 80.0))
            pxc = blend(pxc, (int(lerp(186, 240, tb)), int(lerp(208, 248, tb)), int(lerp(236, 255, tb)), int(c_body * 255)))

        # Upper lid rim band (electric blue accent stripe across toolbox)
        d_lid = sd_rrect(px, py, 128.0, 141.0, 72.0, 15.0, 10.0)
        c_lid = cov(d_lid)
        if c_lid > 0:
            tl = max(0.0, min(1.0, (px - 56.0) / 144.0))
            pxc = blend(pxc, (int(lerp(37, 14, tl)), int(lerp(99, 165, tl)), int(lerp(235, 233, tl)), int(c_lid * 255)))

        # Dark seam line separating lid & body
        d_seam = sd_rrect(px, py, 128.0, 156.0, 70.0, 1.8, 0.5)
        c_seam = cov(d_seam)
        if c_seam > 0:
            pxc = blend(pxc, (10, 22, 44, int(c_seam * 180)))

        # Two crisp latches on the toolbox front
        for lx in (96.0, 160.0):
            d_lbg = sd_rrect(px, py, lx, 156.0, 8.5, 11.5, 4.0)
            clb = cov(d_lbg)
            if clb > 0:
                pxc = blend(pxc, (10, 22, 44, int(clb * 230)))
            d_lat = sd_rrect(px, py, lx, 156.0, 5.5, 8.5, 2.5)
            cl = cov(d_lat)
            if cl > 0:
                pxc = blend(pxc, (240, 249, 255, int(cl * 255)))

        # Subtle center carry grip notch / pill on front lower body (cyan status light)
        d_grip = sd_rrect(px, py, 128.0, 184.0, 18.0, 4.0, 2.0)
        cg2 = cov(d_grip)
        if cg2 > 0:
            pxc = blend(pxc, (14, 165, 233, int(cg2 * 220)))

        row.extend(pxc)
    rows.append(bytes(row))

raw = b"".join(rows)
png = b"\x89PNG\r\n\x1a\n"
png += png_chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 6, 0, 0, 0))
png += png_chunk(b"IDAT", zlib.compress(raw, 9))
png += png_chunk(b"IEND", b"")

with open("web/icon0.png", "wb") as f:
    f.write(png)

key = hashlib.sha256(png).hexdigest()
with open("src/icon_png.h", "w") as out:
    out.write("#ifndef OFICINA_ICON_PNG_H\n#define OFICINA_ICON_PNG_H\n")
    out.write("static const unsigned char ICON_PNG[] = {\n")
    for i in range(0, len(png), 16):
        out.write("  " + ", ".join(f"0x{b:02x}" for b in png[i:i+16]) + ",\n")
    out.write("};\n")
    out.write(f"#define ICON_PNG_LEN {len(png)}u\n#endif\n")

# Keep full 256x256 RGBA for PS5 Media tile, emit compact 80x80 RGBA (<10 KB) for catalog cache
catalog_png = png
try:
    import io
    from PIL import Image
    im = Image.open(io.BytesIO(png)).convert("RGBA").resize((80, 80), Image.LANCZOS)
    buf = io.BytesIO()
    im.save(buf, "PNG", optimize=True)
    catalog_png = buf.getvalue()
except Exception:
    pass

b64 = base64.b64encode(catalog_png).decode("ascii")
with open("payload_icons.json", "w") as f:
    json.dump({"icons": {key: f"data:image/png;base64,{b64}"}}, f, indent=2)
    f.write("\n")

print(f"Generated Oficina toolbox icon ({len(png)} bytes, catalog={len(catalog_png)} bytes), icon_key={key}")
