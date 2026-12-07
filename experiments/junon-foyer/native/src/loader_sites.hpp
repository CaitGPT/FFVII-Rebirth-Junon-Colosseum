// The async package loader and the game-thread test, found at start-up on any build of the game: no address is
// written here. Plain C++ over the address map library (third_party/rebirth_addr, built in the namespace given by
// REBIRTH_ADDR_NAMESPACE), so the offline test runs the same code on exe files. Reads the exe image only.
//
//   * FlushAsyncLoading and the TLS slot the async loader sets only on the game thread: the map's
//     ue.FlushAsyncLoading and ue.AsyncLoaderThreadTls; FlushAsyncLoading must read the slot (mov ecx, [rip+slot]).
//   * IsLoadingPackages: true while packages are queued or in flight (two lock cmpxchg reads of the loader's
//     counters at +0x208 and +0x20c).
//   * The loader's vtable: the one .rdata slot that holds IsLoadingPackages is slot 17 (+0x88) of it.
//   * GPackageLoader: the global that IsAsyncLoading() reads before it jumps through slot 17
//     (mov rcx, [rip+G]; mov rax, [rcx]; add rsp, 28h; jmp [rax+88h]).
// Patterns are at most 16 bytes. Shared by Simulator Upgrade's stages helper and Junon Colosseum's helper.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "rebirth_addr.h"

namespace loader_sites
{
    namespace addr = REBIRTH_ADDR_NAMESPACE;

    struct Sites
    {
        uintptr_t flushLoading = 0, threadSlot = 0;          // addresses in the running (or mapped) image
        uintptr_t isLoadingPackages = 0, vtable = 0, global = 0;
    };
    constexpr int IsLoadingSlot = 17;
    constexpr const char* IsLoadingHead = "33 D2 33 C0 F0 0F B1 91 08 02 00 00 75 0C 33 C0";
    constexpr const char* IsLoadingTail = "F0 0F B1 91 0C 02 00 00 74 02 B2 01 8A C2 C3";

    inline std::string Why(const char* what, const addr::Result& r)
    {
        return std::string(what) + ": " + addr::status_name(r.status) + " (" + (r.detail ? r.detail : "") + ")";
    }
    inline bool ReadQword(uintptr_t at, uint64_t& out)
    {
        if(!addr::rva_of(at) || !addr::rva_of(at + 7)) return false;
        std::memcpy(&out, reinterpret_cast<const void*>(at), 8);
        return true;
    }

    // The game-thread test alone (FlushAsyncLoading and its TLS slot).
    inline bool FindThreadSlot(Sites& s, std::string& why)
    {
        const auto flush = addr::resolve("ue.FlushAsyncLoading");
        if(!flush) { why = Why("ue.FlushAsyncLoading", flush); return false; }
        const auto slot = addr::resolve("ue.AsyncLoaderThreadTls");
        if(!slot) { why = Why("ue.AsyncLoaderThreadTls", slot); return false; }
        bool reads = false;
        for(uintptr_t at = flush.address; at < flush.address + 0x200 && !reads; ++at) {
            int32_t d = 0;
            if(!addr::pattern_at(at, "8B 0D")) continue;
            std::memcpy(&d, reinterpret_cast<const void*>(at + 2), 4);
            reads = at + 6 + d == slot.address;
        }
        if(!reads) { why = "FlushAsyncLoading does not read the loader's thread slot"; return false; }
        s.flushLoading = flush.address;
        s.threadSlot = slot.address;
        return true;
    }

    // The package loader (IsLoadingPackages, its vtable, GPackageLoader).
    inline bool FindLoader(Sites& s, std::string& why)
    {
        const std::string head = IsLoadingHead;
        const std::string rules[] = {
            "P" + head + "|Tt",                                                   // IsLoadingPackages
            "P" + head + "|Q|-88|Tr",                                             // the vtable it is slot 17 of
            "P48 8B 01 48 83 C4 28 48 FF A0 88 00 00 00|-7|?48 8B 0D|@3|Td",      // GPackageLoader
        };
        const char* texts[] = {rules[0].c_str(), rules[1].c_str(), rules[2].c_str()};
        addr::Result r[3];
        addr::run_rules(texts, 3, r);
        if(!r[0]) { why = Why("IsLoadingPackages", r[0]); return false; }
        if(!r[1]) { why = Why("the package loader's vtable", r[1]); return false; }
        if(!r[2]) { why = Why("GPackageLoader", r[2]); return false; }
        if(!addr::pattern_at(r[0].address + 0x10, IsLoadingTail)) { why = "IsLoadingPackages: not the code expected"; return false; }
        uint64_t slot = 0;
        if(!ReadQword(r[1].address + IsLoadingSlot * 8, slot) || uintptr_t(slot) != r[0].address) {
            why = "the vtable's slot 17 is not IsLoadingPackages"; return false;
        }
        s.isLoadingPackages = r[0].address;
        s.vtable = r[1].address;
        s.global = r[2].address;
        return true;
    }

    inline bool Find(Sites& s, std::string& why)
    {
        s = Sites{};
        return FindThreadSlot(s, why) && FindLoader(s, why);
    }

    inline std::string Describe(const Sites& s)
    {
        char b[256];
        std::snprintf(b, sizeof b, "FlushAsyncLoading %#x, thread slot %#x, IsLoadingPackages %#x, vtable %#x, GPackageLoader %#x",
                      addr::rva_of(s.flushLoading), addr::rva_of(s.threadSlot), addr::rva_of(s.isLoadingPackages),
                      addr::rva_of(s.vtable), addr::rva_of(s.global));
        return b;
    }
}
