"""Check native/src/table_rows.hpp on table files: python tests/check_memory_rows.py <table_rows_test.exe> <rows.bin> <built tables> <base tables> [<base tables> ...]

Each argument after rows.bin is a folder of .uasset tables. <built tables> is what DataBuilder made from the game's own (Staging\\...\\Resident). For each
<base tables> folder (the game's, or another mod's; a table it lacks comes from the first), the mod's code adds our rows to its tables as it does in the
running game, and the result must be: the base's rows, unchanged and in order, then our rows as in <built tables>. The files are not in this repo."""
import pathlib, struct, subprocess, sys, tempfile


def package(path):
    """A table file's names, its export, and where the export's list of names to fill in starts."""
    b = path.read_bytes(); i32 = lambda d, o: struct.unpack_from("<i", d, o)[0]
    at, size, graph, graph_size = i32(b, 0x18), i32(b, 0x1C), i32(b, 0x34), i32(b, 0x38); names, o = [], at
    while o < at + size:
        wide, n = b[o] & 0x80, (b[o] & 0x7F) << 8 | b[o + 1]; o += 2; o += bool(wide and (o - at) & 1)
        names.append(b[o:o + (2 * n if wide else n)].decode("utf-16-le" if wide else "latin-1").encode()); o += 2 * n if wide else n
    x = b[graph + graph_size:]; size = i32(x, 0x06 if struct.unpack_from("<I", b, 0x10)[0] & 0x2000 else 0x0C)
    return names, x, 0x20 + size + 8


def blob(path):
    """The table as in the running game: every name filled in, 0 meaning None (so every index is one higher)."""
    names, x, o = package(path); size = o - 8 - 0x20; image = bytearray(x[0x20:0x20 + size]); i32 = lambda q: struct.unpack_from("<i", x, q)[0]
    count = i32(o); o += 4
    for _ in range(count):
        index, number, n = struct.unpack_from("<iii", x, o); o += 12
        for _ in range(n): struct.pack_into("<ii", image, i32(o), *( (0, 0) if names[index] == b"None" and not number else (index + 1, number))); o += 4
    names = [b"None"] + names
    return struct.pack("<i", len(names)) + b"".join(struct.pack("<i", len(n)) + n for n in names) + struct.pack("<i", len(image)) + bytes(image)


def main():
    if sys.argv[1] == "--blobs":   # <table file> <blob>: for memory_rows_test
        pathlib.Path(sys.argv[3]).write_bytes(blob(pathlib.Path(sys.argv[2]))); return 0
    exe, rows, built, *bases = sys.argv[1:]; built = pathlib.Path(built); ok = True
    tables = sorted(p.stem for p in built.glob("*.uasset"))
    def merged(folder, fallback):
        with tempfile.TemporaryDirectory() as tmp:
            for t in tables: p = pathlib.Path(folder) / f"{t}.uasset"; (pathlib.Path(tmp) / f"{t}.blob").write_bytes(blob(p if p.exists() else pathlib.Path(fallback) / f"{t}.uasset"))
            r = subprocess.run([exe, rows, tmp], capture_output=True, text=True)
            return r.returncode, r.stdout, {t: (pathlib.Path(tmp) / f"{t}.merged").read_bytes().split(b"\n")[:-1] for t in tables if (pathlib.Path(tmp) / f"{t}.merged").exists()}
    code, _, want = merged(built, built)          # nothing to add: the built tables as text
    first = None
    for base in bases:
        code, out, got = merged(base, bases[0]); bad = [l for l in out.splitlines() if l.startswith("FAIL")]
        print(base); print("\n".join(l for l in out.splitlines() if ": added" in l or l.startswith("FAIL"))); ok &= not code and not bad
        for t in tables:
            new = want[t][len(first[t]) if first else 0:] if first else None
            if first is None:
                same = got.get(t) == want[t]; print("  ", t, "same as DataBuilder's" if same else "DIFFERS from DataBuilder's"); ok &= same
            else:
                n = len(got[t]) - len(new); same = got[t][n:] == new; keys = [l.split(b"\t")[0] for l in got[t][:n]]
                changed = sum(a != b for a, b in zip(got[t][:n], first[t])); print("  ", t, f"{n} rows of the base ({changed} not as the game's), then our {len(new)}:", "ok" if same and keys == [l.split(b'\t')[0] for l in first[t]] else "WRONG"); ok &= same
        if first is None: first = {t: want[t][:len(want[t]) - int(next(l for l in out.splitlines() if f" {t}: added" in l).split("(")[1].split()[0])] for t in tables}
    print("PASS" if ok else "FAIL"); return 0 if ok else 1


if __name__ == "__main__": sys.exit(main())
