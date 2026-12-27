# About the project

## Why This Exists

Tokyo Jungle was a PS3 exclusive. The Western release was **digital-only** — no disc, no physical backup. Both of its developers are gone (Japan Studio dissolved 2021, Crispy's dormant since 2015). The PS3 store is running on fumes. Sony's PS Plus cloud streaming for PS3 titles has been [broken for months](https://www.playstationlifestyle.net/2026/01/18/ps3-game-streaming-busted-ps-plus-premium/). Nobody is coming to save this game.

So we're doing it ourselves.

**Tokyo Jungle Recompiled** is a native PC port built using [ps3recomp](https://github.com/sp00nznet/ps3recomp) — a static recompilation toolchain that translates PS3 PowerPC binaries into native C code, then compiles them as x86-64 executables. No emulation at runtime. No compatibility layers. Just raw, recompiled native code.

## How It Works

```
PS3 ELF binary
    ↓ decrypt & parse
PPU PowerPC assembly
    ↓ disassemble & lift
Generated C source code (thousands of files)
    ↓ compile with MSVC/GCC/Clang
Native x86-64 executable
    + ps3recomp runtime (HLE OS services)
    + Graphics backend (RSX → D3D12)
    + Audio/Input backends
    ↓
Tokyo Jungle on your PC
```

The ps3recomp toolchain handles the heavy lifting of translating PowerPC instructions to equivalent C code. We provide game-specific configuration, function stubs, and fixes on top.

## Project Structure

```
tokyojungle/
├── src/
│   ├── main.cpp                # Entry point, VM init, VFS, SAIL player bridge, HLE registration
│   ├── tj_present.cpp          # Present loop: vblank cadence, flips, FIFO drain, clean exit
│   ├── tj_crt_overrides.cpp    # Game-specific overrides (MLAA skip, SPU task signals, title/save hooks, ...)
│   ├── tj_font_queue.cpp       # Map-label font queue drain hook (injected by post_lift.py)
│   ├── tj_pamf_media.cpp       # PAMF movie playback
│   ├── tj_gcm_interrupt.cpp    # GCM interrupt worker
│   ├── tj_region.h             # US -> EU/AS guest address & TOC-offset tables, language / enter-button config
│   ├── stubs.cpp, recomp_bridge.h, import_resolver.h, hle_imports.h, elf_loader.h
│   └── gen/                    # Tracked HLE NID table, SPU workload registry
├── scripts/
│   ├── analyze.py, post_lift.py   # PPU lifting pipeline and region-aware post-lift hooks
│   ├── tj_extract_spu_images.py, tj_lift_spu.py, fuse_spu_loops.py  # 18 SPU programs
│   ├── tj_region.py            # Python-side region address table (US / EU / AS)
│   ├── extract_iso.py          # Pure-standard-library ISO9660 extractor (this fork)
│   ├── tj_build_all.ps1        # One-click build (folder, PS3_GAME parent, or -Iso; -Bundled for release zip)
│   └── make_release.ps1        # Builds dist/TokyoJungle-Recomp-<version>-Windows-x64.zip
├── patches/ps3recomp/          # 16 ordered patches against pinned ps3recomp (see its README.md)
├── tools/
│   ├── launcher/               # Native launcher (TokyoJungle.exe)
│   └── hle_trace/              # Opt-in HLE trace & RPCS3 differential tools (this fork)
├── tests/                      # Native and Python unit tests (including Asia map and HLE diff suites)
├── input/                      # Your game's EBOOT.ELF and PARAM.SFO (gitignored)
├── gamedata/                   # ISO/game extractions used by tj_build_all.ps1 (gitignored)
├── generated/                  # Recompiled C++ output (gitignored)
└── docs/                       # Hashes, testing notes, HLE diff guide and history
```

## Multi-region support & this fork

Upstream (`sumeriangod/TokyoJungleRecomp`) supports the North American (`NPUA80523`) and European
(`NPEA00275`) PSN releases (`TJ_REGION=US` / `EU`). **This fork (`hiyochi/TokyoJungleAsia`)** adds the Asian
release (`NPHA80203` PSN / `BCAS20233` disc v1.00, `TJ_REGION=AS`), ISO-to-build flow and self-contained
GitHub Actions release bundles, plus standalone audio/GCM fixes and RPCS3 differential tracing tools from
`dysasm/ps3recomp-ce`. See [README.md](../README.md#about-this-fork-tokyojungleasia) (or the Chinese
[README.zh-CN.md](../README.zh-CN.md)) for the feature list, and [HLE_TRACE_DIFF.md](HLE_TRACE_DIFF.md)
for comparing firmware calls against RPCS3.

## A Love Letter

Tokyo Jungle is one of those rare games that could only exist because someone at Sony said "sure, why not" to a pitch about a Pomeranian surviving the apocalypse. It's weird. It's wonderful. It sold over 500,000 copies. It got a perfect score from Famitsu. And in a few years, without intervention, it will exist only in YouTube videos and fond memories.

Games like this don't deserve to vanish just because the hardware they ran on becomes obsolete. If you've ever watched a golden retriever take down a crocodile in the streets of Shibuya, you know exactly why this project exists.

**Let's keep Tokyo Jungle alive.**

---

*Built with [ps3recomp](https://github.com/sp00nznet/ps3recomp) | Star this repo if you want to pet the Pomeranian*
