// Gives functions the stack arguments their callers pass (tools/decomp/stackparams.py): each 32-bit slot (r1+0x54,
// 0x5C, ...: the low half of an 8-byte parameter slot) is appended to the function's parameters, after the registers
// ApplyParamsFm2 set, so Ghidra's C passes it at every call (lift.py refused those calls: "call drops a stack argument").
// Functions with any other kind of slot (a 64-bit or float store at 0x50) are left as they are.
//
// Arguments: a file of lines "ADDRESS s84 s92 ..." (decimal offsets from the caller's r1). Writes to the project.
//@category FM2

import java.io.File;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.data.Undefined4DataType;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Function.FunctionUpdateType;
import ghidra.program.model.listing.Parameter;
import ghidra.program.model.listing.ParameterImpl;
import ghidra.program.model.listing.VariableStorage;
import ghidra.program.model.symbol.SourceType;

public class ApplyStackParamsFm2 extends GhidraScript {
    @Override
    protected void run() throws Exception {
        List<String> lines = Files.readAllLines(new File(getScriptArgs()[0]).toPath());
        int done = 0, skipped = 0, failed = 0;
        int tx = currentProgram.startTransaction("FM2 stack parameters");
        try {
            for (String line : lines) {
                String[] f = line.trim().split("\\s+");
                if (f.length < 2) continue;
                Function fn = getFunctionAt(toAddr(Long.parseLong(f[0], 16)));
                if (fn == null) continue;
                List<Integer> offs = new ArrayList<>();
                boolean ok = true;
                for (String s : Arrays.copyOfRange(f, 1, f.length)) {
                    int off = Integer.parseInt(s.substring(1));
                    if (off % 8 != 4) ok = false;
                    offs.add(off);
                }
                if (!ok) {
                    skipped++;
                    continue;
                }
                try {
                    List<Parameter> params = new ArrayList<>();
                    for (Parameter p : fn.getParameters())
                        if (!p.isStackVariable())
                            params.add(new ParameterImpl(p.getName(), p.getDataType(), p.getVariableStorage(), currentProgram, SourceType.USER_DEFINED));
                    for (int off : offs)
                        params.add(new ParameterImpl("param_s" + off, Undefined4DataType.dataType,
                            new VariableStorage(currentProgram, off, 4), currentProgram, SourceType.USER_DEFINED));
                    fn.replaceParameters(params, FunctionUpdateType.CUSTOM_STORAGE, true, SourceType.USER_DEFINED);
                    done++;
                } catch (Exception e) {
                    if (failed++ < 10) println("FM2: " + f[0] + ": " + e.getMessage());
                }
            }
        } finally {
            currentProgram.endTransaction(tx, true);
        }
        println("FM2: stack parameters on " + done + " functions, " + skipped + " skipped (other slots), " + failed + " failed");
    }
}
