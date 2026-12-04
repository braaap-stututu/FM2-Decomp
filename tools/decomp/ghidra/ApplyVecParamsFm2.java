// Gives functions the vector registers they read before writing them (livein.py --vectors: vlivein.json) as
// parameters, after the ones ApplyParamsFm2/ApplyStackParamsFm2 set, so Ghidra's C passes a vector to them where the
// original sets one up (lift.py refused those calls: "call drops an argument ... v1 to X"). VMX register vN is Ghidra's
// vs(N+32) below 32 (the AltiVec bank), vN above (vmx128.sinc).
//
// Arguments: a file of lines "ADDRESS v1 v2 ..." (out/decomp/vecparams.txt, from vlivein.json). Writes to the project.
//@category FM2

import java.io.File;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.data.ArrayDataType;
import ghidra.program.model.data.Undefined1DataType;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Function.FunctionUpdateType;
import ghidra.program.model.listing.Parameter;
import ghidra.program.model.listing.ParameterImpl;
import ghidra.program.model.listing.VariableStorage;
import ghidra.program.model.symbol.SourceType;

public class ApplyVecParamsFm2 extends GhidraScript {
    @Override
    protected void run() throws Exception {
        List<String> lines = Files.readAllLines(new File(getScriptArgs()[0]).toPath());
        int done = 0, failed = 0;
        int tx = currentProgram.startTransaction("FM2 vector parameters");
        try {
            for (String line : lines) {
                String[] f = line.trim().split("\\s+");
                if (f.length < 2) continue;
                Function fn = getFunctionAt(toAddr(Long.parseLong(f[0], 16)));
                if (fn == null) continue;
                try {
                    List<Parameter> params = new ArrayList<>();
                    for (Parameter p : fn.getParameters())
                        params.add(new ParameterImpl(p.getName(), p.getDataType(), p.getVariableStorage(), currentProgram, SourceType.USER_DEFINED));
                    for (int i = 1; i < f.length; i++) {
                        int n = Integer.parseInt(f[i].substring(1));
                        Register reg = currentProgram.getRegister(n < 32 ? "vs" + (n + 32) : "v" + n);
                        params.add(new ParameterImpl("param_v" + n, new ArrayDataType(Undefined1DataType.dataType, 16, 1),
                            new VariableStorage(currentProgram, reg), currentProgram, SourceType.USER_DEFINED));
                    }
                    fn.replaceParameters(params, FunctionUpdateType.CUSTOM_STORAGE, true, SourceType.USER_DEFINED);
                    done++;
                } catch (Exception e) {
                    if (failed++ < 10) println("FM2: " + f[0] + ": " + e.getMessage());
                }
            }
        } finally {
            currentProgram.endTransaction(tx, true);
        }
        println("FM2: vector parameters on " + done + " functions, " + failed + " failed");
    }
}
