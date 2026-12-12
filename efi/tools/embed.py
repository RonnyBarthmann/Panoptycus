#!/usr/bin/env python3
"""Bettet Dateien als C-Arrays ein: embed.py out.c name=pfad [name=pfad ...]"""
import sys
out = sys.argv[1]
items = [a.split("=", 1) for a in sys.argv[2:]]
with open(out, "w") as f:
    f.write("/* erzeugt von tools/embed.py - nicht von Hand aendern */\n#include <stddef.h>\n")
    for i, (name, path) in enumerate(items):
        data = open(path, "rb").read()
        f.write("static const unsigned char d%d[%d] = {" % (i, max(1, len(data))))
        f.write(",".join(str(b) for b in data) if data else "0")
        f.write("};\n")
    f.write("typedef struct { const char *name; const unsigned char *data; size_t size; } EmbFile;\n")
    f.write("const EmbFile efi_embedded[] = {\n")
    for i, (name, path) in enumerate(items):
        f.write('  { "%s", d%d, %d },\n' % (name, i, len(open(path, "rb").read())))
    f.write("  { 0, 0, 0 } };\n")
    f.write("const int efi_embedded_count = %d;\n" % len(items))
