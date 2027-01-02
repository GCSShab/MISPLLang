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

import fr.mispl.compiler.target.OutputFormat;
import org.junit.jupiter.api.Test;

import java.util.List;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

class CliOptionsTest {

    @Test
    void defaultsAreExecutableO3AndKeepIr() {
        CliOptions o = CliOptions.parse(new String[]{"prog.mispl"});
        assertTrue(o.parseErrors().isEmpty(), () -> o.parseErrors().toString());
        assertEquals(EmitMode.EXE, o.emitMode());
        assertEquals(OutputFormat.AUTO, o.format());
        assertEquals("3", o.optLevel());
        assertTrue(o.keepIr());
        assertTrue(o.verify());
        assertFalse(o.run());
        assertEquals(List.of("prog.mispl"), o.inputs());
    }

    @Test
    void parseOptimizationLevelsAttachedAndSeparate() {
        assertEquals("2", CliOptions.parse(new String[]{"-O2", "p.mispl"}).optLevel());
        assertEquals("s", CliOptions.parse(new String[]{"-Os", "p.mispl"}).optLevel());
        assertEquals("fast", CliOptions.parse(new String[]{"-Ofast", "p.mispl"}).optLevel());
        assertEquals("z", CliOptions.parse(new String[]{"--opt=z", "p.mispl"}).optLevel());
        assertEquals("0", CliOptions.parse(new String[]{"--opt", "0", "p.mispl"}).optLevel());
    }

    @Test
    void parseEmitModesAndFormat() {
        CliOptions asm = CliOptions.parse(new String[]{"-S", "p.mispl"});
        assertEquals(EmitMode.ASM, asm.emitMode());

        CliOptions obj = CliOptions.parse(new String[]{"-c", "p.mispl"});
        assertEquals(EmitMode.OBJ, obj.emitMode());

        CliOptions ir = CliOptions.parse(new String[]{"--emit", "ir", "p.mispl"});
        assertEquals(EmitMode.IR, ir.emitMode());

        CliOptions exe = CliOptions.parse(new String[]{"--format", "exe", "p.mispl"});
        assertEquals(OutputFormat.EXE, exe.format());
    }

    @Test
    void deleteIrAndKeepFlags() {
        assertFalse(CliOptions.parse(new String[]{"--delete-ir", "p.mispl"}).keepIr());
        assertFalse(CliOptions.parse(new String[]{"--clean-ir", "p.mispl"}).keepIr());
        assertTrue(CliOptions.parse(new String[]{"--delete-ir", "--keep-ir", "p.mispl"}).keepIr());
    }

    @Test
    void repeatableListsAndRun() {
        CliOptions o = CliOptions.parse(new String[]{
                "-r", "--ctx", "A=1", "--ctx=B=x",
                "--clang-arg=-flto", "--run-arg", "z", "p.mispl"});
        assertTrue(o.run());
        assertEquals(List.of("A=1", "B=x"), o.ctxArgs());
        assertEquals(List.of("-flto"), o.clangArgs());
        assertEquals(List.of("z"), o.runArgs());
    }

    @Test
    void missingInputIsAnError() {
        CliOptions o = CliOptions.parse(new String[]{"-O2"});
        assertFalse(o.parseErrors().isEmpty());
    }

    @Test
    void unknownOptionIsAnError() {
        CliOptions o = CliOptions.parse(new String[]{"--nope", "p.mispl"});
        assertTrue(o.parseErrors().stream().anyMatch(e -> e.contains("--nope")));
    }

    @Test
    void invalidOptimizationIsAnError() {
        CliOptions o = CliOptions.parse(new String[]{"-O9", "p.mispl"});
        assertTrue(o.parseErrors().stream().anyMatch(e -> e.contains("optimisation")));
    }

    @Test
    void runRequiresExeMode() {
        CliOptions o = CliOptions.parse(new String[]{"-r", "--emit", "asm", "p.mispl"});
        assertTrue(o.parseErrors().stream().anyMatch(e -> e.contains("--run")));
    }

    @Test
    void outputOptionForbiddenWithMultipleInputs() {
        CliOptions o = CliOptions.parse(new String[]{"-o", "x", "a.mispl", "b.mispl"});
        assertTrue(o.parseErrors().stream().anyMatch(e -> e.contains("-o")));
    }

    @Test
    void helpAndVersionFlags() {
        assertTrue(CliOptions.parse(new String[]{"--help"}).helpRequested());
        assertTrue(CliOptions.parse(new String[]{"-V"}).versionRequested());
    }

    @Test
    void ctxMustContainEquals() {
        CliOptions o = CliOptions.parse(new String[]{"--ctx", "CLE_SANS_VALEUR", "p.mispl"});
        assertTrue(o.parseErrors().stream().anyMatch(e -> e.contains("cle=valeur")));
    }

    @Test
    void runtimeCacheOptions() {
        CliOptions defaults = CliOptions.parse(new String[]{"p.mispl"});
        assertTrue(defaults.useRuntimeCache());
        assertFalse(defaults.rebuildRuntime());

        CliOptions custom = CliOptions.parse(new String[]{
                "--no-runtime-cache", "--rebuild-runtime",
                "--runtime-cache-dir", "/tmp/cache", "p.mispl"});
        assertFalse(custom.useRuntimeCache());
        assertTrue(custom.rebuildRuntime());
        assertEquals("/tmp/cache", custom.runtimeCacheDir());
    }
}
