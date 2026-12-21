import base64, hashlib, json, math, struct, zlib

# Generates an original 256x256 RGBA PNG icon for Oficina:
# PS5-native obsidian rounded square + subtle cyan-blue gear ring + crisp white diagonal wrench.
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

def sd_box_rot(px, py, cx, cy, ang, hw, hh, r=0.0):
    ca, sa = math.cos(-ang), math.sin(-ang)
    rx = (px - cx) * ca - (py - cy) * sa
    ry = (px - cx) * sa + (py - cy) * ca
    dx = abs(rx) - (hw - r)
    dy = abs(ry) - (hh - r)
    return math.hypot(max(dx, 0.0), max(dy, 0.0)) + min(max(dx, dy), 0.0) - r

def sd_gear(px, py, cx, cy):
    dx, dy = px - cx, py - cy
    dist = math.hypot(dx, dy)
    ang = math.atan2(dy, dx)
    # Smooth 8-tooth gear outer profile
    tooth = 0.5 + 0.5 * math.cos(8.0 * ang)
    # Sharpen slightly while keeping rounded corners
    tooth = max(0.0, min(1.0, (tooth - 0.18) / 0.64))
    tooth = tooth * tooth * (3.0 - 2.0 * tooth)
    outer_r = 66.0 + 17.0 * tooth
    d_outer = dist - outer_r
    d_inner = 42.0 - dist
    return max(d_outer, d_inner)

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

# Wrench axis: centered neatly across the gear
gcx, gcy = 122.0, 134.0
hx, hy = 160.0, 96.0   # wrench head center
tx, ty = 80.0, 176.0   # wrench tail center
ang = math.atan2(hy - ty, hx - tx)  # -45 deg

rows = []
for y in range(H):
    row = bytearray()
    row.append(0)
    for x in range(W):
        px, py = x + 0.5, y + 0.5

        # Rounded obsidian PS5 card background (clean, smooth gradient)
        d_bg = sd_rrect(px, py, 128, 128, 118, 118, 46)
        c_bg = cov(d_bg)
        gt_bg = max(0.0, min(1.0, (y * 0.65 + x * 0.35) / 255.0))
        glow = math.exp(-(((px - 86.0) / 120.0) ** 2 + ((py - 70.0) / 120.0) ** 2))
        br = int(min(255, lerp(14, 6, gt_bg) + 18 * glow))
        bg = int(min(255, lerp(27, 12, gt_bg) + 46 * glow))
        bb = int(min(255, lerp(56, 26, gt_bg) + 84 * glow))
        pxc = (br, bg, bb, int(c_bg * 255))

        # Subtle luminous inner border
        d_ring = abs(sd_rrect(px, py, 128, 128, 110, 110, 40)) - 1.6
        c_ring = cov(d_ring)
        if c_ring > 0:
            rt = max(0.0, min(1.0, (px + py) / 512.0))
            rc = (int(lerp(56, 37, rt)), int(lerp(189, 99, rt)), int(lerp(248, 235, rt)), int(c_ring * 150))
            pxc = blend(pxc, rc)

        # Crisp 8-tooth precision gear (blue -> cyan)
        d_gear = sd_gear(px, py, gcx, gcy)

        # Wrench SDF: clean head with rounded open C-jaw facing upper-right
        d_shaft = sd_capsule(px, py, tx, ty, hx - 10.0, hy + 10.0, 15.0)
        d_head_outer = math.hypot(px - hx, py - hy) - 34.0
        d_jaw = sd_box_rot(px, py, hx + 22.0, hy - 22.0, ang, 28.0, 14.5, 6.0)
        d_head = max(d_head_outer, -d_jaw)
        d_tail_outer = math.hypot(px - tx, py - ty) - 18.0
        d_tail_hole = 7.2 - math.hypot(px - tx, py - ty)
        d_wrench = max(min(d_shaft, d_head, d_tail_outer), d_tail_hole)

        # Cut the gear cleanly behind the entire wrench head/shaft/tail AND emerald dot
        d_dot = math.hypot(px - 186.0, py - 186.0) - 9.5
        d_wrench_mask = min(d_shaft, d_head_outer, d_tail_outer)
        d_gear_cut = max(d_gear, -(d_wrench_mask - 6.0), -(d_dot - 6.0))
        c_gear = cov(d_gear_cut)
        if c_gear > 0:
            gg = max(0.0, min(1.0, (215.0 - py) / 165.0))
            gcol = (int(lerp(37, 34, gg)), int(lerp(99, 211, gg)), int(lerp(235, 238, gg)), int(c_gear * 245))
            pxc = blend(pxc, gcol)

        # Crisp ice-white wrench
        c_wr = cov(d_wrench)
        if c_wr > 0:
            sh = max(0.0, min(1.0, (186.0 - py) / 120.0))
            wcol = (int(lerp(218, 250, sh)), int(lerp(232, 253, sh)), int(lerp(250, 255, sh)), int(c_wr * 255))
            pxc = blend(pxc, wcol)

        # Clean emerald badge dot (saves active / ready)
        d_dot = math.hypot(px - 186.0, py - 186.0) - 9.5
        c_dot = cov(d_dot)
        if c_dot > 0:
            pxc = blend(pxc, (52, 211, 153, int(c_dot * 255)))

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

b64 = base64.b64encode(png).decode("ascii")
with open("payload_icons.json", "w") as f:
    json.dump({"icons": {key: f"data:image/png;base64,{b64}"}}, f, indent=2)
    f.write("\n")

print(f"Generated Oficina tools icon ({len(png)} bytes), icon_key={key}")
