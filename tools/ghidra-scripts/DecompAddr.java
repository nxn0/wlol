// Decompile functions at the given addresses, plus unnamed (FUN_) callees
// down to a fixed depth. Args: <outdir> <depth> <addr> [addr...]
//@category Analysis

import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;

import java.io.File;
import java.io.PrintWriter;
import java.util.HashSet;
import java.util.Set;

public class DecompAddr extends GhidraScript {
    private DecompInterface decomp;
    private File outDir;
    private final Set<Address> done = new HashSet<>();

    @Override
    protected void run() throws Exception {
        String[] a = getScriptArgs();
        outDir = new File(a[0]);
        outDir.mkdirs();
        int depth = Integer.parseInt(a[1]);
        decomp = new DecompInterface();
        decomp.openProgram(currentProgram);
        for (int i = 2; i < a.length; i++) {
            Function f = getFunctionAt(toAddr(a[i]));
            if (f == null) {
                println("no function at " + a[i]);
                continue;
            }
            dump(f, depth);
        }
        decomp.dispose();
    }

    private void dump(Function f, int depth) throws Exception {
        if (!done.add(f.getEntryPoint()) || monitor.isCancelled()) {
            return;
        }
        DecompileResults r = decomp.decompileFunction(f, 180, monitor);
        String c = (r != null && r.decompileCompleted())
                ? r.getDecompiledFunction().getC() : "/* decompile failed */\n";
        try (PrintWriter w = new PrintWriter(new File(outDir, f.getName() + ".c"))) {
            w.print(c);
        }
        if (depth <= 0) {
            return;
        }
        for (Function callee : f.getCalledFunctions(monitor)) {
            if (callee.getName().startsWith("FUN_")) {
                dump(callee, depth - 1);
            }
        }
    }
}
