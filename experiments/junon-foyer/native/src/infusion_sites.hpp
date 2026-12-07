// The game code behind infusion skills, found at start-up on any build of the game: no address is written here.
// Plain C++ over the address map library (namespace REBIRTH_ADDR_NAMESPACE), so the offline test
// (tests/infusion_sites_test.cpp) runs the same code on exe files. Reads the exe image only.
//
// Four sites are map entries: Mgr (game.party.PartyManager), Block (game.party.PartyBlock), Update
// (game.party.UpdatePlayerParameter) and RequestDtor (game.request.Dtor). The rest are found from them:
//   * MapClearKey: the skill-map key remover Update calls (`test rdx, rdx; je; ...` prologue). Each of its calls
//     in Update passes `lea r, [block+SkillMap]`, so SkillMap is read there.
//   * FindIndex: the map's key lookup, MapClearKey's first call (`call; cmp dword [rax], -1`). MapAddKey is the one
//     function that calls it with MapAddKey's prologue (`mov [rsp+10h], rdx; push rbx; ...`).
//   * AddRow: the skill-row adder Update calls (stores r9b first: its fourth argument is a byte).
//   * MapFind: AddRow's call with MapFind's prologue. MapAddKey, MapFind and MapClearKey must share FindIndex.
//   * MakeAccessor: the accessor maker Update calls right after storing a field (`mov [r+disp], r; call`). The
//     accessor copy Update hands to AddRow carries a vtable (`lea rax, [vtable]` before the call); MakeAccessor
//     must install that same vtable. (Its body differs: the 2025-11-04 build inlines the row lookup.)
//   * ApplyResist: Update's callee that addresses [block+0x20b0], the status resist list (that offset is the
//     anchor). Its first call after that `lea` is StatusResist, the next call SpecialResist; the special list's
//     offset (0x20c0) is read from the `add r, imm32` (or `lea`) between them, and the loop bounds (16 and 3) are
//     checked after each call.
//   * The resist getters are jump-table thunks in two shapes, both accepted (ResistShape):
//       JumpTable: `movsxd rax, edx; lea rdx, [table]; add rsp, 28h; jmp [rdx+rax*8]` (builds before 2025-11);
//       LoadJump:  `movsxd rax, edx; lea rdx, [table]; mov rdx, [rdx+rax*8]; add rsp, 28h; jmp rdx` (2025-11, 1.005).
//     Either way the table holds one stub per index that bounds-checks one list of the equipment row. The status
//     table must be 16 stubs checking +0xa8 with indexes 0..15, the special one 3 stubs checking +0xb8.
//   * Block: BlockStart (`add rax, 88h`) and BlockSize (`imul rax, rcx, 22e8h`) are read from its code, with the
//     4 variants per party type (`cmp al, 4` and `lea rcx, [rax+rbx*4]`).
//   * Update must read the request's +0xbd byte at its start (the flags the helper sets live there).
//   * Query (optional, a diagnostic read): the PartyBlock caller with Query's prologue (`mov [rsp+20h], r9b;
//     push rbx`) that passes `lea rcx, [block+SkillMap]` to a call. Its absence is not a failure.
// Every pattern is at most 16 bytes; call and rip displacements are left open.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "rebirth_addr.h"

namespace infusion_sites
{
    namespace addr = REBIRTH_ADDR_NAMESPACE;

    enum class ResistShape : uint8_t { Unknown, JumpTable, LoadJump };

    struct Sites
    {
        // addresses in the running (or mapped) image
        uintptr_t mgr = 0, block = 0, mapAddKey = 0, mapFind = 0, mapClearKey = 0, makeAccessor = 0, addRow = 0;
        uintptr_t statusResist = 0, specialResist = 0, update = 0, requestDtor = 0, query = 0;   // query: 0 if not found
        uintptr_t findIndex = 0, applyResist = 0, accessorVtable = 0;                            // found on the way
        ResistShape resistShape = ResistShape::Unknown;
        // party block layout, read from code
        uint32_t blockStart = 0, blockSize = 0, variants = 0, skillMap = 0, statusResistAt = 0, specialResistAt = 0;
        uint32_t statusCount = 0, specialCount = 0;    // stubs in each getter's table
        int skillMapSites = 0;                         // Update's MapClearKey calls that showed SkillMap
        std::string queryWhy;                          // why Query was not found
    };

    namespace detail
    {
        inline bool Read(uintptr_t at, void* out, size_t n)
        {
            if(!addr::rva_of(at) || !addr::rva_of(at + n - 1)) return false;
            std::memcpy(out, reinterpret_cast<const void*>(at), n);
            return true;
        }
        inline uint32_t U32(uintptr_t at) { uint32_t v = 0; Read(at, &v, 4); return v; }
        inline uintptr_t Rel32(uintptr_t insn, int dispAt, int length)
        {
            int32_t d = 0;
            return Read(insn + dispAt, &d, 4) ? insn + length + d : 0;
        }
        inline std::string Hex(uintptr_t v)
        {
            char b[32];
            std::snprintf(b, sizeof b, "0x%x", addr::rva_of(v));
            return b;
        }
        inline std::string Why(const char* what, const addr::Result& r)
        {
            return std::string(what) + ": " + addr::status_name(r.status) + " (" + (r.detail ? r.detail : "") + ")";
        }
        // Every place in [from, from + span) where the pattern matches; first gets the first.
        inline int FindIn(uintptr_t from, size_t span, const char* pattern, uintptr_t& first)
        {
            int n = 0;
            for(size_t i = 0; i < span; ++i)
                if(addr::pattern_at(from + i, pattern) && n++ == 0) first = from + i;
            return n;
        }
        // The first direct call at or after `from` (up to span bytes), or 0.
        inline uintptr_t NextCall(uintptr_t from, size_t span)
        {
            for(size_t i = 0; i < span; ++i) {
                uint8_t op = 0;
                if(Read(from + i, &op, 1) && op == 0xE8) return from + i;
            }
            return 0;
        }
        // The end of the function starting at fn, from the image's .pdata (0 if fn starts no entry).
        inline uintptr_t FunctionEnd(uintptr_t fn)
        {
            const uint32_t fnRva = addr::rva_of(fn);
            if(!fnRva) return 0;
            const uintptr_t base = fn - fnRva;
            const uint32_t nt = U32(base + 0x3C);
            if(U32(base + nt) != 0x00004550) return 0;                     // "PE\0\0"
            uint16_t magic = 0;
            if(!Read(base + nt + 0x18, &magic, 2) || magic != 0x20B) return 0;
            const uint32_t dirRva = U32(base + nt + 0x18 + 0x70 + 3 * 8), dirSize = U32(base + nt + 0x18 + 0x70 + 3 * 8 + 4);
            if(!dirRva || dirSize < 12) return 0;
            size_t lo = 0, hi = dirSize / 12;
            while(lo < hi) {                                                 // entries are sorted by start
                const size_t mid = (lo + hi) / 2;
                const uint32_t begin = U32(base + dirRva + mid * 12);
                if(begin == fnRva) return base + U32(base + dirRva + mid * 12 + 4);
                if(begin < fnRva) lo = mid + 1; else hi = mid;
            }
            return 0;
        }

        // A resist getter: its shape, table and the run of stubs in the table (each `mov r, [rcx+8];
        // cmp dword [r+field], index; jg`), which must be exactly `length` long with indexes 0, 1, 2, ...
        inline bool CheckResist(const char* name, uintptr_t thunk, uint32_t field, uint32_t length, ResistShape& shape,
                                uint32_t& counted, std::string& why)
        {
            if(!addr::pattern_at(thunk, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 63 C2") || !addr::pattern_at(thunk + 0x10, "48 8D 15")) {
                why = std::string(name) + " at " + Hex(thunk) + ": not a table thunk"; return false;
            }
            if(addr::pattern_at(thunk + 0x17, "48 83 C4 28 48 FF 24 C2")) shape = ResistShape::JumpTable;
            else if(addr::pattern_at(thunk + 0x17, "48 8B 14 C2 48 83 C4 28 48 FF E2")) shape = ResistShape::LoadJump;
            else { why = std::string(name) + ": neither jump-table shape"; return false; }
            const uintptr_t table = Rel32(thunk + 0x10, 3, 7);
            for(counted = 0; counted < 64; ++counted) {
                // The table holds absolute addresses (relocated by the loader, or by tests/image.h).
                uint64_t stub = 0;
                if(!Read(table + counted * 8, &stub, 8) || !addr::rva_of(uintptr_t(stub))) break;
                uint8_t head[12]{};
                if(!Read(uintptr_t(stub), head, sizeof head)) break;
                // mov rax|rcx, [rcx+8] ; cmp dword [rax|rcx+field], index ; jg
                if(head[0] != 0x48 || head[1] != 0x8B || head[3] != 0x08 || head[4] != 0x83 || head[11] != 0x7F) break;
                uint32_t at = 0;
                std::memcpy(&at, head + 6, 4);
                if(at != field || head[10] != uint8_t(counted)) break;
            }
            if(counted != length) {
                char b[160];
                std::snprintf(b, sizeof b, "%s: its table holds %u stubs for +0x%x, not %u", name, counted, field, length);
                why = b; return false;
            }
            return true;
        }
    }

    // Fills s, or says why not. Code reads only; safe to call before the engine has started.
    inline bool Find(Sites& s, std::string& why)
    {
        using namespace detail;
        s = Sites{};
        const auto mgr = addr::resolve("game.party.PartyManager");
        if(!mgr) { why = Why("game.party.PartyManager", mgr); return false; }
        const auto block = addr::resolve("game.party.PartyBlock");
        if(!block) { why = Why("game.party.PartyBlock", block); return false; }
        const auto update = addr::resolve("game.party.UpdatePlayerParameter");
        if(!update) { why = Why("game.party.UpdatePlayerParameter", update); return false; }
        const auto dtor = addr::resolve("game.request.Dtor");
        if(!dtor) { why = Why("game.request.Dtor", dtor); return false; }
        s.mgr = mgr.address; s.block = block.address; s.update = update.address; s.requestDtor = dtor.address;

        const std::string fromUpdate = "Egame.party.UpdatePlayerParameter";
        const std::string clear = fromUpdate + "|C|@1|?48 85 D2 74 ?? 48 89 5C 24 08 48 89 74 24 18 57";
        const std::string addRow = fromUpdate + "|C|@1|?48 89 5C 24 08 44 88 4C 24 20 55 56 57 41 54 41";
        const std::string apply = fromUpdate + "|C|@1|J48&F8 8D 80&C0 B0 20 00 00|F";
        const std::string text[] = {
            clear,                                                                            // MapClearKey
            clear + "|IE8 ?? ?? ?? ?? 83 38 FF|@1",                                           // FindIndex
            clear + "|IE8 ?? ?? ?? ?? 83 38 FF|@1|R|-1|F|?48 89 54 24 10 53 B8 20 00 00 00 E8",    // MapAddKey
            addRow,                                                                           // AddRow
            addRow + "|C|@1|?40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 4C",                // MapFind
            fromUpdate + "|J48&FB 89 80&C0 ?? ?? 00 00 E8|+7|@1|?40 53 B8 20 00 00 00 E8",       // MakeAccessor
            addRow + "|R|-1|-C|?48 8D 05 ?? ?? ?? ?? 48 89 44 24 ?? E8|@3",                   // the copy's vtable
            apply,                                                                            // ApplyResist
            apply + "|J48&F8 8D 80&C0 B0 20 00 00|IE8|@1",                                    // StatusResist: the call after the lea
            apply + "|J48&F8 8D 80&C0 B0 20 00 00|IE8|+5|IE8|@1",                             // SpecialResist: the call after that
            "Egame.party.PartyBlock|R|-1|F|?44 88 4C 24 20 53 B8 ?? 00 00 00 E8|J49 8D 88 ?? ?? 00 00 E8|F",   // Query
        };
        constexpr size_t Count = sizeof text / sizeof text[0];
        const char* rules[Count];
        for(size_t i = 0; i < Count; ++i) rules[i] = text[i].c_str();
        const char* names[] = {"MapClearKey", "the map's FindIndex", "MapAddKey", "AddRow", "MapFind", "MakeAccessor",
                               "the accessor copy's vtable", "ApplyResist", "StatusResist", "SpecialResist", "Query"};
        addr::Result r[Count];
        addr::run_rules(rules, Count, r);
        for(size_t i = 0; i + 1 < Count; ++i)   // all but Query are required
            if(!r[i]) { why = Why(names[i], r[i]); return false; }
        s.mapClearKey = r[0].address; s.findIndex = r[1].address; s.mapAddKey = r[2].address; s.addRow = r[3].address;
        s.mapFind = r[4].address; s.makeAccessor = r[5].address; s.accessorVtable = r[6].address;
        s.applyResist = r[7].address; s.statusResist = r[8].address; s.specialResist = r[9].address;

        // Mgr: the party manager is a field of the game manager: mov rcx, [G]; xor eax, eax; test rcx, rcx; je; mov rax, [rcx+F]; ret
        if(!addr::pattern_at(s.mgr, "48 8B 0D ?? ?? ?? ?? 33 C0 48 85 C9 74 ?? 48 8B") || !addr::pattern_at(s.mgr + 0x0E, "48 8B 81 ?? ?? 00 00 C3")) {
            why = "Mgr at " + Hex(s.mgr) + ": not the getter expected"; return false;
        }

        // Block(mgr, playerType): movzx ebx, dl; mov rdi, rcx; cmp bl, 15; jae; call <variant>; cmp al, 4; jae;
        // movzx eax, al; lea rcx, [rax+rbx*4]; imul rax, rcx, BlockSize; add rax, BlockStart; add rax, rdi
        if(!addr::pattern_at(s.block, "48 89 5C 24 08 57 B8 20 00 00 00 E8")
           || !addr::pattern_at(s.block + 0x10, "48 2B E0 0F B6 DA 48 8B F9 80 FB ?? 73 ?? E8")
           || !addr::pattern_at(s.block + 0x23, "3C 04 73 ?? 0F B6 C0 48 8D 0C 98 48 69 C1")
           || !addr::pattern_at(s.block + 0x35, "48 05") || !addr::pattern_at(s.block + 0x3B, "48 03 C7")) {
            why = "Block at " + Hex(s.block) + ": not the block address computation expected"; return false;
        }
        uint8_t partyTypes = 0;
        Read(s.block + 0x1B, &partyTypes, 1);
        s.variants = 4;
        s.blockSize = U32(s.block + 0x31);
        s.blockStart = U32(s.block + 0x37);
        if(partyTypes < 7 || s.blockSize < 0x2100 || s.blockSize > 0x10000 || s.blockStart > 0x1000) {
            why = "Block: party types, block size or start out of range"; return false;
        }

        // The map functions: each looks the key up with the same FindIndex and tests the index for -1.
        if(!addr::pattern_at(s.mapAddKey, "48 89 54 24 10 53 B8 20 00 00 00 E8")
           || !addr::pattern_at(s.mapAddKey + 0x10, "48 2B E0 4C 8B C2 48 8B D9 48 8D 54 24 ?? E8")
           || Rel32(s.mapAddKey + 0x1E, 1, 5) != s.findIndex || !addr::pattern_at(s.mapAddKey + 0x23, "83 38 FF 75")) {
            why = "MapAddKey at " + Hex(s.mapAddKey) + ": not find-or-add"; return false;
        }
        // MapFind returns &pair.Value (pairs of 0x20 bytes, the TArray at +8) or null
        if(!addr::pattern_at(s.mapFind, "40 53 B8 20 00 00 00 E8")
           || !addr::pattern_at(s.mapFind + 0x0C, "48 2B E0 4C 8B C2 48 8B D9 48 8D 54 24 ?? E8")
           || Rel32(s.mapFind + 0x1A, 1, 5) != s.findIndex || !addr::pattern_at(s.mapFind + 0x1F, "83 38 FF 74")
           || !addr::pattern_at(s.mapFind + 0x3D, "48 C1 E0 05 48 03 03 48 83 C0 08")) {
            why = "MapFind at " + Hex(s.mapFind) + ": not the lookup expected"; return false;
        }
        if(!addr::pattern_at(s.mapClearKey + 0x10, "B8 20 00 00 00 E8")
           || !addr::pattern_at(s.mapClearKey + 0x1A, "48 2B E0 4C 8B C2 48 8B D9 48 8D 54 24 ?? E8")
           || Rel32(s.mapClearKey + 0x28, 1, 5) != s.findIndex || !addr::pattern_at(s.mapClearKey + 0x2D, "83 38 FF 74")) {
            why = "MapClearKey at " + Hex(s.mapClearKey) + ": not the remover expected"; return false;
        }

        // MakeAccessor(out, id): keeps out in rbx, installs the vtable the AddRow copy carries, returns out.
        {
            uintptr_t at = 0;
            int installs = 0;
            for(uintptr_t i = 0x0C; i < 0x40; ++i)
                if(addr::pattern_at(s.makeAccessor + i, "48 8D 05") && Rel32(s.makeAccessor + i, 3, 7) == s.accessorVtable) ++installs;
            if(installs != 1 || FindIn(s.makeAccessor + 0x0C, 0x14, "48 8B D9", at) != 1
               || FindIn(s.makeAccessor + 0x20, 0x60, "48 8B C3 48 83 C4 20 5B C3", at) != 1) {
                why = "MakeAccessor at " + Hex(s.makeAccessor) + ": does not build the accessor AddRow copies"; return false;
            }
        }
        // AddRow(map, key, copy, byte): full frame, the byte stored first
        if(!addr::pattern_at(s.addRow + 0x10, "55 41 56 41 57 48 8D 6C 24 ?? B8 ?? ?? 00 00 E8")
           || !addr::pattern_at(s.addRow + 0x24, "48 2B E0")) {
            why = "AddRow at " + Hex(s.addRow) + ": not the prologue expected"; return false;
        }

        // Update(block, request): reads request+0xbd at its start; RequestDtor: the request's destructor.
        {
            uintptr_t at = 0;
            if(!addr::pattern_at(s.update, "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57")
               || FindIn(s.update, 0x100, "8A 82&C7 BD 00 00 00", at) < 1) {
                why = "Update at " + Hex(s.update) + ": does not read the request's +0xbd flags"; return false;
            }
        }
        if(!addr::pattern_at(s.requestDtor, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57")
           || !addr::pattern_at(s.requestDtor + 0x10, "B8 20 00 00 00 E8")
           || !addr::pattern_at(s.requestDtor + 0x1A, "48 2B E0 33 ED 48 8B D9 39 69 08")) {
            why = "RequestDtor at " + Hex(s.requestDtor) + ": not the destructor expected"; return false;
        }

        // SkillMap: every MapClearKey call in Update is `lea r, [rsi+SkillMap]; mov rcx, r; call`.
        {
            const uintptr_t end = FunctionEnd(s.update);
            if(!end || end <= s.update) { why = "Update: no .pdata extent"; return false; }
            for(uintptr_t at = s.update; at + 5 <= end; ++at) {
                if(!addr::pattern_at(at, "E8") || Rel32(at, 1, 5) != s.mapClearKey) continue;
                if(!addr::pattern_at(at - 10, "48&FB 8D 86&C7 ?? ?? 00 00 48&FE 8B C8&F8")) { why = "Update: a MapClearKey call without the map's lea"; return false; }
                const uint32_t off = U32(at - 7);
                if(s.skillMapSites++ && off != s.skillMap) { why = "Update: MapClearKey calls disagree on the skill map offset"; return false; }
                s.skillMap = off;
            }
            if(s.skillMapSites < 2 || s.skillMap + 0x50 > s.blockSize) { why = "Update: skill map offset not shown"; return false; }
        }

        // ApplyResist(block, accessor): lea r14, [rbx+StatusAt]; loop of 16: call StatusResist; then
        // add rbx, SpecialAt (or a lea); loop of 3: call SpecialResist. StatusAt is the rule's anchor (0x20b0);
        // SpecialAt is read from the add or lea just before the second call.
        {
            uintptr_t lea = 0, bound = 0;
            if(FindIn(s.applyResist, 0x180, "48&F8 8D 80&C0 B0 20 00 00", lea) != 1) {
                why = "ApplyResist at " + Hex(s.applyResist) + ": the status list is not addressed once"; return false;
            }
            s.statusResistAt = U32(lea + 3);
            const uintptr_t statusCall = NextCall(lea, 0x20);
            const uintptr_t specialCall = statusCall ? NextCall(statusCall + 5, 0x60) : 0;
            if(!statusCall || Rel32(statusCall, 1, 5) != s.statusResist || !specialCall || Rel32(specialCall, 1, 5) != s.specialResist) {
                why = "ApplyResist: the getters are not the calls after the status list"; return false;
            }
            uintptr_t add = 0, addLea = 0;
            const int adds = FindIn(statusCall + 5, specialCall - statusCall - 5, "48&F8 81 C0&F8 ?? ?? 00 00", add);
            const int leas = FindIn(statusCall + 5, specialCall - statusCall - 5, "48&F8 8D 80&C0 ?? ?? 00 00", addLea);
            if(adds + leas != 1) { why = "ApplyResist: the special list is not addressed once"; return false; }
            s.specialResistAt = U32((adds ? add : addLea) + 3);
            if(FindIn(statusCall + 5, 0x30, "83 ?? 10 7C", bound) < 1 || FindIn(specialCall + 5, 0x30, "83 ?? 03 7C", bound) < 1) {
                why = "ApplyResist: loop bounds are not 16 and 3"; return false;
            }
            if(s.specialResistAt < s.statusResistAt + 16 || s.specialResistAt + 3 > s.blockSize) {
                why = "ApplyResist: resist lists not laid out as expected"; return false;
            }
        }
        ResistShape statusShape = ResistShape::Unknown, specialShape = ResistShape::Unknown;
        if(!CheckResist("StatusResist", s.statusResist, 0xa8, 16, statusShape, s.statusCount, why)) return false;
        if(!CheckResist("SpecialResist", s.specialResist, 0xb8, 3, specialShape, s.specialCount, why)) return false;
        if(statusShape != specialShape) { why = "the two resist getters differ in shape"; return false; }
        s.resistShape = statusShape;

        // Query (optional): mov [rsp+20h], r9b; push rbx; ...; mov dl, r8b; call Block; ...; lea rcx, [r8+SkillMap]
        if(!r[10]) s.queryWhy = Why(names[10], r[10]);
        else {
            const uintptr_t q = r[10].address;
            uintptr_t call = 0, lea = 0;
            if(FindIn(q, 0x30, "41 8A D0 E8", call) != 1 || Rel32(call + 3, 1, 5) != s.block) s.queryWhy = "Query at " + Hex(q) + ": no Block(mgr, playerType) call";
            else if(FindIn(q, 0x80, "49 8D 88 ?? ?? 00 00 E8", lea) != 1 || U32(lea + 3) != s.skillMap) s.queryWhy = "Query at " + Hex(q) + ": does not read the skill map";
            else s.query = q;
        }
        return true;
    }

    inline const char* ShapeName(ResistShape shape)
    {
        return shape == ResistShape::JumpTable ? "jmp [table+i*8]" : shape == ResistShape::LoadJump ? "mov rdx, [table+i*8]; jmp rdx" : "unknown";
    }

    inline std::string Describe(const Sites& s)
    {
        const auto r = [](uintptr_t a) { return addr::rva_of(a); };
        char b[640];
        std::snprintf(b, sizeof b,
                      "Mgr %#x Block %#x MapAddKey %#x MapFind %#x MapClearKey %#x MakeAccessor %#x AddRow %#x StatusResist %#x "
                      "SpecialResist %#x Update %#x RequestDtor %#x Query %#x\n"
                      "  block +%#x + n*%#x (%u variants), skill map +%#x (%d sites), resists +%#x x%u / +%#x x%u, getters %s; "
                      "FindIndex %#x ApplyResist %#x accessor vtable %#x",
                      r(s.mgr), r(s.block), r(s.mapAddKey), r(s.mapFind), r(s.mapClearKey), r(s.makeAccessor), r(s.addRow),
                      r(s.statusResist), r(s.specialResist), r(s.update), r(s.requestDtor), r(s.query), s.blockStart, s.blockSize,
                      s.variants, s.skillMap, s.skillMapSites, s.statusResistAt, s.statusCount, s.specialResistAt, s.specialCount,
                      ShapeName(s.resistShape), r(s.findIndex), r(s.applyResist), r(s.accessorVtable));
        return b;
    }
}
