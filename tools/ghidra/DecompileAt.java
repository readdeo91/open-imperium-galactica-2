// DecompileAt ADDR... : decompiles the function at each address (creating it when
// Ghidra has none there) and prints the C to the output file named by the
// environment variable DECOMP_OUT. DECOMP_TIMEOUT (seconds, default 120) and
// DECOMP_PAYLOAD_MB (default Ghidra's) raise the limits for very large functions.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import java.io.*;

public class DecompileAt extends GhidraScript {
    @Override
    public void run() throws Exception {
        String out = System.getenv("DECOMP_OUT");
        PrintWriter w = new PrintWriter(new FileWriter(out, true));
        DecompInterface d = new DecompInterface();
        String to = System.getenv("DECOMP_TIMEOUT");
        int timeout = to != null ? Integer.parseInt(to) : 120;
        String mb = System.getenv("DECOMP_PAYLOAD_MB");
        if (mb != null) {
            DecompileOptions o = new DecompileOptions();
            o.setMaxPayloadMBytes(Integer.parseInt(mb));
            d.setOptions(o);
        }
        d.openProgram(currentProgram);
        for (String a : getScriptArgs()) {
            Address addr = toAddr(Long.parseLong(a.replace("0x", ""), 16));
            Function f = getFunctionAt(addr);
            if (f == null) {
                new DisassembleCommand(addr, null, true).applyTo(currentProgram, monitor);
                new CreateFunctionCmd(addr).applyTo(currentProgram, monitor);
                f = getFunctionAt(addr);
            }
            if (f == null) {
                w.println("// " + a + ": no function");
                continue;
            }
            DecompileResults r = d.decompileFunction(f, timeout, monitor);
            w.println("// ---- " + a + " " + f.getName());
            w.println(r.decompileCompleted() ? r.getDecompiledFunction().getC() : "// failed: " + r.getErrorMessage());
        }
        w.close();
    }
}
