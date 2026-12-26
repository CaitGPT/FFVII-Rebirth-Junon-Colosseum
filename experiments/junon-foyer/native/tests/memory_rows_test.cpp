// Offline check of memory_rows.hpp (not shipped): memory_rows_test <rows.bin> <Item.blob> <ff7rebirth_.exe> [more exes]
// 1. On each exe, mapped as the loader maps it, the registering routine and the FName constructor are found, and the
//    routine is left findable for other mods, whose hooks may come before or after ours. 2. End to end on a stand-in routine and level around the real Item table: the
//    row is in the table when the game's part runs, other slots and a null level change nothing, and a hook that was
//    there first still runs. Blobs come from tests/check_memory_rows.py --blobs.
#include <chrono>
#include <cstdio>
#include <unordered_map>
#include "../src/memory_rows.hpp"
#include "image.h"

static int failed = 0;
static void Check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str()); if (!ok) ++failed; }
static std::string File(const char* p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }

static std::vector<std::wstring> names;
static uint64_t* __fastcall FakeName(uint64_t* self, const wchar_t* text, int32_t)
{
    std::wstring plain = text;
    uint32_t number = 0;
    const size_t cut = plain.rfind(L'_');
    if (cut != std::wstring::npos && cut && cut + 1 < plain.size() && plain.find_first_not_of(L"0123456789", cut + 1) == std::wstring::npos &&
        (cut + 2 == plain.size() || plain[cut + 1] != L'0')) { number = uint32_t(std::stoul(plain.substr(cut + 1))) + 1; plain.resize(cut); }
    size_t i = 0;
    while (i < names.size() && _wcsicmp(names[i].c_str(), plain.c_str())) ++i;
    if (i == names.size()) names.push_back(plain);
    *self = uint64_t(number) << 32 | i;
    return self;
}
static std::string said;
static void Log(const std::string& line, bool fault) { said += (fault ? "FAULT " : "") + line + "\n"; }

static uintptr_t asset[14];
static int calls = 0, rows_then = 0, others = 0;
static void __fastcall Game(uint8_t, void*, void*) { ++calls; rows_then = table_rows::At<int32_t>(reinterpret_cast<uint8_t*>(asset[7]) + 0x50); }
static void __fastcall Other(uint8_t slot, void* id, void* level) { ++others; Game(slot, id, level); }

// OG Enemy Skill 1.1.0's own search pattern (its native/src/sites.hpp), run on the game's memory after our helper.
static const uint8_t EnemySkill[] = {0x4D,0x85,0xC0,0x0F,0x84,0xCE,0x04,0,0,0x48,0x89,0x54,0x24,0x10,0x88,0x4C,0x24,0x08,0x55,0x53,0x56,0x57,
    0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8D,0x6C,0x24,0xE1,0xB8,0xD8,0,0,0};
// A stand-in: the routine at +0, a caller at +0x800.
static uint8_t* Routine()
{
    auto* p = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    memory_rows::AbsoluteJump(p, reinterpret_cast<uintptr_t>(&Game));
    const uint8_t caller[] = {0x48, 0x83, 0xEC, 0x28, 0xE8, 0, 0, 0, 0, 0x48, 0x83, 0xC4, 0x28, 0xC3};
    std::memcpy(p + 0x800, caller, sizeof caller);
    const int32_t d = -(0x804 + 5);
    std::memcpy(p + 0x805, &d, 4);
    return p;
}
static void HookIt(uint8_t* p) { memory_rows::AbsoluteJump(p, reinterpret_cast<uintptr_t>(&Other)); }

int main(int argc, char** argv)
{
    if (argc < 4) { std::printf("usage: memory_rows_test <rows.bin> <Item.blob> <exe> ...\n"); return 2; }
    background_priority();
    namespace addr = REBIRTH_ADDR_NAMESPACE;
    for (int i = 3; i < argc; ++i) {
        const std::wstring path(argv[i], argv[i] + std::strlen(argv[i]));
        Image img;
        if (!map_exe(path.c_str(), img)) { Check(false, std::string(argv[i]) + ": cannot map"); continue; }
        addr::bind_module(reinterpret_cast<uintptr_t>(img.base));
        memory_rows::Sites s;
        std::string why;
        const bool ok = memory_rows::Find(s, why);
        char at[80] = "";
        if (ok) std::snprintf(at, sizeof at, " RegisterTables %x, FName %x", addr::rva_of(s.registerTables), addr::rva_of(s.nameCtor));
        const auto start = std::chrono::steady_clock::now();
        if (ok) memory_rows::CallsTo(reinterpret_cast<uintptr_t>(img.base), s.registerTables);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        std::string list = " calls";
        for (const auto c : s.calls) { char one[16]; std::snprintf(one, sizeof one, " %x", addr::rva_of(c)); list += one; }
        Check(ok, std::string(argv[i]) + at + list + " (" + std::to_string(ms) + " ms) " + why);
        if (!ok) continue;
        auto* const code = reinterpret_cast<uint8_t*>(s.registerTables);
        memory_rows::sites = s;
        Check(memory_rows::Take(why) && !std::memcmp(code, EnemySkill, 5) && !std::memcmp(code + 7, EnemySkill + 7, sizeof EnemySkill - 7), "  our calls in place, the routine still as Enemy Skill 1.1.0 searches for it " + why);
        DWORD old = 0;
        VirtualProtect(code, 64, PAGE_EXECUTE_READWRITE, &old);
        for (const int hook : {0, 9}) {   // hooks there first: at +0 (our shared base), at +9 (Enemy Skill 1.1.0)
            uint8_t was[5];
            std::memcpy(was, code + hook, 5);
            std::memset(code + hook, 0x90, 5); code[hook] = 0xE9;
            memory_rows::Sites again;
            for (const auto c : s.calls) { const int32_t d = int32_t(int64_t(s.registerTables) - int64_t(c + 5)); DWORD o; VirtualProtect(reinterpret_cast<void*>(c), 5, PAGE_EXECUTE_READWRITE, &o); std::memcpy(reinterpret_cast<void*>(c + 1), &d, 4); }
            Check(memory_rows::Find(again, why) && again.registerTables == s.registerTables && again.calls == s.calls, "  found behind a hook at +" + std::to_string(hook));
            std::memcpy(code + hook, was, 5);
        }
    }
    const std::string blob = File(argv[2]);
    table_rows::Reader r{blob};
    for (int32_t n = r.Count(1 << 20); n > 0; --n) { const std::string s = r.Text(); names.emplace_back(s.begin(), s.end()); }
    const std::string bytes = r.Bytes(size_t(r.Get<int32_t>()));
    Check(r.ok && table_rows::Load(File(argv[1]), memory_rows::tables), "rows and table read");
    memory_rows::log = Log;
    for (const int kind : {0, 1, 2}) {
        const bool hooked = kind != 0;
        const std::string tag = kind == 0 ? "alone: " : kind == 1 ? "another mod's hook first: " : "another mod's hook later: ";
        std::vector<uint64_t> image(bytes.size() / 8 + 1);
        std::memcpy(image.data(), bytes.data(), bytes.size());
        const uintptr_t base = reinterpret_cast<uintptr_t>(image.data());
        const int32_t before = table_rows::At<int32_t>(reinterpret_cast<uint8_t*>(base) + 0x50);
        uintptr_t rows[14]{};
        rows[12] = base; rows[13] = base + 0x48;
        std::memset(asset, 0, sizeof asset);
        FakeName(reinterpret_cast<uint64_t*>(&asset[3]), L"Item", 1);
        asset[6] = 1; asset[7] = base; asset[11] = reinterpret_cast<uintptr_t>(rows);
        uintptr_t decoy[14]{};
        decoy[3] = asset[3] + 1;
        uintptr_t assets[] = {0, reinterpret_cast<uintptr_t>(decoy), reinterpret_cast<uintptr_t>(asset)};
        uintptr_t part[8]{};
        part[6] = reinterpret_cast<uintptr_t>(assets); part[7] = 3;
        uintptr_t parts[] = {reinterpret_cast<uintptr_t>(part)};
        std::vector<uintptr_t> level(0x50);
        level[0x228 / 8] = reinterpret_cast<uintptr_t>(parts); level[0x230 / 8] = 1;

        uint8_t* const routine = Routine();
        if (kind == 1) HookIt(routine);
        memory_rows::sites = {reinterpret_cast<uintptr_t>(routine), reinterpret_cast<uintptr_t>(&FakeName), {reinterpret_cast<uintptr_t>(routine) + 0x804}};
        std::string why;
        Check(memory_rows::Take(why), tag + "taken over " + why);
        if (kind == 2) HookIt(routine);
        auto* const call = reinterpret_cast<memory_rows::RegisterFn>(routine + 0x800);
        calls = others = 0;
        said.clear();
        call(0, nullptr, nullptr);
        Check(calls == 1 && said.empty(), tag + "a null level goes to the game as it is");
        calls = others = 0;
        call(1, nullptr, level.data());
        Check(calls == 1 && rows_then == before && said.empty(), tag + "an area's tables pass through");
        call(0, nullptr, level.data());
        Check(calls == 2 && rows_then == before + 1 && others == (hooked ? 2 : 0), tag + "the row is there before the game's part: " + said);
        Check(rows[12] == asset[7] && rows[13] == asset[7] + 0x48, tag + "asset and rows object agree");
        said.clear();
        call(0, nullptr, level.data());
        Check(rows_then == before + 1 && said.find(": 0 row") != std::string::npos, tag + "not added twice: " + said);
        assets[2] = 0; said.clear();
        call(0, nullptr, level.data());
        Check(calls == 4 && said.find("FAULT") == 0, tag + "a missing table is reported, the game goes on: " + said);
    }
    uint8_t* const odd = Routine();
    odd[0x805] ^= 1;
    memory_rows::sites.registerTables = reinterpret_cast<uintptr_t>(odd);
    memory_rows::sites.calls = {reinterpret_cast<uintptr_t>(odd) + 0x804};
    std::string why;
    Check(!memory_rows::Take(why) && !why.empty(), "a changed call is left alone: " + why);
    std::printf("%s\n", failed ? "FAILED" : "all ok");
    return failed ? 1 : 0;
}
