/**
 * TONDEUR, Hervé, copyleft (c) 2027
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * @author TONDEUR, Hervé
 */

package fr.mispl.compiler;

import fr.mispl.compiler.ir.MisplIrVisitor;
import fr.mispl.compiler.parse.MisplParseService;
import fr.mispl.compiler.toolchain.Toolchain;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Path;

import static org.junit.jupiter.api.Assertions.assertTrue;

/**
 * Vérifie que des constructions délicates produisent un IR structurellement
 * attendu ET accepté par llvm-as (contrôle de cohérence LLVM).
 */
class IrConstructsValidationTest {

    private final MisplParseService parseService = new MisplParseService();

    private String generate(String src) {
        var tree = parseService.parse(src, "test.mispl").script();
        return new MisplIrVisitor("test.mispl", "x86_64-pc-linux-gnu").compile(tree);
    }

    @Test
    void whileLoopEmitsCondBodyAndBranch() {
        String ir = generate("""
                INTEGER i;
                i := 0;
                WHILE i < 3 DO
                  i := i + 1;
                DONE;
                RETURN i;
                """);
        assertTrue(ir.contains("br i1"), ir);
        assertTrue(ir.contains("label %L"), ir);
        assertTrue(ir.contains("define ptr @mispl_main"), ir);
    }

    @Test
    void inlineIfEmitsPhi() {
        String ir = generate("RETURN (IF 1 = 1 THEN \"a\" ELSE \"b\");");
        assertTrue(ir.contains("phi ptr"), ir);
    }

    @Test
    void shortCircuitAndOrEmitPhi() {
        String andIr = generate("LOGICAL x; x := YES AND NO; RETURN x;");
        assertTrue(andIr.contains("phi ptr"), andIr);
        String orIr = generate("LOGICAL y; y := YES OR NO; RETURN y;");
        assertTrue(orIr.contains("phi ptr"), orIr);
    }

    @Test
    void nestedControlFlowStaysValid(@TempDir Path dir) {
        String ir = generate("""
                INTEGER i;
                INTEGER s;
                i := 0;
                s := 0;
                WHILE i < 10 DO
                  IF i = 5 THEN
                    i := i + 2;
                  ELSE
                    IF i = 7 THEN
                      RETURN 7;
                    ENDIF;
                    s := s + i;
                    i := i + 1;
                  ENDIF;
                DONE;
                RETURN s;
                """);
        // Doit passer llvm-as.
        CompilerTestSupport.assumeTools();
        Path ll = dir.resolve("nested.ll");
        Path bc = dir.resolve("nested.bc");
        try {
            java.nio.file.Files.writeString(ll, ir);
        } catch (Exception e) {
            throw new RuntimeException(e);
        }
        var result = new Toolchain(null, null, null).verifyIr(ll, bc);
        assertTrue(result.success(), () -> "IR invalide:\n" + result.output() + "\n" + ir);
    }

    @Test
    void allOperatorsProduceRuntimeCalls() {
        String ir = generate("""
                RETURN (1 + 2 - 3) * 4 / 2;
                """);
        assertTrue(ir.contains("@mispl_add"), ir);
        assertTrue(ir.contains("@mispl_sub"), ir);
        assertTrue(ir.contains("@mispl_mul"), ir);
        assertTrue(ir.contains("@mispl_div"), ir);

        String cmp = generate("RETURN 1 < 2 AND 3 >= 3 AND 4 <> 5 AND 6 = 6 AND 7 > 1 AND 2 <= 2;");
        for (String fn : new String[]{"mispl_lt", "mispl_ge", "mispl_neq", "mispl_eq", "mispl_gt", "mispl_le"}) {
            assertTrue(cmp.contains("@" + fn), cmp);
        }
    }

    @Test
    void memberMethodIndexAndBuiltinCalls() {
        String ir = generate("""
                Message(Lookup("a", "a,b"));
                RETURN .Order.Id + .Obj.Method(1, "x") + Arr[2];
                """);
        assertTrue(ir.contains("@mispl_call_builtin"), ir);
        assertTrue(ir.contains("@mispl_get_member"), ir);
        assertTrue(ir.contains("@mispl_call_method"), ir);
        assertTrue(ir.contains("@mispl_index"), ir);
    }
}
