// The helper's code search for the loader and the arena (src/loader_sites.hpp, src/arena_sites.hpp) on exe files,
// offline: sites_test.exe <ff7rebirth_.exe> [more exes]. Each exe is mapped as the loader would map it
// (tests/image.h); nothing runs in a game. On the two builds the 1.2.x helper carried tables for (Steam January 2025,
// Epic 1.005) the answer must equal those tables; on any other build the search must succeed and is printed.
// Exit code: number of failures.
#include <windows.h>

#include <cstdio>
#include <string>

#include "../src/arena_sites.hpp"
#include "../src/loader_sites.hpp"
#include "image.h"

namespace
{
    // The 1.2.3 helper's tables (LoaderTlsBuilds, Loader::Builds, ArenaReady::Builds) as RVAs, keyed by PE stamp.
    struct Oracle
    {
        uint32_t stamp; const char* name;
        uint32_t flush, slot, isLoading, vtable, global;
        uint32_t ready, prepare, weak, field;
    };
    constexpr Oracle Oracles[] = {
        {0x678914BD, "steam-2025-01", 0x872a58, 0x870e42c, 0x872dec, 0x5de95e0, 0x9145d30, 0xeb95b8, 0xf9a484, 0x19b1394, 0x9001588},
        {0x6A176A26, "epic-1.005", 0x795590, 0x8640bbc, 0x7956f8, 0x5d23438, 0x907beb0, 0xbf5253, 0xe5e1c8, 0x834850, 0x8f325f8},
    };
    uint32_t Stamp(const uint8_t* base)
    {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        return reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew)->FileHeader.TimeDateStamp;
    }
}

int main(int argc, char** argv)
{
    background_priority();
    namespace addr = REBIRTH_ADDR_NAMESPACE;
    int failures = 0;
    for(int i = 1; i < argc; ++i) {
        const std::wstring path(argv[i], argv[i] + std::strlen(argv[i]));
        Image img;
        if(!map_exe(path.c_str(), img)) { std::printf("FAIL %s: cannot map\n", argv[i]); ++failures; continue; }
        addr::bind_module(reinterpret_cast<uintptr_t>(img.base));
        const uint32_t stamp = Stamp(img.base);
        const Oracle* o = nullptr;
        for(const auto& c : Oracles) if(c.stamp == stamp) o = &c;
        std::printf("%s (stamp %08X%s%s)\n", argv[i], stamp, o ? ", " : "", o ? o->name : "");
        loader_sites::Sites l;
        arena_sites::Sites a;
        std::string why;
        if(!loader_sites::Find(l, why)) { std::printf("  FAIL loader: %s\n", why.c_str()); ++failures; continue; }
        if(!arena_sites::Find(a, why)) { std::printf("  FAIL arena: %s\n", why.c_str()); ++failures; continue; }
        std::printf("  %s\n  %s\n", loader_sites::Describe(l).c_str(), arena_sites::Describe(a).c_str());
        if(o) {
            const auto r = [](uintptr_t x) { return addr::rva_of(x); };
            const bool same = r(l.flushLoading) == o->flush && r(l.threadSlot) == o->slot && r(l.isLoadingPackages) == o->isLoading
                && r(l.vtable) == o->vtable && r(l.global) == o->global && r(a.readyCheck) == o->ready
                && r(a.prepare) == o->prepare && r(a.weakAssign) == o->weak && r(a.fieldGlobal) == o->field;
            std::printf("  %s: the 1.2.3 tables for %s\n", same ? "same as" : "FAIL: differs from", o->name);
            if(!same) ++failures;
        }
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
