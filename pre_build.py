Import("env")
import os

def generate_web_page_header(source, target, env):
    src_path = os.path.join("main", "web", "index.html")
    dst_path = os.path.join("main", "web_page_gen.h")

    with open(src_path, "rb") as f:
        data = f.read()

    with open(dst_path, "w", encoding="utf-8") as f:
        f.write("#ifndef WEB_PAGE_GEN_H\n#define WEB_PAGE_GEN_H\n\n")
        f.write("static const char INDEX_HTML[] = {\n")
        for i in range(0, len(data), 16):
            chunk = data[i:i + 16]
            f.write("    ")
            f.write(", ".join(f"0x{b:02x}" for b in chunk))
            f.write(",\n")
        f.write("    0x00\n};\n\n")
        f.write(f"static const unsigned int INDEX_HTML_LEN = {len(data)};\n\n")
        f.write("#endif\n")

generate_web_page_header(None, None, None)
