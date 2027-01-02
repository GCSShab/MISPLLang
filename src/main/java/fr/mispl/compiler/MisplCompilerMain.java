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

import fr.mispl.compiler.parse.CorpusValidator;
import fr.mispl.compiler.target.TargetInfo;
import fr.mispl.compiler.toolchain.Toolchain;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;

/**
 * Point d'entrée en ligne de commande du compilateur MISPLLang.
 *
 * <p>Orchestre le parsing des options, la vérification de la chaîne
 * LLVM/Clang, la compilation de chaque source, puis l'exécution optionnelle
 * des binaires produits.</p>
 *
 * <pre>{@code
 * java -jar MISPLLang-1.0.0.jar [options] fichier.mispl ...
 * }</pre>
 */
public final class MisplCompilerMain {

    /** Code de sortie utilisé quand un outil externe est indisponible. */
    public static final int EXIT_TOOLCHAIN = 127;
    /** Code de sortie en cas d'arguments invalides. */
    public static final int EXIT_USAGE = 2;

    private MisplCompilerMain() {
    }

    public static void main(String[] args) {
        System.exit(run(args));
    }

    /**
     * Version testable de {@link #main(String[])} : retourne le code de sortie
     * au lieu d'appeler {@link System#exit(int)}.
     */
    public static int run(String[] args) {
        CliOptions options = CliOptions.parse(args);
        BuildReporter reporter = new BuildReporter(options.verbose(), options.quiet());

        if (options.helpRequested()) {
            System.out.println(CliOptions.helpText());
            return 0;
        }
        if (options.versionRequested()) {
            System.out.println("MISPLLang " + CliOptions.VERSION
                    + " (compilateur MISPL -> LLVM IR -> ELF/EXE)");
            return 0;
        }
        if (!options.parseErrors().isEmpty()) {
            for (String error : options.parseErrors()) {
                reporter.error("Erreur d'option : " + error);
            }
            reporter.error("Utilisez --help pour afficher l'aide complète.");
            return EXIT_USAGE;
        }

        // Mode de validation de corpus ------------------------------------------------
        if (options.parseAllDir() != null) {
            Path root = Paths.get(options.parseAllDir());
            if (!Files.isDirectory(root)) {
                reporter.error("Dossier introuvable pour --parse-all : " + root);
                return EXIT_USAGE;
            }
            try {
                return new CorpusValidator().validate(root, reporter);
            } catch (Exception e) {
                reporter.error("Erreur durant la validation du corpus : " + e.getMessage());
                if (options.verbose()) {
                    e.printStackTrace();
                }
                return 1;
            }
        }

        Toolchain toolchain = new Toolchain(
                options.clangPath(), options.llvmAsPath(), options.llcPath());

        // Les modes qui produisent du code ont besoin de clang/llvm-as.
        if (options.emitMode() != EmitMode.PARSE) {
            try {
                toolchain.checkAvailable();
            } catch (CompilerException e) {
                reporter.error("[" + e.getStage() + "] " + e.getMessage());
                return EXIT_TOOLCHAIN;
            }
        }

        MisplCompiler compiler = new MisplCompiler(toolchain);
        int failures = 0;
        CompilationResult lastResult = null;

        for (String input : options.inputs()) {
            Path source = Paths.get(input);
            if (!Files.isRegularFile(source)) {
                reporter.error("Fichier source introuvable ou illisible : " + source);
                failures++;
                continue;
            }

            try {
                CompilationResult result = compiler.compile(source, options, reporter);
                lastResult = result;
                if (!options.quiet()) {
                    reporter.info("✓ " + result.describeArtifact()
                            + (result.irKept() && result.irFile() != null && result.mode() != EmitMode.IR
                                ? "  [IR conservé : " + result.irFile() + "]"
                                : ""));
                }
            } catch (CompilerException e) {
                reporter.error("");
                reporter.error("✗ Échec de compilation de " + source + " — étape " + e.getStage());
                reporter.error(e.getMessage());
                if (options.verbose() && e.getCause() != null) {
                    e.getCause().printStackTrace();
                }
                failures++;
            } catch (RuntimeException e) {
                reporter.error("✗ Erreur interne du compilateur sur " + source + " : " + e);
                if (options.verbose()) {
                    e.printStackTrace();
                }
                failures++;
            }
        }

        if (failures > 0) {
            reporter.error("");
            reporter.error(failures + " source(s) en échec.");
            return 1;
        }

        // Exécution optionnelle du dernier binaire produit ---------------------------
        if (options.run()) {
            if (lastResult == null || lastResult.artifact() == null) {
                reporter.error("--run impossible : aucun exécutable produit.");
                return 1;
            }
            TargetInfo target = lastResult.target();
            if (target.windows() && !System.getProperty("os.name", "").toLowerCase().contains("win")) {
                reporter.error("--run impossible : la cible est Windows (.exe) mais l'hôte est "
                        + System.getProperty("os.name") + ". Compilez pour la cible hôte (--format auto/elf).");
                return EXIT_USAGE;
            }

            List<String> command = new ArrayList<>();
            command.add(lastResult.artifact().toAbsolutePath().toString());
            for (String ctx : options.ctxArgs()) {
                command.add("--ctx");
                command.add(ctx);
            }
            command.addAll(options.runArgs());

            reporter.verbose("Exécution : " + String.join(" ", command));
            int exitCode = toolchain.runInherited(command, lastResult.artifact().getParent());
            reporter.verbose("Code de sortie du programme : " + exitCode);
            return exitCode;
        }

        return 0;
    }
}
