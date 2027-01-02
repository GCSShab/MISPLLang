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

import fr.mispl.compiler.toolchain.Toolchain;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.condition.EnabledOnOs;
import org.junit.jupiter.api.condition.OS;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.attribute.PosixFilePermission;
import java.util.Set;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

/**
 * Vérifie le contrat central du compilateur : le passage par llvm-as est un
 * garde-fou. En cas d'échec du contrôle, clang/l'édition de liens ne doivent
 * pas être lancés et le fichier .ll doit rester sur disque pour diagnostic.
 */
@EnabledOnOs(OS.LINUX)
class LlvmAsGateTest {

    @Test
    void failedLlvmAsBlocksClangAndKeepsIr(@TempDir Path dir) throws Exception {
        // Faux llvm-as : --version OK (contrôle de présence), mais validation KO.
        Path fakeLlvmAs = dir.resolve("fake-llvm-as.sh");
        Files.writeString(fakeLlvmAs, """
                #!/bin/sh
                if [ "$1" = "--version" ]; then
                  echo "fake llvm-as version"
                  exit 0
                fi
                echo "fake llvm-as: invalid IR (ligne 42)" >&2
                exit 1
                """);
        Files.setPosixFilePermissions(fakeLlvmAs, Set.of(
                PosixFilePermission.OWNER_READ, PosixFilePermission.OWNER_WRITE,
                PosixFilePermission.OWNER_EXECUTE));

        Path source = dir.resolve("prog.mispl");
        Files.writeString(source, "RETURN 1;\n");
        Path executable = dir.resolve("prog-bin");

        CliOptions options = CliOptions.parse(new String[]{
                "--llvm-as", fakeLlvmAs.toString(),
                "-o", executable.toString(),
                source.toString()
        });
        assertTrue(options.parseErrors().isEmpty(), () -> options.parseErrors().toString());

        Toolchain toolchain = new Toolchain(null, fakeLlvmAs.toString(), null);
        MisplCompiler compiler = new MisplCompiler(toolchain);

        CompilerException error = null;
        try {
            compiler.compile(source, options, new BuildReporter(false, true));
        } catch (CompilerException e) {
            error = e;
        }

        assertTrue(error != null, "Une exception VERIFY était attendue");
        assertEquals("VERIFY", error.getStage());
        assertTrue(error.getMessage().contains("llvm-as"));
        assertTrue(error.getMessage().contains("ligne 42"));

        // Clang/link n'a pas dû produire d'exécutable.
        assertFalse(Files.exists(executable), "Aucun exécutable ne doit être produit si llvm-as échoue");

        // Le .ll intermédiaire est conservé même avec --delete-ir non passé (défaut : conservé).
        Path expectedIr = OutputPaths.replaceExtension(executable, ".ll");
        assertTrue(Files.exists(expectedIr), "Le fichier IR fautif doit être conservé : " + expectedIr);
    }
}
