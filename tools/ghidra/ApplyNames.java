// ApplyNames CSV : names functions and data from ig2source's names.csv
// (columns: original label, new name, kind, ...).
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.symbol.SourceType;
import java.io.*;
import java.util.regex.*;

public class ApplyNames extends GhidraScript {
    @Override
    public void run() throws Exception {
        BufferedReader r = new BufferedReader(new FileReader(getScriptArgs()[0]));
        Pattern p = Pattern.compile("^[A-Za-z]+_0*([0-9a-fA-F]+)$");
        String line;
        int n = 0;
        while ((line = r.readLine()) != null) {
            String[] c = line.split(",", 4);
            if (c.length < 3) continue;
            Matcher m = p.matcher(c[0]);
            if (!m.matches() || !c[1].matches("[A-Za-z_][A-Za-z0-9_]*")) continue;
            Address a = toAddr(Long.parseLong(m.group(1), 16));
            try {
                Function f = getFunctionAt(a);
                if (f != null) f.setName(c[1], SourceType.USER_DEFINED);
                else createLabel(a, c[1], true, SourceType.USER_DEFINED);
                n++;
            } catch (Exception e) {
            }
        }
        println("named " + n);
    }
}
