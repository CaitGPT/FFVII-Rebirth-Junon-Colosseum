// The colosseum arena's game code, found at start-up on any build of the game: no address is written here. Plain
// C++ over the address map library (namespace REBIRTH_ADDR_NAMESPACE), so the offline test runs the same code on exe
// files. Reads the exe image only.
//
// The territory actor's Prepare reads its level (+0xe0b0) and, while its round state (+0xe0ac) is set, links the
// partner actor into its weak pointer at +0xe0b8 through the game's weak-pointer setter; elsewhere a separate compare
// of +0xe0ac with -1 opens Ready. The helper calls the setter itself and reads the field manager (the map's
// game.Manager); Prepare and the Ready compare are checked so that the fields mean what the helper assumes.
//   * Prepare: the function that reads [rcx+0xe0b0] into r8 right after its stack probe.
//   * the setter: the call right after Prepare's `lea rcx, [r+0xe0b8]`.
//   * the Ready compare: `cmp dword [rcx+0xe0ac], -1` not followed by a jump on equal (Prepare's is).
// Patterns are at most 16 bytes.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include "rebirth_addr.h"

namespace arena_sites
{
    namespace addr = REBIRTH_ADDR_NAMESPACE;

    struct Sites { uintptr_t prepare = 0, weakAssign = 0, readyCheck = 0, prepareCompare = 0, fieldGlobal = 0; };

    inline bool Find(Sites& s, std::string& why)
    {
        s = Sites{};
        const char* rules[] = {
            "P48 2B E0 4C 8B 81 B0 E0 00 00|F",                                              // Prepare
            "P48 2B E0 4C 8B 81 B0 E0 00 00|F|J48 8D 88&F8 B8 E0 00 00|+7|IE8|@1",           // the setter
            "P83 B9 AC E0 00 00 FF|!83 B9 AC E0 00 00 FF 74|!83 B9 AC E0 00 00 FF 0F 84",    // the Ready compare
            "P48 2B E0 4C 8B 81 B0 E0 00 00|F|J83 B9 AC E0 00 00 FF",                        // Prepare's own compare
        };
        const char* names[] = {"Prepare", "the weak-pointer setter", "the Ready compare", "Prepare's compare"};
        addr::Result r[4];
        addr::run_rules(rules, 4, r);
        for(int i = 0; i < 4; ++i)
            if(!r[i]) { why = std::string(names[i]) + ": " + addr::status_name(r[i].status) + " (" + (r[i].detail ? r[i].detail : "") + ")"; return false; }
        const auto field = addr::resolve("game.Manager");
        if(!field) { why = std::string("game.Manager: ") + addr::status_name(field.status) + " (" + field.detail + ")"; return false; }
        if(r[2].address == r[3].address) { why = "the Ready compare is Prepare's"; return false; }
        // Prepare: stack probe, then mov r8, [rcx+0xe0b0]
        if(!addr::pattern_at(r[0].address, "48 89 5C 24 ?? 57 B8 ?? 00 00 00 E8")) { why = "Prepare: not the prologue expected"; return false; }
        s.prepare = r[0].address;
        s.weakAssign = r[1].address;
        s.readyCheck = r[2].address;
        s.prepareCompare = r[3].address;
        s.fieldGlobal = field.address;
        return true;
    }

    inline std::string Describe(const Sites& s)
    {
        char b[200];
        std::snprintf(b, sizeof b, "Prepare %#x, weak-pointer setter %#x, Ready compare %#x, field manager %#x",
                      addr::rva_of(s.prepare), addr::rva_of(s.weakAssign), addr::rva_of(s.readyCheck), addr::rva_of(s.fieldGlobal));
        return b;
    }
}
