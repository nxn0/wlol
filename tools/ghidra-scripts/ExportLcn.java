// Export function list and decompile LCN-PHY / 4313-related functions from wl.ko.
// Output goes to the directory given as the first script argument.
//@category Analysis

import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

import java.io.File;
import java.io.PrintWriter;

public class ExportLcn extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        File outDir = new File(args.length > 0 ? args[0] : "out");
        File decompDir = new File(outDir, "decomp");
        decompDir.mkdirs();

        DecompInterface decomp = new DecompInterface();
        decomp.openProgram(currentProgram);

        int total = 0, exported = 0;
        try (PrintWriter list = new PrintWriter(new File(outDir, "functions.tsv"))) {
            list.println("name\taddress\tsize");
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
            while (it.hasNext() && !monitor.isCancelled()) {
                Function f = it.next();
                total++;
                list.printf("%s\t%s\t%d%n", f.getName(), f.getEntryPoint(), f.getBody().getNumAddresses());

                String n = f.getName().toLowerCase();
                boolean wanted = n.contains("lcnphy") || n.contains("4313")
                        || n.contains("lcn_") || n.contains("_lcn")
                        || n.startsWith("wlc_phy_txpower") || n.startsWith("wlc_phy_txpwr");
                if (!wanted) {
                    continue;
                }
                DecompileResults res = decomp.decompileFunction(f, 120, monitor);
                String c = (res != null && res.decompileCompleted())
                        ? res.getDecompiledFunction().getC()
                        : "/* decompile failed: " + (res == null ? "null" : res.getErrorMessage()) + " */\n";
                try (PrintWriter w = new PrintWriter(new File(decompDir, f.getName() + ".c"))) {
                    w.print(c);
                }
                exported++;
            }
        }
        decomp.dispose();
        println("functions=" + total + " decompiled=" + exported);
    }
}
