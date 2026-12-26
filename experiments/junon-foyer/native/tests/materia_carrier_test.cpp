// The materia carriers (src/materia_carrier.hpp) on Equipment tables from the game's or a mod's files, offline:
// materia_carrier_test.exe <Equipment.uasset> [more]. Each table's frozen image is put in memory as the game does (the
// names filled in), between unreadable memory, and a carrier is made from its E_ACC_0238 row. The carrier must equal
// that row field by field but for the materia, using no memory of the table. The game's files are not in this repo.
// Exit code: number of failures.
#include <windows.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../src/materia_carrier.hpp"

using namespace materia_carrier;

namespace
{
    struct Loaded { std::vector<uint8_t> image; std::vector<std::string> names; uint64_t row = 0; };

    bool Load(const char* path, Loaded& out)
    {
        std::ifstream file(path, std::ios::binary);
        const std::vector<uint8_t> b((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        auto i32 = [&](size_t o) { return o + 4 <= b.size() ? At<int32_t>(b.data() + o) : 0; };
        if (b.size() < 0x40) return false;
        const size_t names = size_t(i32(0x18)), end = names + size_t(i32(0x1C));
        for (size_t o = names; o + 2 <= end && end <= b.size();) {
            const bool wide = (b[o] & 0x80) != 0;
            const size_t length = size_t((b[o] & 0x7F) << 8 | b[o + 1]);
            o += 2;
            if (wide && ((o - names) & 1)) ++o;
            std::string s;
            for (size_t i = 0; i < length; ++i) s.push_back(wide ? char(b[o + 2 * i]) : char(b[o + i]));
            out.names.push_back(s);
            o += wide ? 2 * length : length;
        }
        const size_t exportAt = size_t(i32(0x34)) + size_t(i32(0x38));
        const bool unversioned = (i32(0x10) & 0x2000) != 0;
        const size_t size = size_t(i32(exportAt + (unversioned ? 0x06 : 0x0C)));
        if (exportAt + 0x20 + size + 12 > b.size()) return false;
        out.image.assign(b.begin() + exportAt + 0x20, b.begin() + exportAt + 0x20 + size);
        size_t o = exportAt + 0x20 + size + 8;
        const int32_t patches = i32(o);
        o += 4;
        for (int32_t i = 0; i < patches; ++i) {
            const int32_t name[2] = {i32(o), i32(o + 4)}, count = i32(o + 8);
            o += 12;
            for (int32_t k = 0; k < count; ++k, o += 4)
                if (size_t(i32(o)) + 8 <= out.image.size()) std::memcpy(out.image.data() + i32(o), name, 8);
        }
        return true;
    }

    // One field as text, following pointers through `read`.
    std::string Show(uintptr_t at, int type, bool array, const ReadFn& read)
    {
        uint8_t v[16]{};
        const size_t size = array ? 16 : SizeOf(type);
        if (!read(at, v, size)) return "<unreadable>";
        std::string out;
        if (array || type == TypeString) {
            const int32_t n = At<int32_t>(v + 8);
            if (n < 0 || n > MaxElements) return "<bad count>";
            const int element = array ? type : 4;
            out = std::to_string(n) + "/" + std::to_string(At<int32_t>(v + 12)) + "[";
            for (int32_t i = 0; i < n; ++i) out += Show(Target(at, At<int64_t>(v)) + SizeOf(element) * size_t(i), element, false, read) + ",";
            return out + "]";
        }
        char hex[3];
        for (size_t i = 0; i < size; ++i) { std::snprintf(hex, sizeof hex, "%02x", v[i]); out += hex; }
        return out;
    }

    int Check(const char* path)
    {
        Loaded t;
        int failures = 0;
        auto fail = [&](const std::string& what) { std::printf("  FAIL %s\n", what.c_str()); ++failures; };
        std::printf("%s\n", path);
        if (!Load(path, t)) { fail("cannot load"); return failures; }
        t.names.push_back("M_IND_106");
        const uint64_t materia = t.names.size() - 1;   // number 0 is enough here: the test's name table is its own

        // Unreadable pages around the image, and the image at several places in its page.
        for (size_t shift : {size_t(0), size_t(4), size_t(0x7F4), size_t(0xFFC)}) {
            const size_t span = (shift + t.image.size() + 0xFFF) & ~size_t(0xFFF);
            uint8_t* area = static_cast<uint8_t*>(VirtualAlloc(nullptr, span + 0x20000, MEM_RESERVE, PAGE_NOACCESS));
            uint8_t* pages = static_cast<uint8_t*>(VirtualAlloc(area + 0x10000, span, MEM_COMMIT, PAGE_READWRITE));
            uint8_t* image = pages + shift;
            std::memcpy(image, t.image.data(), t.image.size());
            size_t reads = 0;
            auto guarded = [&](uintptr_t from, void* to, size_t n) {
                ++reads;
                __try { std::memcpy(to, reinterpret_cast<const void*>(from), n); return true; }
                __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
            };
            const ReadFn read = guarded;
            const NameFn name = [&](uint64_t raw, std::string& s) {
                if (uint32_t(raw) >= t.names.size()) return false;
                s = t.names[uint32_t(raw)];
                if (raw >> 32) { char n[16]; std::snprintf(n, sizeof n, "_%u", unsigned(raw >> 32) - 1); s += n; }
                return true;
            };
            // The row by its key, as MakeAccessor finds it.
            Layout l;
            const int32_t rows = At<int32_t>(image + 8);
            const uintptr_t base = reinterpret_cast<uintptr_t>(image), first = Target(base + 0x48, At<int64_t>(image + 0x48));
            if (!ReadLayout(base, image, first, read, name, l)) { fail("no layout"); return failures; }
            uintptr_t row = 0;
            for (int32_t i = 0; i < rows; ++i) {
                std::string key;
                const uint8_t* k = image + HeaderSize + KeySize * size_t(i);
                if (name(At<uint64_t>(k), key) && (key == Template || key == "E_ACC_238")) row = first + l.stride * size_t(At<int32_t>(k + 8));
            }
            if (!row) { fail("no E_ACC_0238"); return failures; }

            std::vector<uint8_t> made;
            std::string why;
            reads = 0;
            LARGE_INTEGER a, b, f;
            QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
            if (!Build(row, materia, read, name, made, why)) { fail("shift " + std::to_string(shift) + ": " + why); return failures; }
            QueryPerformanceCounter(&b);
            const size_t used = reads;
            const std::vector<uint8_t> moved(made);     // it must survive being moved
            made.assign(made.size(), 0xCC);
            std::vector<std::string> before;
            for (const Column& c : l.columns) before.push_back(Show(row + c.offset, c.type, c.array, read));
            DWORD old = 0;
            VirtualProtect(pages, span, PAGE_NOACCESS, &old);   // and use nothing of the table
            const uintptr_t mine = reinterpret_cast<uintptr_t>(moved.data());
            const ReadFn inside = [&](uintptr_t from, void* to, size_t n) {
                if (from < mine || n > moved.size() || from - mine > moved.size() - n) return false;
                std::memcpy(to, reinterpret_cast<const void*>(from), n);
                return true;
            };
            int differ = 0;
            for (size_t i = 0; i < l.columns.size(); ++i) {
                const Column& c = l.columns[i];
                const std::string after = Show(mine + c.offset, c.type, c.array, inside);
                if (after == before[i]) continue;
                ++differ;
                char want[64];
                std::snprintf(want, sizeof want, "1/1[%02x%02x%02x%02x00000000,]", unsigned(materia & 0xFF), unsigned(materia >> 8 & 0xFF),
                              unsigned(materia >> 16 & 0xFF), unsigned(materia >> 24 & 0xFF));
                if (c.name != MateriaColumn || after != want) fail(c.name + ": " + before[i] + " became " + after);
                // AddRow's own reader takes the name array at +0x10 of the row (static analysis, 2026-12-25).
                if (c.offset != 0x10) fail("the materia column is at " + std::to_string(c.offset));
            }
            if (differ != 1) fail(std::to_string(differ) + " fields differ");
            VirtualProtect(pages, span, PAGE_READWRITE, &old);

            // Damaged tables refuse or build; they never fault (the reader is the only access).
            if (!shift) {
                uint32_t seed = 902;
                for (int n = 0; n < 3000; ++n) {
                    std::memcpy(image, t.image.data(), t.image.size());
                    for (int k = 0; k < 24; ++k) {
                        seed = seed * 1664525 + 1013904223;
                        const size_t where = k < 8 ? seed % HeaderSize : k < 16 ? size_t(row - base) + (seed >> 8) % l.stride : seed % t.image.size();
                        if (n % 3 != 0 || k >= 8) image[where] = uint8_t(seed >> 24);
                    }
                    std::vector<uint8_t> any;
                    Build(row, materia, read, name, any, why);
                }
                std::printf("  %d rows of %zu bytes, %zu columns; carrier %zu bytes, %zu reads, %.0f us\n", rows, l.stride, l.columns.size(),
                            moved.size(), used, double(b.QuadPart - a.QuadPart) * 1e6 / double(f.QuadPart));
            }
            VirtualFree(area, 0, MEM_RELEASE);
        }
        return failures;
    }
}

int main(int argc, char** argv)
{
    int failures = 0;
    std::string materia;
    for (const char* bad : {"E_ACC_0238", "E_ACC_9106", "E_ACC_81060", "E_ACC_81a6", "W_SWD_8106", ""})
        if (MateriaOf(bad, materia)) { std::printf("FAIL %s is no carrier id\n", bad); ++failures; }
    if (!MateriaOf("E_ACC_8106", materia) || materia != "M_IND_106") { std::printf("FAIL E_ACC_8106\n"); ++failures; }
    if (!MateriaOf("E_ACC_7106", materia) || materia != "M_COM_106") { std::printf("FAIL E_ACC_7106\n"); ++failures; }
    for (int i = 1; i < argc; ++i) failures += Check(argv[i]);
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures;
}
