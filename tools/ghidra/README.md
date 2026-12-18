# Headless Ghidra for ig2nt.exe

Scripts for decompiling functions that ig2source never decompiled (Ghidra 12 at
`/opt/ghidra`). The project lives in `run/vectors/ghidra/` (large, not in git).

One-time import and analysis (takes several minutes), then the names from ig2source:

    cd run/vectors/ghidra && cp ../../game/ig2nt.exe .
    /opt/ghidra/support/analyzeHeadless $PWD ig2 -import ig2nt.exe -overwrite
    /opt/ghidra/support/analyzeHeadless $PWD ig2 -process ig2nt.exe -noanalysis \
        -scriptPath <repo>/tools/ghidra -postScript ApplyNames.java ~/repositories/ig2source/names/names.csv

Decompile functions by address; the C is appended to the file named by DECOMP_OUT.
A function Ghidra has none at is created first:

    DECOMP_OUT=/path/out.c /opt/ghidra/support/analyzeHeadless $PWD ig2 -process ig2nt.exe \
        -noanalysis -readOnly -scriptPath <repo>/tools/ghidra -postScript DecompileAt.java 0x5bcf10 0x5a4000

The `__ftol()` calls hide their arguments (the x87 stack): read those from the
disassembly (`objdump -d -M intel --start-address=...`).

A very large function times out at the default 120 s (Scenario_LoadFile, 79 KB of
code). Raise the limits: `DECOMP_TIMEOUT=1500 DECOMP_PAYLOAD_MB=400`. The two that
needed it are kept in ig2source's `decomp/headless/`.
