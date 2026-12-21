import os
with open("web/index.html", "rb") as f:
    raw = f.read()
with open("src/web_ui.h", "w") as out:
    out.write("#ifndef OFICINA_WEB_UI_H\n#define OFICINA_WEB_UI_H\n")
    out.write("static const unsigned char WEB_UI_HTML_BYTES[] = {\n")
    for i in range(0, len(raw), 16):
        chunk = raw[i:i+16]
        out.write("  " + ", ".join(f"0x{b:02x}" for b in chunk) + ",\n")
    out.write("  0x00\n};\n")
    out.write("#define WEB_UI_HTML ((const char *)WEB_UI_HTML_BYTES)\n")
    out.write(f"#define WEB_UI_HTML_LEN {len(raw)}u\n#endif\n")
print(f"Generated src/web_ui.h ({len(raw)} bytes)")
