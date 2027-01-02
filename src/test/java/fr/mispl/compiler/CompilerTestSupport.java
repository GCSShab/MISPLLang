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

import fr.mispl.compiler.toolchain.ProcessResult;
import fr.mispl.compiler.toolchain.Toolchain;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;

import static org.junit.jupiter.api.Assumptions.assumeTrue;

/**
 * Utilitaires de test : compile un source MISPL (écrit dans un dossier
 * temporaire) avec la vraie chaîne llvm-as + clang, puis exécute le binaire
 * produit et capture sa sortie.
 */
final class CompilerTestSupport {

    private CompilerTestSupport() {
    }

    /** Résultat d'une compilation+exécution de test. */
    record RunResult(int exitCode, String output, Path executable, Path irFile,
                     CompilationResult compilation) {
    }

    static boolean toolsAvailable() {
        Toolchain toolchain = new Toolchain(null, null, null);
        boolean clang = toolchain.run(List.of(toolchain.clang(), "--version"), null, 20).success();
        boolean llvmAs = toolchain.run(List.of(toolchain.llvmAs(), "--version"), null, 20).success();
        return clang && llvmAs;
    }

    static void assumeTools() {
        assumeTrue(toolsAvailable(), "clang et llvm-as doivent être installés pour ce test bout-en-bout");
    }

    /** Compile et exécute un programme MISPL. */
    static RunResult compileAndRun(String misplSource, String... extraCliArgs) throws IOException {
        return compileAndRun(misplSource, List.of(), List.of(), List.of(extraCliArgs));
    }

    /**
     * Compile et exécute.
     *
     * @param source      code MISPL
     * @param ctx         valeurs {@code cle=valeur} transmises via --ctx
     * @param runArgs     arguments libres après le nom du binaire
     * @param extraCli    options supplémentaires du compilateur
     */
    static RunResult compileAndRun(String source, List<String> ctx, List<String> runArgs,
                                   List<String> extraCli) throws IOException {
        assumeTools();

        Path dir = Files.createTempDirectory("mispl-e2e-");
        Path mispl = dir.resolve("program.mispl");
        Files.writeString(mispl, source);
        Path executable = dir.resolve("program-bin");

        List<String> args = new ArrayList<>();
        args.add("-o");
        args.add(executable.toString());
        args.addAll(extraCli);
        args.add(mispl.toString());

        CliOptions options = CliOptions.parse(args.toArray(new String[0]));
        if (!options.parseErrors().isEmpty()) {
            throw new AssertionError("Options de test invalides : " + options.parseErrors());
        }

        Toolchain toolchain = new Toolchain(null, null, null);
        BuildReporter reporter = new BuildReporter(false, true);
        MisplCompiler compiler = new MisplCompiler(toolchain);
        CompilationResult result = compiler.compile(mispl, options, reporter);

        List<String> command = new ArrayList<>();
        command.add(result.artifact().toAbsolutePath().toString());
        for (String entry : ctx) {
            command.add("--ctx");
            command.add(entry);
        }
        if (runArgs != null) {
            command.addAll(runArgs);
        }

        ProcessResult run = toolchain.run(command, dir, 60);
        return new RunResult(run.exitCode(), run.output(), result.artifact(), result.irFile(), result);
    }

    /** Exécute un artefact déjà compilé et capture sa sortie. */
    static RunResult runArtifact(CompilationResult result, Path workDir, String... runArgs) {
        assumeTools();
        List<String> command = new ArrayList<>();
        command.add(result.artifact().toAbsolutePath().toString());
        for (String arg : runArgs) {
            command.add(arg);
        }
        Toolchain toolchain = new Toolchain(null, null, null);
        ProcessResult run = toolchain.run(command, workDir, 60);
        return new RunResult(run.exitCode(), run.output(), result.artifact(), result.irFile(), result);
    }

    /** Compile sans exécuter et retourne le résultat. */
    static CompilationResult compileOnly(String source, Path dir, String... extraCli) throws IOException {
        assumeTools();
        Files.createDirectories(dir);
        Path mispl = dir.resolve("program.mispl");
        Files.writeString(mispl, source);

        List<String> args = new ArrayList<>();
        args.add("-d");
        args.add(dir.toString());
        args.addAll(List.of(extraCli));
        args.add(mispl.toString());

        CliOptions options = CliOptions.parse(args.toArray(new String[0]));
        if (!options.parseErrors().isEmpty()) {
            throw new AssertionError("Options de test invalides : " + options.parseErrors());
        }
        Toolchain toolchain = new Toolchain(null, null, null);
        return new MisplCompiler(toolchain).compile(mispl, options, new BuildReporter(false, true));
    }
}
