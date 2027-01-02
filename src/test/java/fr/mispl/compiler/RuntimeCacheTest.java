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

import fr.mispl.compiler.target.TargetInfo;
import fr.mispl.compiler.toolchain.RuntimeCache;
import fr.mispl.compiler.toolchain.Toolchain;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.condition.EnabledOnOs;
import org.junit.jupiter.api.condition.OS;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNotEquals;
import static org.junit.jupiter.api.Assertions.assertNotNull;
import static org.junit.jupiter.api.Assertions.assertTrue;
import static org.junit.jupiter.api.Assumptions.assumeTrue;

/**
 * Tests du cache de runtime C précompilé ({@code libmispl_runtime.a}).
 */
class RuntimeCacheTest {

    @Test
    void buildsCachesRebuildsAndSeparatesOptLevels(@TempDir Path cacheDir) {
        CompilerTestSupport.assumeTools();
        Toolchain toolchain = new Toolchain(null, null, null);
        assumeTrue(toolchain.resolveArchiver() != null, "llvm-ar ou ar requis");
        BuildReporter reporter = new BuildReporter(false, true);
        TargetInfo target = TargetInfo.host();

        RuntimeCache.CachedRuntime first = RuntimeCache.getOrBuild(
                toolchain, target, "0", cacheDir.toString(), false, reporter);
        assertNotNull(first);
        assertFalse(first.cacheHit(), "La première construction doit remplir le cache");
        assertTrue(Files.isRegularFile(first.archive()), "Archive manquante : " + first.archive());

        RuntimeCache.CachedRuntime second = RuntimeCache.getOrBuild(
                toolchain, target, "0", cacheDir.toString(), false, reporter);
        assertNotNull(second);
        assertTrue(second.cacheHit(), "La deuxième invocation doit réutiliser le cache");
        assertEquals(first.key(), second.key());
        assertEquals(first.archive(), second.archive());

        RuntimeCache.CachedRuntime rebuilt = RuntimeCache.getOrBuild(
                toolchain, target, "0", cacheDir.toString(), true, reporter);
        assertNotNull(rebuilt);
        assertFalse(rebuilt.cacheHit(), "forceRebuild doit régénérer l'archive");
        assertEquals(first.key(), rebuilt.key());

        RuntimeCache.CachedRuntime opt2 = RuntimeCache.getOrBuild(
                toolchain, target, "2", cacheDir.toString(), false, reporter);
        assertNotNull(opt2);
        assertFalse(opt2.cacheHit());
        assertNotEquals(first.key(), opt2.key(), "Des niveaux -O distincts doivent utiliser des clés distinctes");
    }

    @Test
    @EnabledOnOs(OS.LINUX)
    void archiveLinkKeepsSocketConstructorAndSupportsNoCacheFallback(@TempDir Path dir) throws Exception {
        CompilerTestSupport.assumeTools();
        Path cacheDir = dir.resolve("cache");
        String src = """
                A := SocketResolve("127.0.0.1");
                Message("resolve=" + Len(A) + ":" + A[0]);
                Message("sha=" + Sha256("abc"));
                RETURN 42;
                """;

        CompilerTestSupport.RunResult withCache = CompilerTestSupport.compileAndRun(
                src, List.of(), List.of(),
                List.of("--runtime-cache-dir", cacheDir.toString(), "-O0"));
        assertEquals(0, withCache.exitCode(), withCache.output());
        assertTrue(withCache.output().contains("resolve=1:127.0.0.1"), withCache.output());
        assertTrue(withCache.output().contains("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"),
                withCache.output());
        assertTrue(withCache.output().contains("42"), withCache.output());

        CompilerTestSupport.RunResult noCache = CompilerTestSupport.compileAndRun(
                src, List.of(), List.of(),
                List.of("--no-runtime-cache", "-O0"));
        assertEquals(0, noCache.exitCode(), noCache.output());
        assertTrue(noCache.output().contains("resolve=1:127.0.0.1"), noCache.output());
    }
}
