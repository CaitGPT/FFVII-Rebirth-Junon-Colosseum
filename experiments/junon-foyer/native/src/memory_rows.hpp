// Our rows for tables that another mod may replace, added to the loaded table (table_rows.hpp) instead of shipping the
// table in our archive, where only one mod's copy counts (issue 902). Today that is Item: the Invitation.
//
// When: at start-up the game registers its core tables once (RegisterTables) and builds its own lists from them, the map
// from an item's number to its row among them. A row added later is missing from those lists. So the helper gets in
// front of the routine when its DLL loads (UE4SS starts C++ mods 20 s or more before it runs) and adds the rows just before it.
// UE4SS isn't ready then, so this uses only the address map library and the game's own FName constructor.
//
// RegisterTables(slot, id, level): slot 0 is the core tables. level +0x228 {pointer, count}: its data levels, each with
// its table assets at +0x30 {pointer, count}. An asset: name +0x18, image +0x38, rows object +0x58, whose +0x60 and +0x68
// hold the image and its row list again.
#pragma once
#include <windows.h>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <vector>
#include "rebirth_addr.h"
#include "table_rows.hpp"

namespace memory_rows
{
    namespace addr = REBIRTH_ADDR_NAMESPACE;
    using LogFn = void (*)(const std::string& line, bool fault);
    using RegisterFn = void(__fastcall*)(uint8_t slot, void* id, void* level);
    using NameCtorFn = uint64_t*(__fastcall*)(uint64_t* self, const wchar_t* text, int32_t find);

    // The routine itself is left as it is: OG Enemy Skill 1.1.0 and other mods find it by its bytes in the running game,
    // so a jump written there would switch them off. The game's calls to it are pointed at us instead, and we call on to
    // the routine, with whatever hooks it has by then. The pattern leaves out the bytes that such hooks replace (at +0 and
    // +9); the length in the je tells it from its twin, which unregisters.
    constexpr const char* RegisterPatterns[] = {
        "CE 04 00 00 ?? ?? ?? ?? ?? 88 4C 24 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E1 B8 D8 00 00 00",    // 1.005
        "B1 04 00 00 ?? ?? ?? ?? ?? 88 4C 24 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E1 B8 D8 00 00 00"};   // before
    constexpr int RegisterBack = -5;
    constexpr size_t MostCalls = 32;

    struct Sites { uintptr_t registerTables = 0, nameCtor = 0; std::vector<uintptr_t> calls; };
    // Every call (E8 rel32) to `function` in the game's code.
    inline std::vector<uintptr_t> CallsTo(uintptr_t image, uintptr_t function)
    {
        std::vector<uintptr_t> out;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
        const auto* section = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
            if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE) || section->Misc.VirtualSize < 5) continue;
            const auto* at = reinterpret_cast<const uint8_t*>(image + section->VirtualAddress);
            const auto* const last = at + section->Misc.VirtualSize - 5;
            for (; at <= last && (at = static_cast<const uint8_t*>(std::memchr(at, 0xE8, size_t(last - at) + 1))) != nullptr; ++at)
                if (reinterpret_cast<uintptr_t>(at) + 5 + intptr_t(table_rows::At<int32_t>(at + 1)) == function) out.push_back(reinterpret_cast<uintptr_t>(at));
        }
        return out;
    }
    inline bool Find(Sites& out, std::string& why)
    {
        auto reg = addr::scan(RegisterPatterns[0], RegisterBack);
        if (!reg) reg = addr::scan(RegisterPatterns[1], RegisterBack);
        if (!reg) { why = std::string("RegisterTables: ") + reg.detail; return false; }
        const auto ctor = addr::resolve("ue.FName.FName_TCHAR", true);
        if (!ctor) { why = std::string("FName: ") + ctor.detail; return false; }
        out = {reg.address, ctor.address, CallsTo(reg.address - addr::rva_of(reg.address), reg.address)};
        if (out.calls.empty() || out.calls.size() > MostCalls) { why = "RegisterTables: " + std::to_string(out.calls.size()) + " calls"; return false; }
        return true;
    }

    inline Sites sites;
    inline LogFn log = nullptr;
    inline std::vector<table_rows::Table> tables;
    inline RegisterFn original = nullptr;
    inline bool done = false;

    inline bool Peek(uintptr_t at, void* out, size_t n)
    {
        if (at < 0x10000) return false;
        __try { std::memcpy(out, reinterpret_cast<const void*>(at), n); return true; } __except (1) { return false; }
    }
    inline uint64_t NameOf(const std::string& text)
    {
        if (text.empty()) return 0;
        const std::wstring wide(text.begin(), text.end());   // our rows' names are ASCII
        uint64_t raw = 0;
        reinterpret_cast<NameCtorFn>(sites.nameCtor)(&raw, wide.c_str(), 1);   // FNAME_Add
        return raw;
    }
    inline bool MergeInto(const uint8_t* image, const table_rows::Table* table, table_rows::Block* block, std::string* why)
    {
        return table_rows::Merge(image, *table, NameOf, *block, *why);
    }
    inline int GuardedMerge(const uint8_t* image, const table_rows::Table* table, table_rows::Block* block, std::string* why)
    {
        __try { return MergeInto(image, table, block, why) ? 1 : 0; } __except (1) { return -1; }
    }
    inline bool Swap(uintptr_t asset, uintptr_t rows, uintptr_t image)
    {
        __try {
            *reinterpret_cast<uintptr_t*>(rows + 0x68) = image + 0x48;
            *reinterpret_cast<uintptr_t*>(rows + 0x60) = image;
            *reinterpret_cast<uintptr_t*>(asset + 0x38) = image;
            return true;
        } __except (1) { return false; }
    }
    // One table: "" when it has our rows, otherwise why not (it is then as it was).
    inline std::string AddTo(uintptr_t asset, const table_rows::Table& table, int& added)
    {
        uintptr_t image = 0, rows = 0, seen = 0, list = 0;
        uint8_t mapped = 0;
        if (!Peek(asset + 0x38, &image, 8) || image < 0x10000 || !Peek(asset + 0x58, &rows, 8) || !Peek(asset + 0x30, &mapped, 1) ||
            !Peek(rows + 0x60, &seen, 8) || !Peek(rows + 0x68, &list, 8)) return "unreadable";
        if (seen != image || list != image + 0x48 || mapped != 1) return "kept another way than expected";
        table_rows::Block block;
        std::string why;
        const int ok = GuardedMerge(reinterpret_cast<const uint8_t*>(image), &table, &block, &why);
        if (ok < 0) return "unreadable rows";
        if (!ok) return why;
        added = block.added;
        if (!added) return "";
        // The game's from here on, for the session. The old block stays: something may still point into it.
        return Swap(asset, rows, reinterpret_cast<uintptr_t>(block.memory.release())) ? "" : "could not be changed";
    }
    // The core table with this name, 0 when the level doesn't bring it.
    inline uintptr_t AssetIn(uintptr_t level, const std::string& name)
    {
        const uint64_t wanted = NameOf(name);
        uintptr_t parts = 0;
        int32_t count = 0;
        if (!Peek(level + 0x228, &parts, 8) || !Peek(level + 0x230, &count, 4) || count < 0 || count > 4096) return 0;
        for (int32_t p = 0; p < count; ++p) {
            uintptr_t part = 0, assets = 0;
            int32_t many = 0;
            if (!Peek(parts + 8 * uintptr_t(p), &part, 8) || !Peek(part + 0x30, &assets, 8) || !Peek(part + 0x38, &many, 4) || many < 0 || many > 65536) continue;
            for (int32_t a = 0; a < many; ++a) {
                uintptr_t asset = 0;
                uint64_t raw = 0;
                if (Peek(assets + 8 * uintptr_t(a), &asset, 8) && Peek(asset + 0x18, &raw, 8) && raw == wanted) return asset;
            }
        }
        return 0;
    }
    inline void AddAll(uintptr_t level)
    {
        const ULONGLONG start = GetTickCount64();
        for (const auto& t : tables) {
            const uintptr_t asset = AssetIn(level, t.name);
            int added = 0;
            const std::string why = asset ? AddTo(asset, t, added) : "not among the game's core tables";
            if (why.empty()) log(t.name + ": " + std::to_string(added) + " row(s) added in memory, " + std::to_string(GetTickCount64() - start) + " ms", false);
            else log(t.name + ": our rows were not added: " + why, true);
        }
        done = true;
    }
    inline void __fastcall OnRegister(uint8_t slot, void* id, void* level)
    {
        if (slot == 0 && level) { try { AddAll(reinterpret_cast<uintptr_t>(level)); } catch (...) { log("our rows were not added: exception", true); } }
        original(slot, id, level);
    }

    inline void AbsoluteJump(uint8_t* at, uintptr_t to)
    {
        const uint8_t jump[] = {0xFF, 0x25, 0, 0, 0, 0};   // jmp [rip+0]
        std::memcpy(at, jump, 6);
        std::memcpy(at + 6, &to, 8);
    }
    inline uint8_t* Near(uintptr_t function)
    {
        for (uintptr_t step = 0x10000; step < 0x70000000; step += 0x10000)
            for (const uintptr_t at : {function - step, function + step})
                if (void* p = VirtualAlloc(reinterpret_cast<void*>(at & ~uintptr_t(0xFFFF)), 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) return static_cast<uint8_t*>(p);
        return nullptr;
    }
    inline bool Take(std::string& why)
    {
        original = reinterpret_cast<RegisterFn>(sites.registerTables);
        uint8_t* const stub = Near(sites.registerTables);
        if (!stub) { why = "no memory near the game"; return false; }
        AbsoluteJump(stub, reinterpret_cast<uintptr_t>(&OnRegister));
        FlushInstructionCache(GetCurrentProcess(), stub, 16);
        for (const uintptr_t call : sites.calls) {
            const int64_t distance = int64_t(reinterpret_cast<uintptr_t>(stub)) - int64_t(call + 5);
            if (distance > INT32_MAX || distance < INT32_MIN) { why = "no memory near the game"; return false; }
        }
        for (const uintptr_t call : sites.calls) {
            const auto now = long(int64_t(sites.registerTables) - int64_t(call + 5)), next = long(int64_t(reinterpret_cast<uintptr_t>(stub)) - int64_t(call + 5));
            DWORD old = 0;
            if (!VirtualProtect(reinterpret_cast<void*>(call), 5, PAGE_EXECUTE_READWRITE, &old)) { why = "code can't be written"; return false; }
            const bool ok = _InterlockedCompareExchange(reinterpret_cast<volatile long*>(call + 1), next, now) == now;
            VirtualProtect(reinterpret_cast<void*>(call), 5, old, &old);
            FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(call), 5);
            if (!ok) { why = "another mod changed a call at the same moment"; return false; }
        }
        return true;
    }
    // From the mod's constructor.
    inline void Begin(const std::wstring& file, LogFn report)
    {
        log = report;
        std::ifstream in(file.c_str(), std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(in), {}};
        std::string why;
        if (!table_rows::Load(bytes, tables)) log("junon-rows.bin is missing or damaged: reinstall the mod", true);
        else if (!Find(sites, why) || !Take(why)) log("our rows can't be added: " + why, true);
        else log("our rows go in when the game registers its tables (" + std::to_string(sites.calls.size()) + " calls)", false);
    }
}
