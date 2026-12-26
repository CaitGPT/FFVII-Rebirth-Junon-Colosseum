// Offline check of table_rows.hpp (not shipped): table_rows_test <rows.bin> <folder>
// For every table in rows.bin, reads <folder>/<table>.blob (tests/check_memory_rows.py makes them from table files: the frozen image with its names
// written in, as in the running game), adds our rows, and writes every row of the result as text to <folder>/<table>.merged, read only through the
// new block's own pointers. The script compares them with the tables DataBuilder made. Also here: nothing is added twice, every key is found
// through its bucket, the old block is untouched, and damaged input is refused.
// Blob: int32 name count, per name int32 length + bytes, int32 image size, image.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <unordered_map>

#include "../src/table_rows.hpp"

using namespace table_rows;
static int failed = 0;
static void Check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str()); if (!ok) ++failed; }
static std::string File(const std::string& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }

struct Names
{
    std::vector<std::string> all;
    std::unordered_map<std::string, uint32_t> index;
    static std::string Lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
    void Add(const std::string& s) { index.emplace(Lower(s), uint32_t(all.size())); all.push_back(s); }
    uint64_t Get(const std::string& text)   // splits "Boss_10" into "Boss" and 11, as the engine does
    {
        std::string plain = text;
        uint32_t number = 0;
        const size_t cut = text.rfind('_');
        if (cut != std::string::npos && cut > 0 && cut + 1 < text.size() && text.find_first_not_of("0123456789", cut + 1) == std::string::npos &&
            (cut + 2 == text.size() || text[cut + 1] != '0') && text.size() - cut < 11) { plain = text.substr(0, cut); number = uint32_t(std::stoul(text.substr(cut + 1))) + 1; }
        if (!index.count(Lower(plain))) Add(plain);
        return uint64_t(number) << 32 | index[Lower(plain)];
    }
    std::string Text(uint64_t raw) const { const uint32_t n = uint32_t(raw >> 32); return all.at(uint32_t(raw)) + (n ? "_" + std::to_string(n - 1) : ""); }
};

static std::string Dump(const uint8_t* base, const Table& ours, Names& names)
{
    Image i;
    if (!Open(base, i)) return "unreadable";
    std::string out;
    std::vector<std::pair<const Column*, size_t>> columns;
    size_t stride = 0, widest = 1;
    for (int32_t c = 0; c < i.column_count; ++c) {
        const std::string n = names.Text(At<uint64_t>(i.columns + 12 * c));
        const Column* k = nullptr;
        for (const Column& x : ours.columns) if (x.name == n) k = &x;
        if (!k) return "column " + n;
        const size_t align = k->array ? 8 : AlignOf(k->type);
        const size_t at = Up(stride, align);
        stride = at + (k->array ? 16 : SizeOf(k->type));
        if (align > widest) widest = align;
        columns.push_back({k, at});
    }
    stride = Up(stride, widest);
    auto element = [&](const uint8_t* p, int type) {
        char hex[4];
        if (type == TypeName) { const uint64_t raw = At<uint64_t>(p); out += raw ? names.Text(raw) : ""; return; }
        const uint8_t* d = p;
        size_t n = SizeOf(type);
        if (type == TypeString) { n = 2 * size_t(At<int32_t>(p + 8)); d = n ? Follow(p) : p; }
        for (size_t b = 0; b < n; ++b) { std::snprintf(hex, sizeof hex, "%02x", d[b]); out += hex; }
    };
    for (int32_t r = 0; r < i.count; ++r) {
        const uint8_t* key = i.keys + 20 * size_t(r);
        out += names.Text(At<uint64_t>(key));
        const uint8_t* row = i.rows + stride * size_t(At<int32_t>(key + 8));
        for (const auto& [c, at] : columns) {
            out += "\t";
            if (!c->array) { element(row + at, c->type); continue; }
            const int32_t n = At<int32_t>(row + at + 8);
            out += "[" + std::to_string(n) + "]";
            for (int32_t k = 0; k < n; ++k) { element(Follow(row + at) + SizeOf(c->type) * size_t(k), c->type); out += "|"; }
        }
        out += "\n";
    }
    return out;
}
static bool Buckets(const uint8_t* base)
{
    Image i;
    if (!Open(base, i)) return false;
    for (int32_t r = 0; r < i.count; ++r) {
        const uint8_t* key = i.keys + 20 * size_t(r);
        if (!(i.bits[r / 8] >> (r % 8) & 1) || Find(i, At<uint64_t>(key), uint64_t(At<int32_t>(key + 16))) != At<int32_t>(key + 8)) return false;
    }
    return true;
}

int main(int argc, char** argv)
{
    if (argc != 3) { std::printf("usage: table_rows_test <rows.bin> <folder>\n"); return 2; }
    const std::string file = File(argv[1]), folder = std::string(argv[2]) + "/";
    std::vector<Table> tables, junk;
    Check(Load(file, tables), "rows.bin reads");
    bool refused = true;
    for (size_t n = 0; n < file.size(); n += 97) refused = refused && !Load(file.substr(0, n), junk);
    Check(refused && !Load(file + "x", junk), "a cut or longer rows.bin is refused");
    for (const Table& t : tables) {
        const std::string blob = File(folder + t.name + ".blob");
        if (blob.empty()) { Check(false, t.name + ": no blob"); continue; }
        Reader r{blob};
        Names names;
        for (int32_t n = r.Count(1 << 20); n > 0; --n) names.Add(r.Text());
        const std::string bytes = r.Bytes(size_t(r.Get<int32_t>()));
        std::vector<uint64_t> memory(bytes.size() / 8 + 1);
        auto* image = reinterpret_cast<uint8_t*>(memory.data());
        std::memcpy(image, bytes.data(), bytes.size());
        const NameFn name = [&](const std::string& s) { return names.Get(s); };
        Block block, again;
        std::string why;
        const auto start = std::chrono::steady_clock::now();
        const bool ok = Merge(image, t, name, block, why);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        char took[64];
        std::snprintf(took, sizeof took, " (%d rows, %.1f ms, %zu KB)", block.added, ms, block.size / 1024);
        Check(ok, t.name + ": added" + took + " " + why);
        if (!ok) continue;
        if (block.added) {
            Check(Buckets(block.Data()), t.name + ": every key is in use and found through its bucket");
            Check(Merge(block.Data(), t, name, again, why) && !again.added, t.name + ": nothing to add the second time");
        }
        Check(!std::memcmp(image, bytes.data(), bytes.size()), t.name + ": the old block is untouched");
        std::ofstream(folder + t.name + ".merged", std::ios::binary) << Dump(block.added ? block.Data() : image, t, names);
        // What must leave the table alone.
        Table other = t;
        other.columns[0].type = other.columns[0].type == 1 ? 6 : 1;
        Check(!Merge(image, other, name, again, why), t.name + ": another column type is refused: " + why);
        other = t;
        other.columns.pop_back();
        Check(!Merge(image, other, name, again, why), t.name + ": another column count is refused: " + why);
        other = t;
        other.known_hash ^= 1;
        Check(!Merge(image, other, name, again, why), t.name + ": another hash is refused: " + why);
        std::vector<uint64_t> zero(16);
        Check(!Merge(reinterpret_cast<uint8_t*>(zero.data()), t, name, again, why), t.name + ": an empty block is refused");
    }
    std::printf("%s\n", failed ? "FAILED" : "all ok");
    return failed ? 1 : 0;
}
