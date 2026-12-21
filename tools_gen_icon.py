import base64, hashlib, json, math, struct, zlib

# Generates a compact original 256x256 RGBA PNG icon for Oficina (PS5 native look:
# deep obsidian rounded square with crisp electric-blue/cyan geometric emblem).
W = H = 256

def png_chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)

def sd_rrect(px, py, cx, cy, hw, hh, r):
    dx = abs(px - cx) - (hw - r)
    dy = abs(py - cy) - (hh - r)
    return math.hypot(max(dx, 0.0), max(dy, 0.0)) + min(max(dx, dy), 0.0) - r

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

rows = []
for y in range(H):
    row = bytearray()
    row.append(0)
    for x in range(W):
        px, py = x + 0.5, y + 0.5
        # Background obsidian rounded card
        d_bg = sd_rrect(px, py, 128, 128, 118, 118, 42)
        c_bg = cov(d_bg)
        t = (y / 255.0) * 0.7 + (x / 255.0) * 0.3
        br = int(10 + 12 * (1 - t))
        bg = int(18 + 30 * (1 - t))
        bb = int(38 + 54 * (1 - t))
        pxc = (br, bg, bb, int(c_bg * 255))

        # Subtle electric-blue border ring
        d_ring = abs(sd_rrect(px, py, 128, 128, 112, 112, 38)) - 2.0
        ca = cov(d_ring)
        if ca > 0:
            pxc = blend(pxc, (56, 189, 248, int(ca * 140)))

        # Crisp geometric tray / base (represents storage & saves)
        d_tray = sd_rrect(px, py, 128, 178, 62, 14, 7)
        ct = cov(d_tray)
        if ct > 0:
            pxc = blend(pxc, (240, 248, 255, int(ct * 245)))

        # Inner indicator pill on tray (cyan glow)
        d_led = sd_rrect(px, py, 166, 178, 10, 4, 2)
        cl = cov(d_led)
        if cl > 0:
            pxc = blend(pxc, (34, 211, 238, int(cl * 255)))

        # Stylized download/install chevron shaft (blue -> cyan gradient)
        d_shaft = sd_rrect(px, py, 128, 92, 15, 34, 8)
        cs = cov(d_shaft)
        if cs > 0:
            gt = max(0.0, min(1.0, (py - 58.0) / 88.0))
            pxc = blend(pxc, (int(37 + 0 * gt), int(99 + 112 * gt), int(235 + 3 * gt), int(cs * 255)))

        # Chevron head (clean V triangle made with SDF of 2 rotated bars)
        # Left arm from (86,112) to (128,154); right arm from (170,112) to (128,154)
        def seg_dist(ax, ay, bx, by):
            vx, vy = bx - ax, by - ay
            wx, wy = px - ax, py - ay
            l2 = vx * vx + vy * vy
            u = max(0.0, min(1.0, (wx * vx + wy * vy) / l2))
            return math.hypot(px - (ax + u * vx), py - (ay + u * vy))

        d_v = min(seg_dist(88, 114, 128, 150), seg_dist(168, 114, 128, 150)) - 13.0
        cv = cov(d_v)
        if cv > 0:
            pxc = blend(pxc, (56, 189, 248, int(cv * 255)))

        # Small top-right corner shield/dot accent (save protection)
        d_dot = math.hypot(px - 190, py - 66) - 10.0
        cd = cov(d_dot)
        if cd > 0:
            pxc = blend(pxc, (52, 211, 153, int(cd * 255)))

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

print(f"Generated Oficina icon ({len(png)} bytes), icon_key={key}")
