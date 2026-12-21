with open("certs/mozilla-roots.pem", "rb") as f:
    raw = f.read()
with open("src/certs_pem.h", "w") as out:
    out.write("#ifndef OFICINA_CERTS_PEM_H\n#define OFICINA_CERTS_PEM_H\n")
    out.write("static const unsigned char OFICINA_CERTS_PEM_BYTES[] = {\n")
    for i in range(0, len(raw), 16):
        chunk = raw[i:i+16]
        out.write("  " + ", ".join(f"0x{b:02x}" for b in chunk) + ",\n")
    out.write("  0x00\n};\n")
    out.write("#define OFICINA_CERTS_PEM ((const char *)OFICINA_CERTS_PEM_BYTES)\n")
    out.write(f"#define OFICINA_CERTS_PEM_LEN {len(raw)}u\n#endif\n")
print(f"Generated src/certs_pem.h ({len(raw)} bytes)")
