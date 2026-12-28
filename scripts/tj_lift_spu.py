#!/usr/bin/env python3
"""Lift the SPU images in generated/spu_images into generated/spu_lifted/<name>/.

Function bounds come from find_spu_functions.py (--raw for SPURS job blobs,
ELF mode for the two task ELFs); code comes from spu_lifter.py with the
tj_<name> symbol prefix that src/gen/spu_workloads.c links against. Both tools
are the ones in ../ps3recomp/tools (with patches/ps3recomp/tj-build-fixes.patch).
"""
from pathlib import Path
import json
import os
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
TOOLS = (Path(os.environ["PS3RECOMP_TOOLS"]) if os.environ.get("PS3RECOMP_TOOLS")
         else Path(os.environ["PS3RECOMP_DIR"]) / "tools" if os.environ.get("PS3RECOMP_DIR")
         else ROOT.parent / "ps3recomp" / "tools")
IMAGES = ROOT / "generated" / "spu_images"
OUT = ROOT / "generated" / "spu_lifted"
WORK = ROOT / "generated" / "spu_work"


def run(args):
    result = subprocess.run([sys.executable, *map(str, args)], capture_output=True, text=True)
    if result.returncode:
        print(result.stdout[-2000:], result.stderr[-2000:])
        sys.exit(f"failed: {Path(args[0]).name}")
    return result.stdout


def patch_geometry_culling(source):
    """Match the main geometry job's clip X to the renderer before SPU culling."""
    signature = "void tj_geometryjob17spu_func_00004660(spu_context* ctx) {"
    base = "ctx->gpr[22] = spu_ai(ctx->gpr[3], 224);"
    load = "ctx->gpr[8] = spu_ls_read128(ctx, ctx->gpr[22]._u32[0] + 0x0);"
    if source.count(signature) != 1:
        raise ValueError("Expected one geometryjob17 culling function at 0x4660")
    start = source.index(signature)
    job = source[start:source.index("\n}", start)]
    if job.count(base) != 1 or job.count(load) != 1 or job.index(base) > job.index(load):
        raise ValueError("Unexpected geometryjob17 clip X load at 0x4660")
    pos = start + job.index(load) + len(load)
    hook = """
#ifdef _WIN32
        /* Job +0xD4 packs guest viewport width and height. Scale the register
         * only, leaving local store and the 1024x1024 shadow pass intact. */
        {
            extern float tj_horplus_k(void);
            const float k = tj_horplus_k();
            if (k < 0.9999f &&
                spu_ls_read32(ctx, ctx->gpr[3]._u32[0] + 0xD4) == ((1280u << 16) | 720u)) {
                for (int i = 0; i < 4; ++i) ctx->gpr[8]._f32[i] *= k;
            }
        }
#endif"""
    return source[:pos] + hook + source[pos:]


def main():
    registry = (ROOT / "src" / "gen" / "spu_workloads.c").read_text()
    names = {fp.upper(): name for name, fp in
             re.findall(r"#define TJ_(\w+?)_FP\s+0x([0-9A-Fa-f]+)ULL", registry)}
    WORK.mkdir(parents=True, exist_ok=True)
    for image in sorted(IMAGES.glob("spujob_*.bin")):
        raw_name = names[image.stem.split("_")[1].upper()]
        name = "task9A00" if raw_name == "TASK9A00" else raw_name.lower()
        dest = OUT / name
        dest.mkdir(parents=True, exist_ok=True)
        funcs = dest / "functions.json"
        if image.read_bytes()[:4] == b"\x7fELF":
            code = WORK / f"{name}.text.bin"
            log = run([TOOLS / "find_spu_functions.py", image, "--out", funcs, "--code-out", code])
            match = re.search(r"base[^0-9a-fA-Fx]*(0x[0-9A-Fa-f]+)", log)
            lift_in, base = code, (match.group(1) if match else "0")
        else:
            run([TOOLS / "find_spu_functions.py", image, "--raw", "--base", "0", "--out", funcs])
            lift_in, base = image, "0"
        run([TOOLS / "spu_lifter.py", lift_in, "--base", base, "--functions", funcs,
             "--symbol-prefix", f"tj_{name}", "--output", dest])
        # The lifter includes the runtime headers by a path relative to its own
        # tree; CMake puts runtime/spu on the include path instead.
        for source in dest.glob("*.[ch]"):
            text = source.read_text()
            fixed = text.replace('"../../runtime/spu/', '"')
            if name == "geometryjob17" and source.name == "spu_recomp.c":
                fixed = patch_geometry_culling(fixed)
            if fixed != text:
                source.write_text(fixed)
        count = len(json.loads(funcs.read_text()))
        print(f"{name:15s} base={base} functions={count}")


if __name__ == "__main__":
    main()
