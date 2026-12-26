// Materia carriers: private copies of the game's HP Up Materia Earrings row (Equipment, E_ACC_0238) that name another
// materia. The game has such earrings for only some materia; infusions and the Darkside rule need the others.
//
// Up to 1.2.6 the archive added these rows to a replaced Equipment table, which undid every other mod's equipment
// (issue 902). The game's row function takes a row by its address, so the row only has to exist in memory: the copy is
// made from the row the running game has, and the table stays the game's (or the other mod's).
//
// A table in memory is the frozen image its package holds (tools/DataBuilder/DataTable.cs): at +0 the row keys
// {pointer, count, max}, stored right behind the header at +0x58; at +0x38 the column records (12 bytes: FName, type
// code); at +0x48 the rows, one fixed-size struct each with the columns in record order. A pointer is (offset from
// itself << 1) | 1, or a plain address. A column named "*_Array" is {pointer, count, max} of its type; a string is
// {pointer, count with NUL, max} UTF-16. The copy brings its arrays and strings along and points to them relatively,
// so it stands on its own and can be moved.
//
// No UE4SS or Windows dependency: memory and names go through the caller. Every count is bounded and anything
// unexpected refuses the carrier. Offline test: tests/materia_carrier_test.cpp.
#pragma once
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace materia_carrier
{
    using ReadFn = std::function<bool(uintptr_t at, void* out, size_t n)>;    // false: not readable
    using NameFn = std::function<bool(uint64_t raw, std::string& out)>;       // raw = FName {index, number}

    constexpr const char* Template = "E_ACC_0238";
    constexpr const char* MateriaColumn = "SkillEffectName_Array";
    constexpr size_t HeaderSize = 0x58, KeySize = 20, RecordSize = 12, MaxImage = 4u << 20;
    constexpr int32_t MaxRows = 20000, MaxColumns = 256, MaxElements = 1024;
    constexpr int TypeString = 10, TypeName = 11;

    // The materia a carrier id stands for: E_ACC_8nnn is M_IND_nnn, E_ACC_7nnn is M_COM_nnn
    // (tools/apply_buff_wheel.py, carrier_for). False for every other id: those are rows of the game's.
    inline bool MateriaOf(const std::string& id, std::string& materia)
    {
        if (id.size() != 10 || id.compare(0, 6, "E_ACC_") != 0 || (id[6] != '8' && id[6] != '7')) return false;
        for (size_t i = 7; i < 10; ++i) if (id[i] < '0' || id[i] > '9') return false;
        materia = (id[6] == '8' ? "M_IND_" : "M_COM_") + id.substr(7);
        return true;
    }

    struct Column { std::string name; int type = 0; bool array = false; size_t offset = 0; };
    struct Layout { uintptr_t image = 0; size_t stride = 0; std::vector<Column> columns; };

    inline size_t SizeOf(int type)
    {
        switch (type) {
        case 1: case 2: case 3: return 1;
        case 4: return 2;
        case 6: case 7: case 9: return 4;
        case 8: case TypeName: return 8;
        case TypeString: return 16;
        default: return 0;
        }
    }

    template <class T> T At(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof v); return v; }
    inline uintptr_t Target(uintptr_t at, int64_t p) { return (p & 1) ? uintptr_t(int64_t(at) + (p >> 1)) : uintptr_t(p); }

    // Is there a table header at `image`, whose rows include the one at `row`? Then its layout.
    inline bool ReadLayout(uintptr_t image, const uint8_t* header, uintptr_t row, const ReadFn& read, const NameFn& name,
                           Layout& out)
    {
        const int32_t keys = At<int32_t>(header + 8), columns = At<int32_t>(header + 0x40), rows = At<int32_t>(header + 0x50);
        if (At<int64_t>(header) != ((int64_t(HeaderSize) << 1) | 1)) return false;
        if (keys <= 0 || keys > MaxRows || rows != keys || columns <= 0 || columns > MaxColumns) return false;
        const uintptr_t records = Target(image + 0x38, At<int64_t>(header + 0x38));
        const uintptr_t first = Target(image + 0x48, At<int64_t>(header + 0x48));
        if (records <= image || first <= records || first > row || row - image > MaxImage) return false;
        std::vector<uint8_t> bytes(RecordSize * size_t(columns));
        if (!read(records, bytes.data(), bytes.size())) return false;
        Layout l;
        l.image = image;
        size_t offset = 0, widest = 1;
        for (int32_t i = 0; i < columns; ++i) {
            Column c;
            const uint8_t* record = bytes.data() + RecordSize * size_t(i);
            c.type = At<int32_t>(record + 8);
            if (!SizeOf(c.type) || !name(At<uint64_t>(record), c.name)) return false;
            c.array = c.name.size() > 6 && c.name.compare(c.name.size() - 6, 6, "_Array") == 0;
            const size_t size = c.array ? 16 : SizeOf(c.type);
            const size_t align = c.array || c.type == TypeString ? 8 : c.type == TypeName ? 4 : SizeOf(c.type);
            offset = (offset + align - 1) / align * align;
            c.offset = offset;
            offset += size;
            if (align > widest) widest = align;
            l.columns.push_back(std::move(c));
        }
        l.stride = (offset + widest - 1) / widest * widest;
        if ((row - first) % l.stride || (row - first) / l.stride >= size_t(rows)) return false;
        out = std::move(l);
        return true;
    }

    // The table a row belongs to, from the row alone: its header lies before the rows, in the same image. A mod's table
    // can start at any multiple of 4 (seen with Nexus 658).
    inline bool FindLayout(uintptr_t row, const ReadFn& read, const NameFn& name, Layout& out, std::string& why)
    {
        constexpr size_t Block = 0x1000;
        uint8_t bytes[Block + HeaderSize]{};   // one block, and the start of the one after it
        why = "no table header before the row";
        uintptr_t top = row & ~uintptr_t(3);
        if (!read(top, bytes + Block, HeaderSize)) { why = "row unreadable"; return false; }
        for (size_t back = 0; back < MaxImage && top > Block; back += Block) {
            top -= Block;
            if (back) std::memcpy(bytes + Block, bytes, HeaderSize);
            size_t from = 0;
            if (!read(top, bytes, Block)) {
                // The image may start inside this block, right after memory that isn't there.
                const uintptr_t page = (top + Block) & ~uintptr_t(0xFFF);
                from = size_t(page - top);
                if (from >= Block || !read(page, bytes + from, Block - from)) from = Block;
            }
            for (size_t at = Block; at > from;) {
                at -= 4;
                if (At<int64_t>(bytes + at) == ((int64_t(HeaderSize) << 1) | 1) &&
                    ReadLayout(top + at, bytes + at, row, read, name, out)) { why.clear(); return true; }
            }
            if (from) return false;
        }
        return false;
    }

    // Copies `count` values of `type` that live at `from` behind the copy, and points the 16-byte field at `field` there.
    inline bool CopyContent(std::vector<uint8_t>& out, size_t field, uintptr_t from, int32_t count, int type, const ReadFn& read)
    {
        const size_t size = SizeOf(type), at = (out.size() + 7) & ~size_t(7);
        out.resize(at + size * size_t(count));
        if (!read(from, out.data() + at, size * size_t(count))) return false;
        const int64_t pointer = (int64_t(at - field) << 1) | 1;
        std::memcpy(out.data() + field, &pointer, 8);
        if (type != TypeString) return true;
        for (int32_t i = 0; i < count; ++i) {
            const size_t text = at + 16 * size_t(i);
            const int32_t chars = At<int32_t>(out.data() + text + 8);
            if (chars < 0 || chars > MaxElements) return false;
            if (chars && !CopyContent(out, text, Target(from + 16 * size_t(i), At<int64_t>(out.data() + text)), chars, 4, read)) return false;
        }
        return true;
    }

    // `out`: the row at `row` with its arrays and strings, naming `materia` (an FName) instead of its own materia.
    inline bool Build(uintptr_t row, uint64_t materia, const ReadFn& read, const NameFn& name, std::vector<uint8_t>& out, std::string& why)
    {
        Layout layout;
        if (!FindLayout(row, read, name, layout, why)) return false;
        std::vector<uint8_t> copy(layout.stride);
        if (!read(row, copy.data(), copy.size())) { why = "row unreadable"; return false; }
        bool named = false;
        for (const Column& c : layout.columns) {
            if (!c.array && c.type != TypeString) continue;
            const int32_t count = At<int32_t>(copy.data() + c.offset + 8);
            if (count < 0 || count > MaxElements) { why = c.name + ": bad count"; return false; }
            if (!count) continue;
            const uintptr_t from = Target(row + c.offset, At<int64_t>(copy.data() + c.offset));
            const size_t at = (copy.size() + 7) & ~size_t(7);
            if (!CopyContent(copy, c.offset, from, count, c.array ? c.type : 4, read)) { why = c.name + ": unreadable"; return false; }
            if (c.array && c.type == TypeName && c.name == MateriaColumn && count == 1) {
                std::memcpy(copy.data() + at, &materia, 8);
                named = true;
            }
        }
        if (!named) { why = std::string("the template row doesn't name one materia in ") + MateriaColumn; return false; }
        out = std::move(copy);
        return true;
    }
}
