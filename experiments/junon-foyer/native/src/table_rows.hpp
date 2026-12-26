// Adds rows to a loaded table in memory, so a mod needn't replace the table's file and works beside any mod that does.
// From our OG Enemy Skill (MIT), where it was proven in the game.
//
// A loaded table is one block, the "frozen image" (tools/DataBuilder/DataTable.cs), with its names filled in:
//   +0x00 row keys {pointer, count, max}: 20 bytes each (FName, row number, next key in the bucket, bucket)
//   +0x10 which keys are in use, one bit each {pointer, count, max}; +0x20 first free (-1), +0x24 how many free (0)
//   +0x28 buckets {pointer, count}: the first key of each, by the lower-case name's CityHash64 plus its number
//   +0x38 columns {pointer, count, max}: 12 bytes each (FName, type)      +0x48 rows {pointer, count, max}
// A pointer is (distance from itself << 1) | 1, 64 bits wide, so a block of ours can point into the game's.
//
// Merge builds a new block: the game's keys and rows (their pointers corrected for the move), then ours. The old block stays as it is, for
// anything that still points into it. Our rows come from junon-rows.bin in the mod's folder (DataBuilder's "rows"), matched by column name, so a table that
// another mod changed gets them too. Anything unexpected leaves the table alone. No Windows or UE4SS here: tests/table_rows_test.cpp runs
// this on table files.
#pragma once
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace table_rows
{
    using NameFn = std::function<uint64_t(const std::string&)>;   // text -> FName (8 bytes); the engine splits a number off
    constexpr int TypeString = 10, TypeName = 11;
    constexpr int32_t MaxRows = 100000, MaxColumns = 512;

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
    inline size_t AlignOf(int type) { return type == TypeString ? 8 : type == TypeName ? 4 : SizeOf(type); }
    inline size_t Up(size_t x, size_t a) { return (x + a - 1) / a * a; }

    // ---- rows.bin ----
    struct Column { std::string name; int32_t type{}; bool array{}; size_t at{}; };
    struct Value { std::vector<std::string> items; };                // raw bytes, a name's text, or a string's UTF-16 with its NUL
    struct Row { std::string name; uint64_t hash{}; std::vector<Value> values; };
    struct Table { std::string name; std::vector<Column> columns; std::string known; uint64_t known_hash{}; std::vector<Row> rows; };

    struct Reader
    {
        const std::string& b;
        size_t at = 0;
        bool ok = true;
        std::string Bytes(size_t n)
        {
            if (!ok || n > b.size() - at) { ok = false; return {}; }
            at += n;
            return b.substr(at - n, n);
        }
        template <class T> T Get() { T v{}; const std::string s = Bytes(sizeof(T)); if (ok) std::memcpy(&v, s.data(), sizeof(T)); return v; }
        int32_t Count(int32_t most) { const int32_t n = Get<int32_t>(); if (n < 0 || n > most) ok = false; return ok ? n : 0; }
        std::string Text() { return Bytes(size_t(Count(1 << 16))); }
    };
    inline bool Load(const std::string& file, std::vector<Table>& out)
    {
        Reader r{file};
        out.clear();
        if (r.Bytes(8) != "JCROWS01") return false;
        for (int32_t t = r.Count(64); t > 0 && r.ok; --t) {
            Table& table = out.emplace_back();
            table.name = r.Text();
            for (int32_t c = r.Count(MaxColumns); c > 0 && r.ok; --c) {
                Column& column = table.columns.emplace_back();
                column.name = r.Text();
                column.type = r.Get<int32_t>();
                column.array = r.Get<uint8_t>() != 0;
                if (!SizeOf(column.type)) r.ok = false;
            }
            table.known = r.Text();
            table.known_hash = r.Get<uint64_t>();
            for (int32_t n = r.Count(1000); n > 0 && r.ok; --n) {
                Row& row = table.rows.emplace_back();
                row.name = r.Text();
                row.hash = r.Get<uint64_t>();
                for (const Column& column : table.columns) {
                    Value& v = row.values.emplace_back();
                    for (int32_t i = column.array ? r.Count(4096) : 1; i > 0 && r.ok; --i)
                        v.items.push_back(column.type == TypeString || column.type == TypeName ? r.Text() : r.Bytes(SizeOf(column.type)));
                }
            }
        }
        return r.ok && r.at == file.size() && !out.empty();
    }

    // ---- The image ----
    template <class T> T At(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof(T)); return v; }
    template <class T> void Put(uint8_t* p, T v) { std::memcpy(p, &v, sizeof(T)); }
    inline const uint8_t* Follow(const uint8_t* field)
    {
        const int64_t p = At<int64_t>(field);
        return (p & 1) ? field + (p >> 1) : reinterpret_cast<const uint8_t*>(p);
    }
    inline void Point(uint8_t* field, const uint8_t* to) { Put<int64_t>(field, int64_t(uint64_t(to - field) << 1) | 1); }

    struct Image
    {
        const uint8_t *keys{}, *bits{}, *buckets{}, *columns{}, *rows{};
        int32_t count{}, bucket_count{}, column_count{};
    };
    inline bool Open(const uint8_t* base, Image& i)
    {
        i.count = At<int32_t>(base + 8);
        i.bucket_count = At<int32_t>(base + 0x30);
        i.column_count = At<int32_t>(base + 0x40);
        if (i.count <= 0 || i.count > MaxRows || At<int32_t>(base + 0x18) != i.count || At<int32_t>(base + 0x20) != -1 || At<int32_t>(base + 0x24) != 0 ||
            At<int32_t>(base + 0x50) != i.count || i.column_count <= 0 || i.column_count > MaxColumns || i.bucket_count <= 0 ||
            i.bucket_count > MaxRows * 2 || (i.bucket_count & (i.bucket_count - 1))) return false;
        for (const int at : {0x00, 0x10, 0x28, 0x38, 0x48}) if (!(At<int64_t>(base + at) & 1)) return false;
        i.keys = Follow(base);
        i.bits = Follow(base + 0x10);
        i.buckets = Follow(base + 0x28);
        i.columns = Follow(base + 0x38);
        i.rows = Follow(base + 0x48);
        return true;
    }
    // The row's number, through its bucket as the game does; -1 when it isn't there.
    inline int32_t Find(const Image& i, uint64_t name, uint64_t hash)
    {
        int32_t at = At<int32_t>(i.buckets + 4 * (hash & uint64_t(i.bucket_count - 1)));
        for (int32_t steps = 0; at >= 0 && at < i.count && steps < i.count; ++steps) {
            const uint8_t* key = i.keys + 20 * size_t(at);
            if (At<uint64_t>(key) == name) return At<int32_t>(key + 8);
            at = At<int32_t>(key + 12);
        }
        return -1;
    }

    // The live table's columns, with where each is in a row. Empty when a type is unknown.
    struct LiveColumn { uint64_t name; int32_t type; const Column* ours; int index; size_t at; };
    struct Block { std::unique_ptr<uint64_t[]> memory; size_t size{}; int added{}; uint8_t* Data() const { return reinterpret_cast<uint8_t*>(memory.get()); } };

    // False with a reason when the table can't take the rows; true with added = 0 when it has them all.
    inline bool Merge(const uint8_t* base, const Table& ours, const NameFn& name, Block& out, std::string& why)
    {
        Image old;
        if (!Open(base, old)) { why = "not a table as expected"; return false; }
        // Columns: the live ones, each matched with ours by name. A live "_Array" column is known by our record of it.
        std::vector<LiveColumn> live;
        size_t stride = 0, widest = 1;
        if (size_t(old.column_count) != ours.columns.size()) { why = "it has " + std::to_string(old.column_count) + " columns, not " + std::to_string(ours.columns.size()); return false; }
        std::vector<uint64_t> names;
        for (const Column& c : ours.columns) names.push_back(name(c.name));
        for (int32_t i = 0; i < old.column_count; ++i) {
            LiveColumn c{At<uint64_t>(old.columns + 12 * size_t(i)), At<int32_t>(old.columns + 12 * size_t(i) + 8), nullptr, -1, 0};
            for (size_t k = 0; k < names.size(); ++k) if (names[k] == c.name && names[k]) { c.ours = &ours.columns[k]; c.index = int(k); break; }
            if (!c.ours || c.ours->type != c.type) { why = "column " + std::to_string(i) + " is not one we know"; return false; }
            const size_t align = c.ours->array ? 8 : AlignOf(c.type);
            c.at = Up(stride, align);
            stride = c.at + (c.ours->array ? 16 : SizeOf(c.type));
            widest = align > widest ? align : widest;
            live.push_back(c);
        }
        stride = Up(stride, widest);
        // The game's own hash: a row we know must be where it puts it.
        if (Find(old, name(ours.known), ours.known_hash) < 0) { why = "no row " + ours.known; return false; }
        std::vector<const Row*> add;
        std::vector<uint64_t> add_names;
        for (const Row& r : ours.rows) {
            const uint64_t n = name(r.name);
            if (!n) { why = "no name for " + r.name; return false; }
            if (Find(old, n, r.hash) >= 0) continue;
            add.push_back(&r);
            add_names.push_back(n);
        }
        out = Block{};
        if (add.empty()) return true;

        // Sizes: header, keys, bits, buckets, rows, then what our rows point at.
        const size_t total = size_t(old.count) + add.size(), words = Up(total, 32) / 32, old_words = Up(size_t(old.count), 32) / 32;
        const size_t keys = 0x58, bits = Up(keys + 20 * total, 4), buckets = bits + 4 * words, rows = Up(buckets + 4 * size_t(old.bucket_count), 16);
        size_t tail = Up(rows + stride * total, 16), extra = 0;
        for (const Row* r : add)
            for (const LiveColumn& c : live)
                for (const std::string& item : r->values[size_t(c.index)].items) extra += Up(SizeOf(c.type), 8) + (c.type == TypeString ? Up(item.size(), 8) : 0) + 16;
        out.size = tail + extra;
        out.memory = std::make_unique<uint64_t[]>(out.size / 8 + 2);
        uint8_t* const b = out.Data();

        std::memcpy(b, base, 0x58);
        std::memcpy(b + keys, old.keys, 20 * size_t(old.count));
        std::memcpy(b + bits, old.bits, 4 * old_words);
        std::memcpy(b + buckets, old.buckets, 4 * size_t(old.bucket_count));
        std::memcpy(b + rows, old.rows, stride * size_t(old.count));
        for (int32_t r = 0; r < old.count; ++r)
            for (const LiveColumn& c : live) {
                if (!c.ours->array && c.type != TypeString) continue;
                const size_t at = stride * size_t(r) + c.at;
                if (At<int64_t>(old.rows + at) & 1) Point(b + rows + at, Follow(old.rows + at));
            }
        auto element = [&](uint8_t* to, int type, const std::string& item) {
            if (type == TypeName) Put<uint64_t>(to, item.empty() ? 0 : name(item));
            else if (type == TypeString) {
                Put<int32_t>(to + 8, int32_t(item.size() / 2));
                Put<int32_t>(to + 12, int32_t(item.size() / 2));
                if (item.empty()) return;
                std::memcpy(b + tail, item.data(), item.size());
                Point(to, b + tail);
                tail = Up(tail + item.size(), 8);
            }
            else std::memcpy(to, item.data(), item.size());
        };
        for (size_t k = 0; k < add.size(); ++k) {
            const int32_t index = old.count + int32_t(k);
            uint8_t* const key = b + keys + 20 * size_t(index);
            uint8_t* const bucket = b + buckets + 4 * (add[k]->hash & uint64_t(old.bucket_count - 1));
            Put<uint64_t>(key, add_names[k]);
            Put<int32_t>(key + 8, index);
            Put<int32_t>(key + 12, At<int32_t>(bucket));
            Put<int32_t>(key + 16, int32_t(add[k]->hash & uint64_t(old.bucket_count - 1)));
            Put<int32_t>(bucket, index);
            b[bits + size_t(index) / 8] |= uint8_t(1u << (index % 8));
            for (const LiveColumn& c : live) {
                uint8_t* const field = b + rows + stride * size_t(index) + c.at;
                const std::vector<std::string>& items = add[k]->values[size_t(c.index)].items;
                if (!c.ours->array) { element(field, c.type, items.at(0)); continue; }
                Put<int32_t>(field + 8, int32_t(items.size()));
                Put<int32_t>(field + 12, int32_t(items.size()));
                if (items.empty()) continue;
                uint8_t* const data = b + tail;
                tail = Up(tail + SizeOf(c.type) * items.size(), 8);
                Point(field, data);
                for (size_t n = 0; n < items.size(); ++n) element(data + SizeOf(c.type) * n, c.type, items[n]);
            }
        }
        if (tail > out.size) { why = "our rows don't fit"; return false; }
        Point(b, b + keys);
        Point(b + 0x10, b + bits);
        Point(b + 0x28, b + buckets);
        Point(b + 0x38, old.columns);
        Point(b + 0x48, b + rows);
        for (const int at : {0x08, 0x18, 0x50}) Put<int32_t>(b + at, int32_t(total));
        for (const int at : {0x0C, 0x54}) Put<int32_t>(b + at, int32_t(total));
        Put<int32_t>(b + 0x1C, int32_t(words * 32));
        // Read back as the game reads it: every old row still found, and ours.
        Image now;
        if (!Open(b, now)) { why = "the new table doesn't read back"; return false; }
        for (size_t k = 0; k < add.size(); ++k)
            if (Find(now, add_names[k], add[k]->hash) != old.count + int32_t(k)) { why = add[k]->name + " doesn't read back"; return false; }
        if (Find(now, name(ours.known), ours.known_hash) != Find(old, name(ours.known), ours.known_hash)) { why = "the game's rows don't read back"; return false; }
        out.added = int(add.size());
        return true;
    }
}
