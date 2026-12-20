// Gives functions that return a vector (callers read a volatile VMX register they write: livein.py's vliveout.json and
// vwrites.json, as lift.py's vresult) that register as their return, typed vec128 (a typedef of undefined1[16], so the C
// reads "vec128 FUN_x(...)" and "return auVar;"; an array return type isn't C). Ghidra's C then returns the value and
// callers assign it, where before it dropped both (lift.py refused them: "vector result", "calls a function with a
// vector result"; 20 Dec). VMX register vN is Ghidra's vs(N+32) below 32, vN above (vmx128.sinc).
//
// Arguments: a file of lines "ADDRESS vN" (out/decomp/vecrets.txt). Writes to the project.
//@category FM2

import java.io.File;
import java.nio.file.Files;
import java.util.List;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.data.ArrayDataType;
import ghidra.program.model.data.CategoryPath;
import ghidra.program.model.data.DataType;
import ghidra.program.model.data.DataTypeConflictHandler;
import ghidra.program.model.data.TypedefDataType;
import ghidra.program.model.data.Undefined1DataType;
import ghidra.program.model.lang.Register;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.VariableStorage;
import ghidra.program.model.symbol.SourceType;

public class ApplyVecRetFm2 extends GhidraScript {
    @Override
    protected void run() throws Exception {
        List<String> lines = Files.readAllLines(new File(getScriptArgs()[0]).toPath());
        int done = 0, failed = 0;
        int tx = currentProgram.startTransaction("FM2 vector results");
        try {
            DataType vec = currentProgram.getDataTypeManager().addDataType(
                new TypedefDataType(CategoryPath.ROOT, "vec128", new ArrayDataType(Undefined1DataType.dataType, 16, 1)),
                DataTypeConflictHandler.REPLACE_HANDLER);
            for (String line : lines) {
                String[] f = line.trim().split("\\s+");
                if (f.length < 2) continue;
                Function fn = getFunctionAt(toAddr(Long.parseLong(f[0], 16)));
                if (fn == null) continue;
                try {
                    int n = Integer.parseInt(f[1].substring(1));
                    Register reg = currentProgram.getRegister(n < 32 ? "vs" + (n + 32) : "v" + n);
                    fn.setCustomVariableStorage(true);
                    fn.setReturn(vec, new VariableStorage(currentProgram, reg), SourceType.USER_DEFINED);
                    done++;
                } catch (Exception e) {
                    if (failed++ < 10) println("FM2: " + f[0] + ": " + e.getMessage());
                }
            }
        } finally {
            currentProgram.endTransaction(tx, true);
        }
        println("FM2: vector results on " + done + " functions, " + failed + " failed");
    }
}
