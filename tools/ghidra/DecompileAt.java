// DecompileAt ADDR... : decompiles the function at each address (creating it when
// Ghidra has none there) and prints the C to the output file named by the
// environment variable DECOMP_OUT.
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
            DecompileResults r = d.decompileFunction(f, 120, monitor);
            w.println("// ---- " + a + " " + f.getName());
            w.println(r.decompileCompleted() ? r.getDecompiledFunction().getC() : "// failed: " + r.getErrorMessage());
        }
        w.close();
    }
}
