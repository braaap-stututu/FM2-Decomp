// Prints a function's instructions with their p-code (headless: ghidra.sh run ListingFm2.java <out> <addr>...).
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.pcode.PcodeOp;
import java.io.PrintWriter;

public class ListingFm2 extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        try (PrintWriter out = new PrintWriter(args[0])) {
            for (int i = 1; i < args.length; i++) {
                Function fn = getFunctionAt(toAddr(Long.parseLong(args[i], 16)));
                if (fn == null) { out.println("// no function at " + args[i]); continue; }
                out.println("// ---- " + args[i] + " " + fn.getName(true));
                for (Instruction ins : currentProgram.getListing().getInstructions(fn.getBody(), true)) {
                    out.println(ins.getAddress() + "  " + ins);
                    for (PcodeOp op : ins.getPcode())
                        out.println("        " + op);
                }
            }
        }
    }
}
