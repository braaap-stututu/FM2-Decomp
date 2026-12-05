// Prints a function's C token by token with the p-code op behind each (headless: ghidra.sh run TokensFm2.java <out> <addr>).
import ghidra.app.decompiler.*;
import ghidra.app.decompiler.component.DecompilerUtils;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import java.io.PrintWriter;

public class TokensFm2 extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        DecompInterface d = new DecompInterface();
        d.openProgram(currentProgram);
        try (PrintWriter out = new PrintWriter(args[0])) {
            for (int i = 1; i < args.length; i++) {
                Function fn = getFunctionAt(toAddr(Long.parseLong(args[i], 16)));
                DecompileResults r = d.decompileFunction(fn, 60, monitor);
                for (ClangLine l : DecompilerUtils.toLines(r.getCCodeMarkup())) {
                    StringBuilder b = new StringBuilder();
                    for (ClangToken t : l.getAllTokens()) {
                        var op = t.getPcodeOp();
                        b.append(t.getText());
                        if (t.getText().trim().length() > 0) {
                            b.append("{").append(t.getClass().getSimpleName().replace("Clang", ""));
                            if (op != null) b.append(":").append(op.getMnemonic());
                            var par = t.Parent();
                            if (par instanceof ClangTokenGroup g && !(t instanceof ClangVariableToken)) {
                                var pop = g instanceof ClangStatement st ? st.getPcodeOp() : null;
                                if (pop != null) b.append("/").append(pop.getMnemonic());
                            }
                            b.append("}");
                        }
                    }
                    out.println(b);
                }
            }
        }
    }
}
