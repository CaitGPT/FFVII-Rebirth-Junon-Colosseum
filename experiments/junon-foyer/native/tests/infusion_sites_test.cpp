// The helper's infusion site search (src/infusion_sites.hpp) on exe files, offline:
// infusion_sites_test.exe <ff7rebirth_.exe> [more exes]. Each exe is mapped as the loader would map it (tests/image.h);
// nothing runs in a game. On the two builds the 1.2.3 helper carried a table for (Steam January 2025, Epic 1.005)
// the answer must equal that table (Query too where the table has one); on any other build every required site must
// be found, and is printed. The party block layout read from code must be the one the helper assumes on every build.
// Exit code: number of failures.
#include <windows.h>

#include <cstdio>
#include <string>

#include "../src/infusion_sites.hpp"
#include "image.h"

namespace
{
    namespace addr = REBIRTH_ADDR_NAMESPACE;

    // The 1.2.3 helper's tables (InfusionSkills::SteamSites and EpicSites, VA - 0x140000000), keyed by the PE link
    // stamp, in its Sites order: Mgr Block MapAddKey MapFind MapClearKey MakeAccessor AddRow StatusResist
    // SpecialResist Update RequestDtor Query (0: none in the table).
    struct Oracle { uint32_t stamp; const char* name; uint32_t rva[12]; };
    constexpr Oracle Oracles[] = {
        {0x678914BD, "steam-2025-01", {0xa690c0, 0xac3c7c, 0x13e6660, 0x12eee58, 0x1870070, 0xbe30ac, 0x15c9544, 0x140477c,
                                       0x14047bc, 0xf3e2e4, 0xbe7368, 0x10092a8}},
        {0x6A176A26, "epic-1.005", {0x92deec, 0xf72e34, 0x1278f64, 0xc2c694, 0x181b654, 0x7ff32c, 0x95be04, 0x9618ac,
                                    0x9618f4, 0xc2a79c, 0xdab118, 0}},
    };
    constexpr const char* Names[12] = {"Mgr", "Block", "MapAddKey", "MapFind", "MapClearKey", "MakeAccessor", "AddRow",
                                       "StatusResist", "SpecialResist", "Update", "RequestDtor", "Query"};
    // The layout InfusionSkills assumes (BlockStart, BlockSize, SkillMap, StatusResist, SpecialResist, Variants).
    constexpr uint32_t BlockStart = 0x88, BlockSize = 0x22e8, SkillMap = 0x2040, StatusResist = 0x20b0, SpecialResist = 0x20c0;

    uint32_t Stamp(const uint8_t* base)
    {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        return reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew)->FileHeader.TimeDateStamp;
    }
}

int main(int argc, char** argv)
{
    background_priority();
    int failures = 0;
    for(int i = 1; i < argc; ++i) {
        const std::wstring path(argv[i], argv[i] + std::strlen(argv[i]));
        Image img;
        if(!map_exe(path.c_str(), img)) { std::printf("FAIL %s: cannot map\n", argv[i]); ++failures; continue; }
        addr::bind_module(reinterpret_cast<uintptr_t>(img.base));
        infusion_sites::Sites s;
        std::string why;
        const bool ok = infusion_sites::Find(s, why);
        const uint32_t stamp = Stamp(img.base);
        const Oracle* o = nullptr;
        for(const auto& c : Oracles) if(c.stamp == stamp) o = &c;
        std::printf("%s (stamp %08X%s%s)\n", argv[i], stamp, o ? ", " : "", o ? o->name : "");
        if(!ok) { std::printf("  FAIL: %s\n", why.c_str()); ++failures; continue; }
        std::printf("  %s\n", infusion_sites::Describe(s).c_str());
        if(!s.query) std::printf("  Query not found (optional): %s\n", s.queryWhy.c_str());
        const bool layout = s.blockStart == BlockStart && s.blockSize == BlockSize && s.variants == 4 && s.skillMap == SkillMap
            && s.statusResistAt == StatusResist && s.specialResistAt == SpecialResist && s.statusCount == 16 && s.specialCount == 3;
        if(!layout) { std::printf("  FAIL: the party block layout differs from the helper's constants\n"); ++failures; }
        if(o) {
            const uintptr_t got[12] = {s.mgr, s.block, s.mapAddKey, s.mapFind, s.mapClearKey, s.makeAccessor, s.addRow,
                                       s.statusResist, s.specialResist, s.update, s.requestDtor, s.query};
            bool same = true;
            for(int k = 0; k < 12; ++k) {
                if(k == 11 && !o->rva[k]) continue;   // the table has no Query for this build
                if(addr::rva_of(got[k]) != o->rva[k]) {
                    std::printf("  %s %#x, the table %#x\n", Names[k], addr::rva_of(got[k]), o->rva[k]);
                    same = false;
                }
            }
            std::printf("  %s: the 1.2.3 table for %s%s\n", same ? "same as" : "FAIL: differs from", o->name,
                        o->rva[11] ? " (Query included)" : " (the table has no Query)");
            if(!same) ++failures;
        }
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
