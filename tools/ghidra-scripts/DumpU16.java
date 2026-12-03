// Dump little-endian u16 arrays from the program. Args: <addr> <count> [<addr> <count> ...]
//@category Analysis

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;

public class DumpU16 extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] a = getScriptArgs();
        for (int i = 0; i + 1 < a.length; i += 2) {
            Address base = toAddr(a[i]);
            int n = Integer.parseInt(a[i + 1]);
            StringBuilder sb = new StringBuilder("DUMP " + a[i] + ":");
            for (int k = 0; k < n; k++) {
                int v = getShort(base.add(2L * k)) & 0xffff;
                sb.append(String.format(" 0x%04x", v));
            }
            println(sb.toString());
        }
    }
}
