#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace ps2sdk::analysis {

enum class SceLibrary {
    Unknown = 0,
    Crt0,
    LibKernel,
    LibGraph,
    LibDma,
    LibSif,
    LibCdvd,
    LibPad,
    LibSpu2,
    LibIpu,
    LibC,
};

struct SceSymbolInfo {
    std::string_view name;
    SceLibrary library;
    std::string_view description;
};

// Compact recognizer for common PlayStation 2 SDK runtime/library symbols.
// Used by static analysis and recompilation reports to tag recognized call targets
// without bundling a multi-megabyte symbol JSON blob inside the Android APK.
class SceSymbolRecognizer {
public:
    static constexpr std::string_view LibraryName(SceLibrary lib) noexcept {
        switch (lib) {
            case SceLibrary::Crt0:      return "crt0";
            case SceLibrary::LibKernel: return "libkernl";
            case SceLibrary::LibGraph:  return "libgraph";
            case SceLibrary::LibDma:    return "libdma";
            case SceLibrary::LibSif:    return "libsif";
            case SceLibrary::LibCdvd:   return "libcdvd";
            case SceLibrary::LibPad:    return "libpad";
            case SceLibrary::LibSpu2:   return "libspu2";
            case SceLibrary::LibIpu:    return "libipu";
            case SceLibrary::LibC:      return "libc";
            case SceLibrary::Unknown:   return "unknown";
        }
        return "unknown";
    }

    static constexpr std::array<SceSymbolInfo, 44> kKnownSymbols = {{
        // crt0
        {"_start",              SceLibrary::Crt0,      "PS2 ELF entry point & BSS/stack setup"},
        {"_InitSys",            SceLibrary::Crt0,      "EE system/heap bootstrap"},
        {"_root",               SceLibrary::Crt0,      "Thread exit root trampoline"},
        {"_exit",               SceLibrary::Crt0,      "C runtime exit stub"},
        // libkernl
        {"FlushCache",          SceLibrary::LibKernel, "EE I/D cache flush syscall"},
        {"SetGsCrt",            SceLibrary::LibKernel, "Configure GS CRT video mode"},
        {"InitMainThread",      SceLibrary::LibKernel, "Initialize main EE thread"},
        {"InitHeap",            SceLibrary::LibKernel, "Initialize EE user heap"},
        {"EndOfHeap",           SceLibrary::LibKernel, "Query end of EE heap"},
        {"CreateThread",        SceLibrary::LibKernel, "Create EE thread"},
        {"StartThread",         SceLibrary::LibKernel, "Start EE thread"},
        {"CreateSema",          SceLibrary::LibKernel, "Create EE semaphore"},
        {"SignalSema",          SceLibrary::LibKernel, "Signal EE semaphore"},
        {"WaitSema",            SceLibrary::LibKernel, "Wait on EE semaphore"},
        {"AddIntcHandler",      SceLibrary::LibKernel, "Register INTC interrupt handler"},
        {"AddDmacHandler",      SceLibrary::LibKernel, "Register DMAC interrupt handler"},
        {"EnableIntc",          SceLibrary::LibKernel, "Enable INTC interrupt line"},
        {"EnableDmac",          SceLibrary::LibKernel, "Enable DMAC channel interrupt"},
        {"GetMemorySize",       SceLibrary::LibKernel, "Query installed EE RAM size"},
        // libgraph
        {"sceGsResetGraph",     SceLibrary::LibGraph,  "Reset GS & video output mode"},
        {"sceGsResetPath",      SceLibrary::LibGraph,  "Reset VIF1/VU1/GIF paths"},
        {"sceGsGetGParam",      SceLibrary::LibGraph,  "Get GS global parameter block"},
        {"sceGsSetDefDispEnv",  SceLibrary::LibGraph,  "Build display environment"},
        {"sceGsPutDispEnv",     SceLibrary::LibGraph,  "Commit display environment to GS"},
        {"sceGsSetDefDrawEnv",  SceLibrary::LibGraph,  "Build draw environment"},
        {"sceGsPutDrawEnv",     SceLibrary::LibGraph,  "Commit draw environment to GS"},
        {"sceGsSetDefDBuff",    SceLibrary::LibGraph,  "Initialize double-buffer draw/disp"},
        {"sceGsSwapDBuff",      SceLibrary::LibGraph,  "Swap double-buffered framebuffers"},
        {"sceGsSyncV",          SceLibrary::LibGraph,  "Wait for vertical sync"},
        {"sceGsSyncPath",       SceLibrary::LibGraph,  "Wait for GIF/VIF1/VU1 path idle"},
        {"sceGsSetDefLoadImage",SceLibrary::LibGraph,  "Prepare host->GS VRAM transfer"},
        {"sceGsExecLoadImage",  SceLibrary::LibGraph,  "Execute host->GS VRAM transfer"},
        {"sceGsGetIMR",         SceLibrary::LibGraph,  "Read GS interrupt mask register"},
        {"sceGsPutIMR",         SceLibrary::LibGraph,  "Write GS interrupt mask register"},
        // libdma
        {"sceDmaReset",         SceLibrary::LibDma,    "Reset EE DMAC controller"},
        {"sceDmaGetChan",       SceLibrary::LibDma,    "Get DMAC channel descriptor"},
        {"sceDmaSend",          SceLibrary::LibDma,    "Start DMAC chain transfer"},
        {"sceDmaSendN",         SceLibrary::LibDma,    "Start DMAC normal transfer"},
        // libsif
        {"sceSifInitRpc",       SceLibrary::LibSif,    "Initialize SIF RPC client"},
        {"sceSifInitCmd",       SceLibrary::LibSif,    "Initialize SIF command system"},
        {"sceSifSetDma",        SceLibrary::LibSif,    "Queue SIF DMA transfer"},
        {"sceSifDmaStat",       SceLibrary::LibSif,    "Query SIF DMA transfer status"},
        {"sceSifSetReg",        SceLibrary::LibSif,    "Write SIF register"},
        {"sceSifGetReg",        SceLibrary::LibSif,    "Read SIF register"},
    }};

    static constexpr const SceSymbolInfo* Lookup(std::string_view name) noexcept {
        for (const auto& entry : kKnownSymbols) {
            if (entry.name == name) return &entry;
        }
        return nullptr;
    }

    static constexpr SceLibrary ClassifyPrefix(std::string_view name) noexcept {
        if (const auto* exact = Lookup(name)) return exact->library;
        if (name.starts_with("sceGs") || name.starts_with("isceGs")) return SceLibrary::LibGraph;
        if (name.starts_with("sceDma")) return SceLibrary::LibDma;
        if (name.starts_with("sceSif") || name.starts_with("isceSif")) return SceLibrary::LibSif;
        if (name.starts_with("sceCd")) return SceLibrary::LibCdvd;
        if (name.starts_with("scePad")) return SceLibrary::LibPad;
        if (name.starts_with("sceSpu2") || name.starts_with("sceSd")) return SceLibrary::LibSpu2;
        if (name.starts_with("sceIpu")) return SceLibrary::LibIpu;
        return SceLibrary::Unknown;
    }

    static constexpr bool IsKnownSceSymbol(std::string_view name) noexcept {
        return ClassifyPrefix(name) != SceLibrary::Unknown;
    }
};

}  // namespace ps2sdk::analysis
