// Gives indirect call sites (virtual calls, mostly) the arguments the original really passes there, as call-site
// signature overrides: Ghidra's C for `(**(code **)(*this + 0x10))(this)` then passes r4, r5, ... too, instead of
// dropping them (lift.py's "call drops an argument ... to indirect", 1,002 functions on 2 Dec).
//
// Arguments: a file of lines "CALLER CALLSITE r3 r4 ... f1 ..." (tools/decomp/callsites.py): integer arguments (each an
// undefined4, from r3) then float ones (doubles, from f1). The return is an undefined4: a caller that reads r3 after the call gets a value,
// one that doesn't ignores it. Writes to the project.
//@category FM2

import java.io.File;
import java.nio.file.Files;
import java.util.List;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.ArrayDataType;
import ghidra.program.model.data.CategoryPath;
import ghidra.program.model.data.DoubleDataType;
import ghidra.program.model.data.Undefined1DataType;
import ghidra.program.model.data.FunctionDefinitionDataType;
import ghidra.program.model.data.ParameterDefinition;
import ghidra.program.model.data.ParameterDefinitionImpl;
import ghidra.program.model.data.Undefined4DataType;
import ghidra.program.model.data.VoidDataType;
import ghidra.program.model.listing.Function;
import ghidra.program.model.pcode.HighFunctionDBUtil;

public class ApplyCallOverridesFm2 extends GhidraScript {
    @Override
    protected void run() throws Exception {
        List<String> lines = Files.readAllLines(new File(getScriptArgs()[0]).toPath());
        final String convention = currentProgram.getCompilerSpec().getDefaultCallingConvention().getName();
        int done = 0, failed = 0, n = 0;
        int tx = currentProgram.startTransaction("FM2 call overrides");
        try {
            for (String line : lines) {
                String[] f = line.trim().split("\\s+");
                if (f.length < 3) continue;
                Function fn = getFunctionAt(toAddr(Long.parseLong(f[0], 16)));
                Address site = toAddr(Long.parseLong(f[1], 16));
                if (fn == null) {
                    failed++;
                    continue;
                }
                try {
                    // with the program's data type manager: a definition without one knows only the standard convention names,
                    // not the program's own (fm2v_*: "Unknown calling convention name", 8 Dec)
                    FunctionDefinitionDataType sig = new FunctionDefinitionDataType(CategoryPath.ROOT, "fm2_call_" + f[1],
                        currentProgram.getDataTypeManager());
                    // ret=f / ret=r / ret=v (callrets.py, 9 Dec): the callee's return; without it undefined4 (r3), which
                    // made Ghidra re-infer float-returning functions ending in a virtual call as returning an int
                    String ret = "r";
                    int nargs = 0;
                    for (int i = 2; i < f.length; i++)
                        if (f[i].startsWith("ret=")) ret = f[i].substring(4); else nargs++;
                    ParameterDefinition[] params = new ParameterDefinition[nargs];
                    // vector arguments ("v0 v13", callsites.py --vectors) go first, as 16-byte values, under the
                    // convention made for that set of registers (vec_conventions.py: fm2v_0_13)
                    StringBuilder vconv = new StringBuilder();
                    int k = 0;
                    for (int i = 2; i < f.length; i++)
                        if (f[i].startsWith("v") && !f[i].startsWith("ret=")) {
                            vconv.append("_").append(f[i].substring(1));
                            params[k++] = new ParameterDefinitionImpl("param_" + f[i],
                                new ArrayDataType(Undefined1DataType.dataType, 16, 1), null);
                        }
                    for (int i = 2; i < f.length; i++)
                        if (!f[i].startsWith("v") && !f[i].startsWith("ret="))
                            params[k++] = new ParameterDefinitionImpl("param_" + f[i],
                                f[i].startsWith("f") ? DoubleDataType.dataType : Undefined4DataType.dataType, null);
                    sig.setArguments(params);
                    sig.setReturnType(ret.equals("f") ? DoubleDataType.dataType
                        : ret.equals("v") ? VoidDataType.dataType : Undefined4DataType.dataType);
                    sig.setCallingConvention(vconv.length() > 0 ? "fm2v" + vconv : convention);
                    HighFunctionDBUtil.writeOverride(fn, site, sig);
                    done++;
                } catch (Exception e) {
                    if (failed++ < 10) println("FM2: " + f[0] + " " + f[1] + ": " + e.getMessage());
                }
                if (++n % 2000 == 0) {
                    currentProgram.endTransaction(tx, true);
                    tx = currentProgram.startTransaction("FM2 call overrides");
                    println("FM2: " + n + " call sites");
                }
            }
        } finally {
            currentProgram.endTransaction(tx, true);
        }
        println("FM2: call overrides on " + done + " call sites, " + failed + " failed");
    }
}
