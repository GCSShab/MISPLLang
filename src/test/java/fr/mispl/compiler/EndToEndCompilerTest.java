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

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

/**
 * Tests bout-en-bout : source MISPL -> LLVM IR validé llvm-as -> ELF -> exécution.
 */
class EndToEndCompilerTest {

    @Test
    void helloMessageAndReturnedValue() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("Bonjour MISPL");
                RETURN 40 + 2;
                """);
        assertEquals(0, r.exitCode(), () -> "sortie: " + r.output());
        assertTrue(r.output().contains("Bonjour MISPL"), r.output());
        assertTrue(r.output().contains("42"), r.output());
    }

    @Test
    void arithmeticIntegerAndFractional() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("add=" + (2 + 3));
                Message("mul=" + (4 * 5));
                Message("sub=" + (10 - 3));
                Message("divInt=" + (6 / 2));
                Message("divReal=" + (7 / 2));
                Message("frac=" + (3.5 * 2));
                Message("unary=" + (-5 + 2));
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        assertTrue(out.contains("add=5"), out);
        assertTrue(out.contains("mul=20"), out);
        assertTrue(out.contains("sub=7"), out);
        assertTrue(out.contains("divInt=3"), out);
        assertTrue(out.contains("divReal=3.5"), out);
        assertTrue(out.contains("frac=7"), out);
        assertTrue(out.contains("unary=-3"), out);
    }

    @Test
    void whileLoopAccumulates() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                INTEGER i;
                INTEGER somme;
                i := 1;
                somme := 0;
                WHILE i <= 10 DO
                  somme := somme + i;
                  i := i + 1;
                DONE;
                Message("somme=" + somme);
                RETURN ?;
                """);
        assertEquals(0, r.exitCode(), r.output());
        assertTrue(r.output().contains("somme=55"), r.output());
    }

    @Test
    void ifElseNestedAndLogicalOperators() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                LOGICAL a;
                LOGICAL b;
                a := YES;
                b := NO;
                IF a AND NOT b THEN
                  Message("A");
                ELSE
                  Message("B");
                ENDIF;
                IF b OR FALSE THEN
                  Message("C");
                ELSE
                  Message("D");
                ENDIF;
                IF 1 < 2 AND 3 >= 3 AND 4 <> 5 THEN
                  Message("E");
                ENDIF;
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        assertTrue(out.contains("A"), out);
        assertTrue(out.contains("D"), out);
        assertTrue(out.contains("E"), out);
        assertFalse(out.contains("C"), out);
    }

    @Test
    void inlineIfExpression() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                INTEGER x;
                x := 7;
                Message("v=" + (IF x > 3 THEN "grand" ELSE "petit"));
                Message("w=" + (IF x > 10 THEN "grand" ELSE "petit"));
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        assertTrue(out.contains("v=grand"), out);
        assertTrue(out.contains("w=petit"), out);
    }

    @Test
    void stringBuiltins() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                STRING s;
                s := "MISPL";
                Message("len=" + Len(s));
                Message("up=" + Upper(s));
                Message("low=" + Lower(s));
                Message("sub=" + SubStr("Bonjour", 2, 3));
                Message("idx=" + Index("Bonjour", "jou"));
                Message("rep=" + Replace("a-b", "-", "+"));
                Message("trim=" + Trim("  x  "));
                Message("entry=" + Entry(2, "un,deux,trois", ","));
                Message("n=" + NumEntries("a,b,c", ","));
                Message("lookup=" + Lookup("b", "a,b,c", ","));
                Message("chr=" + Chr(65));
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "len=5", "up=MISPL", "low=mispl", "sub=onj", "idx=4",
                "rep=a+b", "trim=x", "entry=deux", "n=3", "lookup=2", "chr=A")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void contextMembersAndDottedAssignment() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("Id=" + .Id);
                Message("Issuer=" + .Order.Issuer);
                Message("Ward=" + .Issuer.Ward());
                Message("Enum=" + MailPriority["High"]);
                .Counter := 10;
                .Counter := .Counter + 5;
                Message("Counter=" + .Counter);
                RETURN ?;
                """,
                List.of("Id=42", "Order.Issuer=LABO", "Issuer.Ward=CARDIO"),
                List.of(),
                List.of());
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of("Id=42", "Issuer=LABO", "Ward=CARDIO",
                "Enum=High", "Counter=15")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void unknownLiteralIsFalsyAndDoesNotCrash() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                IF ? THEN
                  Message("oui");
                ELSE
                  Message("non");
                ENDIF;
                Message("concat=[" + ? + "]");
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        assertTrue(out.contains("non"), out);
        assertTrue(out.contains("concat=[]"), out);
    }

    @Test
    void emptyReturnProducesNoValueLine() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("seul");
                RETURN;
                """);
        assertEquals(0, r.exitCode(), r.output());
        assertEquals("seul", r.output().strip(), "Une seule ligne attendue (RETURN sans valeur)");
    }

    @Test
    void irModeWritesValidLlFile(@TempDir Path dir) throws Exception {
        CompilationResult result = CompilerTestSupport.compileOnly(
                "RETURN 1 + 2;", dir, "--emit", "ir");
        Path ll = result.artifact();
        assertTrue(Files.exists(ll));
        String ir = Files.readString(ll);
        assertTrue(ir.contains("define ptr @mispl_main"));
        assertTrue(ir.contains("llvm") || ir.contains("target triple"));
        // Le fichier .ll doit passer le contrôle llvm-as.
        Path bc = dir.resolve("check.bc");
        ToolchainHolder.verify(ll, bc);
    }

    @Test
    void assemblyObjectAndBitcodeModes(@TempDir Path dir) throws Exception {
        String src = "Message(\"x\"); RETURN 1;";

        CompilationResult asm = CompilerTestSupport.compileOnly(src, dir.resolve("asm"), "--emit", "asm");
        assertTrue(Files.exists(asm.artifact()));
        assertTrue(Files.readString(asm.artifact()).contains("mispl_main"));

        CompilationResult obj = CompilerTestSupport.compileOnly(src, dir.resolve("obj"), "--emit", "obj");
        assertTrue(Files.exists(obj.artifact()));

        CompilationResult bc = CompilerTestSupport.compileOnly(src, dir.resolve("bc"), "--emit", "bc");
        assertTrue(Files.exists(bc.artifact()));
    }

    @Test
    void deleteIrRemovesIntermediate(@TempDir Path dir) throws Exception {
        CompilationResult result = CompilerTestSupport.compileOnly(
                "RETURN 1;", dir, "--delete-ir");
        assertFalse(Files.exists(result.irFile()), "Le .ll doit être supprimé avec --delete-ir");
        assertTrue(Files.exists(result.artifact()));
    }

    @Test
    void parseErrorThrowsCompilerException(@TempDir Path dir) throws Exception {
        Path bad = dir.resolve("bad.mispl");
        Files.writeString(bad, "STRING x;\nx := ;\n");
        CliOptions options = CliOptions.parse(new String[]{"-d", dir.toString(), bad.toString()});
        ToolchainHolder.assumeTools();
        MisplCompiler compiler = new MisplCompiler(new fr.mispl.compiler.toolchain.Toolchain(null, null, null));
        try {
            compiler.compile(bad, options, new BuildReporter(false, true));
            throw new AssertionError("Une CompilerException PARSE était attendue");
        } catch (CompilerException e) {
            assertEquals("PARSE", e.getStage());
            assertTrue(e.getMessage().contains("ligne 2"));
        }
    }

    /** Petit pont pour appeler llvm-as depuis les tests. */
    private static final class ToolchainHolder {
        static void verify(Path ll, Path bc) {
            fr.mispl.compiler.toolchain.Toolchain tc =
                    new fr.mispl.compiler.toolchain.Toolchain(null, null, null);
            var res = tc.verifyIr(ll, bc);
            assertTrue(res.success(), "llvm-as devrait valider l'IR :\n" + res.output());
        }

        static void assumeTools() {
            CompilerTestSupport.assumeTools();
        }
    }
}
