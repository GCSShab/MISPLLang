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
import fr.mispl.compiler.toolchain.ProcessResult;
import fr.mispl.compiler.toolchain.Toolchain;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.condition.EnabledIfSystemProperty;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.stream.Stream;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;
import static org.junit.jupiter.api.Assumptions.assumeTrue;

/**
 * Test de non-régression sur le corpus réel de scripts MISPL :
 * chaque fichier doit être parsé puis abaissé en IR sans exception.
 *
 * <p>Le corpus fourni dans ce dépôt contient actuellement 3 800 fichiers.
 * L'assertion fonctionnelle parcourt tous les fichiers présents.</p>
 *
 * <p>La vérification optionnelle de validité LLVM (llvm-as sur la totalité
 * des IR) est activée avec {@code -Dmispl.verify.corpus=true} :</p>
 * <pre>{@code
 * mvn test -Dtest=CorpusCodegenTest#everyGeneratedIrPassesLlvmAs -Dmispl.verify.corpus=true
 * }</pre>
 */
class CorpusCodegenTest {

    private static Path locateExamples() {
        Path p = Paths.get("examples");
        if (Files.isDirectory(p)) {
            return p;
        }
        Path up = Paths.get("..", "examples");
        if (Files.isDirectory(up)) {
            return up;
        }
        return null;
    }

    private List<Path> listMisplFiles(Path root) throws Exception {
        List<Path> files = new ArrayList<>();
        try (Stream<Path> walk = Files.walk(root)) {
            walk.filter(Files::isRegularFile)
                    .filter(f -> f.getFileName().toString().toLowerCase(Locale.ROOT).endsWith(".mispl"))
                    .sorted()
                    .forEach(files::add);
        }
        return files;
    }

    @Test
    void everyCorpusFileGeneratesIrWithoutError() throws Exception {
        Path examples = locateExamples();
        assumeTrue(examples != null, "Dossier examples/ absent, test corpus ignoré");

        List<Path> files = listMisplFiles(examples);
        assertTrue(files.size() >= 3800, "Le corpus devrait contenir au moins 3800 fichiers, trouvé " + files.size());

        MisplParseService parseService = new MisplParseService();
        List<String> failures = new ArrayList<>();
        int irCount = 0;

        for (Path file : files) {
            try {
                var parsed = parseService.parseFile(file);
                MisplIrVisitor visitor =
                        new MisplIrVisitor(file.getFileName().toString(), "x86_64-pc-linux-gnu");
                String ir = visitor.compile(parsed.script());
                if (ir == null || !ir.contains("define ptr @mispl_main")) {
                    failures.add(file.getFileName() + " : IR vide ou sans mispl_main");
                } else {
                    irCount++;
                }
            } catch (RuntimeException e) {
                failures.add(file.getFileName() + " : " + e.getClass().getSimpleName() + " " + e.getMessage());
            }
        }

        assertEquals(files.size(), irCount, "Tous les fichiers doivent produire un IR");
        assertTrue(failures.isEmpty(),
                () -> "Échecs de génération IR sur le corpus :\n" + String.join("\n",
                        failures.subList(0, Math.min(30, failures.size()))));
    }

    @Test
    @EnabledIfSystemProperty(named = "mispl.verify.corpus", matches = "true")
    void everyGeneratedIrPassesLlvmAs() throws Exception {
        Path examples = locateExamples();
        assumeTrue(examples != null, "Dossier examples/ absent");
        CompilerTestSupport.assumeTools();

        Path tempDir = Files.createTempDirectory("mispl-corpus-ir");
        List<Path> files = listMisplFiles(examples);
        MisplParseService parseService = new MisplParseService();
        Toolchain toolchain = new Toolchain(null, null, null);

        List<String> invalid = new ArrayList<>();
        for (Path file : files) {
            var parsed = parseService.parseFile(file);
            String ir = new MisplIrVisitor(file.getFileName().toString(), "x86_64-pc-linux-gnu")
                    .compile(parsed.script());
            Path ll = tempDir.resolve(file.getFileName().toString().replaceAll("(?i)\\.mispl$", ".ll"));
            Path bc = tempDir.resolve(ll.getFileName().toString().replace(".ll", ".bc"));
            Files.writeString(ll, ir);
            ProcessResult result = toolchain.verifyIr(ll, bc);
            if (!result.success()) {
                invalid.add(file.getFileName() + " -> " + result.output().lines().findFirst().orElse(""));
            }
        }
        assertTrue(invalid.isEmpty(),
                () -> "IR invalides pour llvm-as :\n" + String.join("\n",
                        invalid.subList(0, Math.min(30, invalid.size()))));
    }
}
