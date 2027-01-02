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

import java.util.List;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

/**
 * Tests bout-en-bout des extensions du langage : fonctions utilisateur,
 * collections natives (tableaux et dictionnaires) et erreurs structurées.
 */
class UserFunctionsCollectionsErrorsTest {

    @Test
    void userFunctionsSupportParametersRecursionAndLocalScope() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                FUNCTION Factorielle(N)
                    IF N <= 1 THEN
                        RETURN 1;
                    ENDIF;
                    RETURN N * Factorielle(N - 1);
                ENDFUNCTION;

                FUNCTION Fibonacci(N)
                    IF N <= 1 THEN
                        RETURN N;
                    ENDIF;
                    RETURN Fibonacci(N - 1) + Fibonacci(N - 2);
                ENDFUNCTION;

                FUNCTION Addition(A, B)
                    LOCAL := A + B;
                    RETURN LOCAL;
                ENDFUNCTION;

                Message("fact=" + Factorielle(6));
                Message("fib=" + Fibonacci(10));
                Message("add=" + Addition(4, 5));
                LOCAL := 99;
                Message("local=" + LOCAL);
                Message("add2=" + Addition(1, 2));
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of("fact=720", "fib=55", "add=9", "local=99", "add2=3")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void arraysSupportLiteralsIndexingAndBuiltins() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                A := [3, 1, 2];
                Message("len=" + Len(A) + "/" + A.Length);
                Message("first=" + A[0] + "/last=" + A[2]);
                ArrayPush(A, 9);
                A[1] := 7;
                Message("joined=" + ArrayJoin(A, "-"));
                ArraySort(A);
                Message("sorted=" + ArrayJoin(A, ","));
                Message("contains=" + ArrayContains(A, 7) + "/" + ArrayContains(A, 42));
                Message("index=" + ArrayIndexOf(A, 9));
                Message("slice=" + ArrayJoin(ArraySlice(A, 1, 3), "+"));
                Message("removed=" + ArrayRemoveAt(A, 0));
                Message("pop=" + ArrayPop(A));
                Message("after=" + ArrayJoin(A, ","));
                Message("rev=" + ArrayJoin(ArrayReverse(ArrayCopy(A)), ""));
                Message("split=" + ArrayJoin(ArrayFromText("x,y,z", ","), "|"));
                Message("empty=" + Len(Array()) + "/" + TypeOf(A));
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "len=3/3",
                "first=3/last=2",
                "joined=3-7-2-9",
                "sorted=2,3,7,9",
                "contains=TRUE/FALSE",
                "index=3",
                "slice=3+7",
                "removed=2",
                "pop=9",
                "after=3,7",
                "rev=73",
                "split=x|y|z",
                "empty=0/ARRAY")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void dictionariesSupportLiteralsMemberAndKeyAccess() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                D := {"Nom": "Alice", "Age": 30};
                Message("nom=" + D["Nom"] + "/" + D.Nom);
                Message("age=" + D["Age"]);
                D["Age"] := 31;
                D.Ville := "Lyon";
                Message("age2=" + D.Age + " ville=" + D.Ville);
                Message("len=" + Len(D) + "/" + DictSize(D));
                Message("has=" + DictHas(D, "Nom") + "/" + DictContains(D, "Inconnu"));
                Message("default=" + DictGet(D, "Inconnu", "defaut"));
                Message("keys=" + Len(DictKeys(D)));
                Message("vals=" + ArrayJoin(DictValues(D), ","));
                DictRemove(D, "Nom");
                Message("afterremove=" + DictHas(D, "Nom") + "/" + Len(D));
                Message("isdict=" + IsDict(D) + "/" + IsArray(D));
                DictClear(D);
                Message("cleared=" + Len(D));
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "nom=Alice/Alice",
                "age=30",
                "age2=31 ville=Lyon",
                "len=3/3",
                "has=TRUE/FALSE",
                "default=defaut",
                "keys=3",
                "vals=Alice,31,Lyon",
                "afterremove=FALSE/2",
                "isdict=TRUE/FALSE",
                "cleared=0")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void tryCatchCapturesStructuredErrors() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                TRY
                    THROW("probleme");
                CATCH(E)
                    Message("catch1=" + E.Message + "/" + E.Code + "/" + E.Type);
                ENDTRY;
                TRY
                    Error("disque plein", "E_DISK");
                CATCH(E)
                    Message("catch2=" + E.Message + "/" + E.Code + "/" + E.Type);
                ENDTRY;
                TRY
                    ASSERT(FALSE, "invariant casse");
                CATCH(E)
                    Message("catch3=" + E.Message + "/" + E.Code + "/" + E.Type);
                ENDTRY;
                TRY
                    D := {"Message": "via dict", "Code": "E_DICT", "Type": "Metier"};
                    THROW D;
                CATCH(E)
                    Message("catch4=" + E.Message + "/" + E.Code + "/" + E.Type);
                ENDTRY;
                Message("haserror=" + HasError());
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "catch1=probleme/THROW/Error",
                "catch2=disque plein/E_DISK/Error",
                "catch3=invariant casse/ASSERT/AssertionError",
                "catch4=via dict/E_DICT/Metier",
                "haserror=FALSE")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void errorPropagatesAcrossFunctionsAndStructuralBlocks() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                FUNCTION Verifier(X)
                    IF X < 0 THEN
                        Error("valeur negative", "E_NEG");
                    ENDIF;
                    RETURN X * 2;
                ENDFUNCTION;

                FUNCTION Appeler(X)
                    RETURN Verifier(X) + 1;
                ENDFUNCTION;

                TRY
                    Message("ok=" + Appeler(5));
                    Message("bad=" + Appeler(-3));
                    Message("jamais");
                CATCH(E)
                    Message("recup=" + E.Code + ":" + E.Message);
                ENDTRY;

                TRY
                    TRY
                        THROW("interne");
                    CATCH(E)
                        Message("interieure=" + E.Message);
                        THROW("relance");
                    ENDTRY;
                    Message("jamais2");
                CATCH(E2)
                    Message("exterieure=" + E2.Message);
                ENDTRY;
                Message("apres=ok");
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "ok=11",
                "recup=E_NEG:valeur negative",
                "interieure=interne",
                "exterieure=relance",
                "apres=ok")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
        assertTrue(!out.contains("jamais"), "Le code après une erreur ne doit pas s'exécuter:\n" + out);
    }

    @Test
    void uncaughtErrorStopsProgram() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("avant");
                Error("fatal", "E_FATAL");
                Message("apres");
                RETURN ?;
                """);
        assertTrue(r.exitCode() != 0, "Sortie attendue non nulle, trouvé " + r.exitCode());
        assertTrue(r.output().contains("avant"), r.output());
        assertTrue(!r.output().contains("apres"), r.output());
    }
}
