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
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

/**
 * Tests bout-en-bout des fonctionnalités avancées : types backend,
 * FOREACH/BREAK/CONTINUE, lambdas/closures, imports, erreurs enrichies avec
 * FINALLY, dictionnaires de grande taille et GC.
 */
class AdvancedLanguageFeaturesTest {

    @Test
    void extendedBackendTypesRoundTrip() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("null=" + TypeOf(NULL) + ":" + IsNull(NULL) + ":" + IsNull(?));

                D := Decimal("12.345") + Decimal("0.655");
                Message("decimal=" + DecimalToString(D) + "/" + DecimalScale(D) + "/" + TypeOf(D));
                Message("round=" + DecimalToString(DecimalRound("2.5", 0)));
                Message("abs=" + DecimalToString(DecimalAbs(Decimal("-3.25"))));

                J := JSONParse("{""a"": 1, ""b"": [true, null, ""x""]}");
                Message("json=" + J.a + "/" + J.b[1] + "/" + J.b[2]);
                Message("jsonout=" + JSONStringify({"z": NULL, "n": Decimal("1.50")}));

                DD := Date("2024-02-29");
                DT := DateTime("2024-02-29T12:30:45");
                Message("dates=" + DD + "/" + DT + "/" + TypeOf(DT));
                Message("dateadd=" + DateAdd(DD, 1, "years"));
                Message("datediff=" + DateDiff(Date("2024-03-01"), DD, "days"));
                Message("dateparts=" + DatePart(DT, "year") + "-" + DatePart(DT, "month")
                        + "-" + DatePart(DT, "day") + " " + DatePart(DT, "hour"));

                B := Bytes("Hello");
                Message("bytes=" + ByteLen(B) + "/" + BytesText(B) + "/"
                        + BytesBase64(B) + "/" + BytesHex(B));
                Message("bytesdecode=" + BytesText(BytesFromBase64("SGk=")) + "/"
                        + BytesText(BytesFromHex("4869")));
                Message("byteslice=" + BytesGet(B, 0) + "/" + ByteLen(BytesSlice(B, 1, 4)));
                RETURN ?;
                """);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "null=NULL:TRUE:FALSE",
                "decimal=13.000/3/DECIMAL",
                "round=3",
                "abs=3.25",
                "json=1/NULL/x",
                "jsonout={\"z\":null,\"n\":1.50}",
                "dates=2024-02-29/2024-02-29T12:30:45Z/DATETIME",
                "dateadd=2025-02-28",
                "datediff=1",
                "dateparts=2024-2-29 12",
                "bytes=5/Hello/SGVsbG8=/48656c6c6f",
                "bytesdecode=Hi/Hi",
                "byteslice=72/3")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void foreachIteratesCollectionsAndSupportsBreakContinue() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                S := 0;
                FOREACH X IN [1, 2, 3, 4] DO
                    S := S + X;
                DONE;
                Message("array=" + S);

                P := "";
                FOREACH I, X IN ["a", "b", "c"] DO
                    P := P + I + X;
                DONE;
                Message("indexed=" + P);

                D := "";
                FOREACH K, V IN {"x": 1, "y": 2} DO
                    D := D + K + V;
                DONE;
                Message("dict=" + D);

                T := "";
                FOREACH C IN "Ab" DO
                    T := T + C + ".";
                DONE;
                Message("text=" + T);

                N := 0;
                FOREACH B IN Bytes("AB") DO
                    N := N + B;
                DONE;
                Message("binary=" + N);

                U := 0;
                FOREACH X IN [1, 2, 3, 4, 5] DO
                    IF X = 2 THEN CONTINUE; ENDIF;
                    IF X = 4 THEN BREAK; ENDIF;
                    U := U + X;
                DONE;
                Message("control=" + U);
                RETURN ?;
                """);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "array=10",
                "indexed=0a1b2c",
                "dict=x1y2",
                "text=A.b.",
                "binary=131",
                "control=4")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void lambdasHigherOrderFunctionsAndMutableClosures() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Adder := FUNCTION(N)
                    RETURN FUNCTION(X)
                        RETURN X + N;
                    ENDFUNCTION;
                ENDFUNCTION;
                Add10 := Adder(10);
                Message("adder=" + Add10(32) + "/" + Apply(Add10, 30));

                Counter := FUNCTION()
                    N := 0;
                    RETURN FUNCTION()
                        N := N + 1;
                        RETURN N;
                    ENDFUNCTION;
                ENDFUNCTION;
                C := Counter();
                Message("counter=" + C() + "," + C() + "," + C());

                Message("immediate=" + (FUNCTION(X, Y) RETURN X * Y; ENDFUNCTION)(6, 7));
                Message("map=" + ArrayJoin(ArrayMap([1, 2, 3],
                        FUNCTION(X) RETURN X * X; ENDFUNCTION), ","));
                Message("filter=" + ArrayJoin(ArrayFilter([1, 2, 3, 4],
                        FUNCTION(X) RETURN X > 2; ENDFUNCTION), ","));
                Message("reduce=" + ArrayReduce([1, 2, 3, 4],
                        FUNCTION(A, B) RETURN A + B; ENDFUNCTION, 10));

                Fns := [];
                I := 0;
                WHILE I < 3 DO
                    ArrayPush(Fns, FUNCTION() RETURN I; ENDFUNCTION);
                    I := I + 1;
                DONE;
                Message("loopclosure=" + Apply(Fns[0]) + Apply(Fns[1]) + Apply(Fns[2]));
                RETURN ?;
                """);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "adder=42/40",
                "counter=1,2,3",
                "immediate=42",
                "map=1,4,9",
                "filter=3,4",
                "reduce=20",
                "loopclosure=333")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void catchFiltersFinallyAndErrorStack() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                FUNCTION Risque(N)
                    IF N = 1 THEN
                        Error("un", "E1");
                    ENDIF;
                    THROW {"Message": "deux", "Code": "E2"};
                ENDFUNCTION

                TRY
                    Risque(1);
                CATCH(E) WHEN E.Code = "E2"
                    Message("WRONG_E2");
                CATCH(E) WHEN E.Code = "E1"
                    Message("RIGHT_E1:" + E.Message);
                    Message("META:" + E.Function + ":" + (E.Line > 0));
                    Message("STACK:" + ArrayJoin(E.Stack, "|"));
                CATCH(E)
                    Message("WRONG_OTHER");
                ENDTRY;

                FUNCTION Calc(X)
                    TRY
                        IF X < 0 THEN
                            RETURN -X;
                        ENDIF;
                        RETURN X * 2;
                    FINALLY
                        Message("FIN:" + X);
                    ENDTRY;
                ENDFUNCTION
                Message("RETURN:" + Calc(5) + "/" + Calc(-4));

                TRY
                    TRY
                        Error("boom", "EB");
                    FINALLY
                        Message("FIN_ERROR");
                    ENDTRY;
                CATCH(E)
                    Message("CAUGHT:" + E.Code);
                ENDTRY;

                I := 0;
                S := 0;
                WHILE I < 4 DO
                    I := I + 1;
                    TRY
                        IF I = 2 THEN CONTINUE; ENDIF;
                        IF I = 3 THEN BREAK; ENDIF;
                        S := S + I;
                    FINALLY
                        Message("LOOP_FIN:" + I);
                    ENDTRY;
                DONE;
                Message("LOOP_RESULT:" + S + "/" + I);
                RETURN ?;
                """);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "RIGHT_E1:un",
                "META:Risque:TRUE",
                "RETURN:",
                "FIN:5",
                "FIN:-4",
                "RETURN:10/4",
                "FIN_ERROR",
                "CAUGHT:EB",
                "LOOP_FIN:1",
                "LOOP_FIN:2",
                "LOOP_FIN:3",
                "LOOP_RESULT:1/3")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
        assertTrue(out.contains("Risque:"), "La pile doit contenir la fonction Risque:\n" + out);
        assertTrue(out.contains("main:"), "La pile doit contenir main:\n" + out);
    }

    @Test
    void importsResolveRelativeFilesAndDeduplicate(@TempDir Path dir) throws Exception {
        Files.createDirectories(dir.resolve("sub"));
        Files.writeString(dir.resolve("mod.mispl"), """
                Message("MODULE_SIDE_EFFECT");
                MODULE_VALUE := 7;
                FUNCTION ImportedDouble(X)
                    RETURN X * 2;
                ENDFUNCTION
                FUNCTION ImportedAdder(N)
                    RETURN FUNCTION(X)
                        RETURN X + N;
                    ENDFUNCTION;
                ENDFUNCTION
                """);
        Files.writeString(dir.resolve("sub/deep.mispl"), """
                IMPORT "../mod.mispl";
                FUNCTION DeepValue(X)
                    RETURN ImportedDouble(X) + 1;
                ENDFUNCTION
                """);

        CompilationResult compiled = CompilerTestSupport.compileOnly("""
                IMPORT "mod.mispl";
                IMPORT "mod.mispl";
                IMPORT "sub/deep.mispl";
                Message("IMP:" + ImportedDouble(21));
                Message("IMPORT_VAR:" + MODULE_VALUE);
                Message("DEEP:" + DeepValue(5));
                Add100 := ImportedAdder(100);
                Message("IMPORT_CLOSURE:" + Add100(23));
                """, dir);
        CompilerTestSupport.RunResult r = CompilerTestSupport.runArtifact(compiled, dir);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "MODULE_SIDE_EFFECT",
                "IMP:42",
                "IMPORT_VAR:7",
                "DEEP:11",
                "IMPORT_CLOSURE:123")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
        assertEquals(1, countOccurrences(out, "MODULE_SIDE_EFFECT"),
                "Un import identique ne doit être exécuté qu'une fois:\n" + out);
    }

    @Test
    void missingAndCyclicImportsAreCompileErrors(@TempDir Path dir) throws Exception {
        CompilerException missing = assertThrows(CompilerException.class, () ->
                CompilerTestSupport.compileOnly("IMPORT \"absent.mispl\";", dir));
        assertTrue(missing.getMessage().contains("introuvable"), missing.getMessage());

        Files.writeString(dir.resolve("a.mispl"), "IMPORT \"b.mispl\";\n");
        Files.writeString(dir.resolve("b.mispl"), "IMPORT \"a.mispl\";\n");
        CompilerException cycle = assertThrows(CompilerException.class, () ->
                CompilerTestSupport.compileOnly("IMPORT \"a.mispl\";", dir));
        assertTrue(cycle.getMessage().contains("cyclique"), cycle.getMessage());
    }

    @Test
    void gcReclaimsGarbageAndPreservesReachableGraphs() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                GC();
                Before := MemoryStats().Collections;
                I := 0;
                WHILE I < 20000 DO
                    D := {"i": I, "s": "valeur-" + I, "a": [I, I + 1, I + 2]};
                    I := I + 1;
                DONE;
                S := MemoryStats();
                Message("GC_MANUAL:" + (S.Collections > Before) + ":" + (S.Blocks > 0));

                Keep := [];
                I := 0;
                WHILE I < 1000 DO
                    ArrayPush(Keep, {"n": I, "t": "texte-" + I});
                    I := I + 1;
                DONE;
                GC();
                Message("GC_KEEP:" + Len(Keep) + ":" + Keep[999].n + ":" + Keep[999].t);

                I := 0;
                Total := 0;
                WHILE I < 50000 DO
                    Temp := {"a": [I, I + 1], "s": "item-" + I};
                    Total := Total + Len(Temp.a);
                    I := I + 1;
                DONE;
                Message("GC_STRESS:" + Total);
                RETURN ?;
                """);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "GC_MANUAL:TRUE:TRUE",
                "GC_KEEP:1000:999:texte-999",
                "GC_STRESS:100000")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void largeDictionariesUseStableHashIndexAndInsertionOrder() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                D := {};
                I := 0;
                WHILE I < 3000 DO
                    D["cle" + I] := I * 2;
                    I := I + 1;
                DONE;
                Message("DICT_SIZE:" + Len(D));
                Message("DICT_VALUES:" + D["cle0"] + "/" + D["cle17"] + "/" + D["cle2999"]);
                Message("DICT_HAS:" + DictHas(D, "cle1500") + "/" + DictHas(D, "absent"));
                Keys := DictKeys(D);
                Message("DICT_ORDER:" + Len(Keys) + ":" + Keys[0] + ":" + Keys[2999]);
                Total := 0;
                FOREACH K, V IN D DO
                    Total := Total + V;
                DONE;
                Message("DICT_SUM:" + Total);
                RETURN ?;
                """);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "DICT_SIZE:3000",
                "DICT_VALUES:0/34/5998",
                "DICT_HAS:TRUE/FALSE",
                "DICT_ORDER:3000:cle0:cle2999",
                "DICT_SUM:8997000")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void multiVariableClosuresAndNestedCapturesPreserveDistinctKeys() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                FUNCTION MakePair(A, B)
                    RETURN FUNCTION()
                        RETURN A + ":" + B;
                    ENDFUNCTION;
                ENDFUNCTION;
                P := MakePair("ALPHA", "BETA");
                Message("pair=" + P());

                FUNCTION MakeCounter(Start, Step)
                    Val := Start;
                    RETURN FUNCTION()
                        Val := Val + Step;
                        RETURN Val;
                    ENDFUNCTION;
                ENDFUNCTION;
                C := MakeCounter(10, 5);
                Message("counter=" + C() + "," + C() + "," + C());

                FUNCTION Outer(X, Y)
                    RETURN FUNCTION(Z)
                        RETURN FUNCTION()
                            RETURN X + "-" + Y + "-" + Z;
                        ENDFUNCTION;
                    ENDFUNCTION;
                ENDFUNCTION;
                F1 := Outer("one", "two");
                F2 := F1("three");
                Message("nested=" + F2());
                RETURN ?;
                """);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "pair=ALPHA:BETA",
                "counter=15,20,25",
                "nested=one-two-three")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void nonCallableVariableDoesNotShadowBuiltin() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                TRY
                    TRY
                        Error("premiere", "E1");
                    CATCH(Error)
                        Message("inner=" + Error.Code);
                        Error("seconde", "E2");
                    ENDTRY;
                CATCH(E)
                    Message("outer=" + E.Code + ":" + E.Message);
                ENDTRY;

                Len := 42;
                Message("len=" + Len("abc"));
                RETURN ?;
                """);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "inner=E1",
                "outer=E2:seconde",
                "len=3")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void invalidParenAssignmentThrowsAndUnreachableCatchWarns() {
        var parseService = new fr.mispl.compiler.parse.MisplParseService();

        var badAssign = parseService.parse("(X) := 1;", "bad.mispl").script();
        var assignErr = assertThrows(CompilerException.class, () ->
                new fr.mispl.compiler.ir.MisplIrVisitor("bad.mispl", "x86_64-pc-linux-gnu")
                        .compile(badAssign));
        assertEquals("IR", assignErr.getStage());

        var unreachable = parseService.parse("""
                TRY
                    THROW "boom";
                CATCH(E)
                    Message(E.Message);
                CATCH(E2)
                    Message("jamais");
                ENDTRY;
                """, "warn.mispl").script();
        java.util.List<String> warnings = new java.util.ArrayList<>();
        var visitor = new fr.mispl.compiler.ir.MisplIrVisitor("warn.mispl", "x86_64-pc-linux-gnu");
        visitor.setWarningListener(warnings::add);
        visitor.compile(unreachable);
        assertTrue(warnings.stream().anyMatch(w -> w.contains("inatteignable")),
                "Avertissement attendu pour CATCH inatteignable, reçu : " + warnings);
    }

    private static long countOccurrences(String text, String fragment) {
        int count = 0;
        int index = 0;
        while ((index = text.indexOf(fragment, index)) >= 0) {
            count++;
            index += fragment.length();
        }
        return count;
    }
}
