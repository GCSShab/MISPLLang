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

import java.nio.file.Path;
import java.util.List;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

/**
 * Tests bout-en-bout des extensions du runtime : mathématiques, fichiers et
 * mise en page console (Message étendu et fonctions de formatage).
 */
class BuiltinsExtensionsTest {

    @Test
    void mathLibraryCoversCoreCalculations() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("abs=" + Abs(-5) + "/" + Abs(-2.5));
                Message("sign=" + Sign(-3) + "/" + Sign(0) + "/" + Sign(4));
                Message("minmax=" + Min(3, 1, 7) + "/" + Max(3, 1, 7));
                Message("clamp=" + Clamp(12, 0, 10));
                Message("sqrt=" + Sqrt(9) + " cbrt=" + Cbrt(27));
                Message("pow=" + Pow(2, 10));
                Message("exp=" + FormatNumber(Exp(1), 6));
                Message("log=" + FormatNumber(Log(Exp(2)), 6));
                Message("log10=" + Log10(1000) + " log2=" + Log2(8));
                Message("logbase=" + FormatNumber(Log(81, 3), 6));
                Message("sin=" + FormatNumber(Sin(Radians(30)), 6));
                Message("cos=" + FormatNumber(Cos(Radians(60)), 6));
                Message("atan2=" + FormatNumber(Degrees(Atan2(1, 1)), 3));
                Message("hypot=" + Hypot(3, 4));
                Message("round=" + Round(2.6) + "/" + Round(3.14159, 2));
                Message("floorceil=" + Floor(2.9) + "/" + Ceil(2.1) + "/" + Trunc(-2.9));
                Message("frac=" + FractionalToString(Frac(3.25)));
                Message("mod=" + Mod(-1, 5) + "/" + Mod(17, 5));
                Message("gcdfact=" + Gcd(12, 18) + "/" + Lcm(4, 6) + "/" + Factorial(6));
                Message("pi=" + FormatNumber(Pi(), 4) + " e=" + FormatNumber(E(), 4));
                Message("domain=[" + Sqrt(-1) + "][" + Log(0) + "][" + Asin(2) + "]");
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "abs=5/2.5",
                "sign=-1/0/1",
                "minmax=1/7",
                "clamp=10",
                "sqrt=3 cbrt=3",
                "pow=1024",
                "exp=2.718282",
                "log=2.000000",
                "log10=3 log2=3",
                "logbase=4.000000",
                "sin=0.500000",
                "cos=0.500000",
                "atan2=45.000",
                "hypot=5",
                "round=3/3.14",
                "floorceil=2/3/-2",
                "frac=0.25",
                "mod=4/2",
                "gcdfact=6/12/720",
                "pi=3.1416 e=2.7183",
                "domain=[][][]")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    void fileLifecycleAndPaths(@TempDir Path dir) throws Exception {
        String base = dir.toAbsolutePath().toString().replace("\\", "/");
        String src = base + "/essai.txt";
        String copy = base + "/copie.txt";
        String moved = base + "/deplace.txt";
        String sub = base + "/sous/dossier";
        String sous = base + "/sous";
        String source = """
                STRING base;
                STRING p;
                base := "%s";
                p := FilePathJoin(base, "essai.txt");

                Message("write=" + FileWriteAll(p, "ligne1" + Chr(10) + "ligne2" + Chr(10)));
                Message("append=" + FileAppendAll(p, "ligne3" + Chr(10)));
                Message("exists=" + FileExists(p) + "/" + FileIsFile(p) + "/" + FileIsDirectory(p));
                Message("size=" + FileSize(p));
                Message("all=" + Replace(Trim(FileReadAll(p)), Chr(10), "|"));

                INTEGER h;
                h := FileOpen(p, "r");
                IF h <> ? THEN
                  Message("read1=" + FileReadLine(h));
                  Message("eof1=" + FileEOF(h));
                  Message("read2=" + FileReadLine(h));
                  Message("rest=" + Replace(Trim(FileRead(h)), Chr(10), "|"));
                  Message("eof2=" + FileEOF(h));
                  Message("close=" + FileClose(h));
                ELSE
                  Message("open-failed=" + FileLastError());
                ENDIF;

                Message("copy=" + FileCopy(p, "%s"));
                Message("move=" + FileMove("%s", "%s"));
                Message("rename=" + FileRename("%s", "%s"));
                Message("updated=" + FileExists("%s") + "/" + FileExists("%s"));
                Message("mkdirs=" + FileMkdirs("%s") + "/" + FileIsDirectory("%s"));
                Message("list=" + FileList("%s", "|"));
                Message("delete=" + FileDelete(p));
                Message("rmdir=" + FileRmdir("%s") + "/" + FileRmdir("%s"));
                Message("missing=" + FileExists(p));
                Message("path=" + FilePathName(p) + "/" + FilePathDir(p) + "/" + FilePathExt(p));

                Message("badopen=" + (FileOpen(base + "/absent.txt", "r") = ?));
                Message("error=" + (Len(FileLastError()) > 0));
                RETURN ?;
                """.formatted(base, copy, copy, moved, moved, src, src, moved, sub, sub,
                base, sub, sous);
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun(source);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "write=TRUE",
                "append=TRUE",
                "exists=TRUE/TRUE/FALSE",
                "size=21",
                "all=ligne1|ligne2|ligne3",
                "read1=ligne1",
                "eof1=FALSE",
                "read2=ligne2",
                "rest=ligne3",
                "eof2=TRUE",
                "close=TRUE",
                "copy=TRUE",
                "move=TRUE",
                "rename=TRUE",
                "updated=TRUE/FALSE",
                "mkdirs=TRUE/TRUE",
                "list=essai.txt|sous",
                "delete=TRUE",
                "rmdir=TRUE/TRUE",
                "missing=FALSE",
                "path=essai.txt/" + base + "/.txt",
                "badopen=TRUE",
                "error=TRUE")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
        assertFalse(java.nio.file.Files.exists(Path.of(src)), "Le fichier source doit être supprimé");
        assertFalse(java.nio.file.Files.exists(Path.of(moved)), "Le fichier déplacé doit être supprimé");
    }

    @Test
    void messageFormattingAndConsoleLayout() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("OK", 10, "CENTER", ".");
                Message("42", 4, "RIGHT", "0");
                Message("gauche", 10, "LEFT", " ");
                Print("A");
                Print("B");
                NewLine();
                Message("pad=[" + PadLeft("7", 3, "0") + "][" + PadRight("7", 3, ".") + "]");
                Message("center=[" + CenterText("abc", 9, "-") + "]");
                Message("rule=" + Rule(5, "="));
                Message("repeat=" + RepeatText("ab", 3));
                Message("wrap=[" + WrapText("un deux trois quatre", 9) + "]");
                Message("fmt=" + FormatNumber(3.14159, 3));
                Message(Box("Bonjour", 11));
                RETURN ?;
                """);
        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        assertTrue(out.contains("....OK....\n"), out);
        assertTrue(out.contains("0042\n"), out);
        assertTrue(out.contains("gauche    \n"), out);
        assertTrue(out.contains("AB\n"), out);
        assertTrue(out.contains("pad=[007][7..]\n"), out);
        assertTrue(out.contains("center=[---abc---]\n"), out);
        assertTrue(out.contains("rule======\n"), out);
        assertTrue(out.contains("repeat=ababab\n"), out);
        assertTrue(out.contains("wrap=[un deux\ntrois\nquatre]\n"), out);
        assertTrue(out.contains("fmt=3.142\n"), out);
        assertTrue(out.contains("+---------+\n| Bonjour |\n+---------+"), out);
    }

    @Test
    void messageStyleAndInvalidArgumentsAreSafe() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("x", 3, "CENTER", ".");
                PadLeft("x");
                WrapText("abc");
                Box();
                FileReadAll();
                RETURN ?;
                """);
        assertEquals(0, r.exitCode(), r.output());
        assertTrue(r.output().contains(".x."), r.output());
    }
}
