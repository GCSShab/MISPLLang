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
import fr.mispl.compiler.target.TargetInfo;
import fr.mispl.compiler.toolchain.ProcessResult;
import fr.mispl.compiler.toolchain.RuntimeCache;
import fr.mispl.compiler.toolchain.RuntimeResources;
import fr.mispl.compiler.toolchain.Toolchain;
import fr.mispl.parser.MISPLParser;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

/**
 * Façade unique du compilateur MISPL.
 *
 * <p>Pipeline :</p>
 * <pre>
 *   source .mispl
 *      └─ ANTLR (SLL + repli LL) ──► arbre syntaxique
 *           └─ MisplIrVisitor ─────► LLVM IR textuel (.ll)
 *                └─ llvm-as ───────► contrôle de cohérence (bitcode)
 *                     └─ clang ─────► .s / .o / exécutable + runtime C
 * </pre>
 *
 * <p>En mode exécutable, le runtime dynamique {@code mispl_runtime.c} est
 * compilé et lié automatiquement avec le IR généré.</p>
 */
public final class MisplCompiler {

    private final Toolchain toolchain;
    private final MisplParseService parseService = new MisplParseService();

    public MisplCompiler(Toolchain toolchain) {
        this.toolchain = toolchain;
    }

    /**
     * Compile un fichier source selon les options fournies.
     *
     * @throws CompilerException à chaque étape en cas d'échec
     */
    public CompilationResult compile(Path source, CliOptions options, BuildReporter reporter) {
        long start = System.nanoTime();

        // 1) Analyse syntaxique ------------------------------------------------
        reporter.info("Analyse syntaxique de " + source.getFileName() + " ...");
        MisplParseService.ParseResult parsed = parseService.parseFile(source);
        MISPLParser.ScriptContext script = parsed.script();

        if (options.emitMode() == EmitMode.PARSE) {
            reporter.info("Analyse syntaxique réussie (" + countStatements(script) + " instruction(s) de premier niveau).");
            return new CompilationResult(source, EmitMode.PARSE,
                    TargetInfo.resolve(options.format(), options.targetTriple()),
                    null, null, false);
        }

        // 2) Génération IR -----------------------------------------------------
        TargetInfo target = TargetInfo.resolve(options.format(), options.targetTriple());
        reporter.verbose("Cible : triple=" + target.triple()
                + ", format=" + options.format()
                + (options.targetTriple() != null ? " (triple explicite)" : ""));

        MisplIrVisitor visitor = new MisplIrVisitor(
                source.getFileName().toString(),
                target.triple(),
                source.toAbsolutePath().normalize());
        visitor.setWarningListener(reporter::warn);
        String ir = visitor.compile(script);

        if (options.printIr()) {
            reporter.raw(ir);
        }

        // 3) Écriture du .ll ---------------------------------------------------
        OutputPaths paths = OutputPaths.resolve(source, options, target);
        writeString(paths.irFile(), ir);
        reporter.verbose("LLVM IR écrit : " + paths.irFile() + " (" + ir.length() + " caractères)");

        // 4) Contrôle llvm-as + émission --------------------------------------
        Path artifact = paths.artifact();
        EmitMode mode = options.emitMode();

        switch (mode) {
            case IR -> reporter.verbose("Mode IR : aucune compilation Clang.");

            case BC -> {
                // llvm-as produit le bitcode final : c'est aussi le contrôle.
                Path bitcode = artifact;
                ensureParent(bitcode);
                ProcessResult result = toolchain.verifyIr(paths.irFile(), bitcode);
                reporter.command(result.command());
                if (!result.success()) {
                    throw llvmAsFailure(paths.irFile(), result);
                }
                reporter.verbose("Bitcode LLVM produit et validé : " + bitcode);
            }

            case ASM -> {
                verifyIfEnabled(options, reporter, paths.irFile());
                ensureParent(artifact);
                ProcessResult result = toolchain.emitAssembly(
                        paths.irFile(), artifact, options.optLevel(), target, options.clangArgs());
                reporter.command(result.command());
                if (!result.success()) {
                    throw clangFailure("l'assembleur", paths.irFile(), result, null);
                }
                reporter.verbose("Assembleur généré avec clang -S " + opt(options) + ".");
            }

            case OBJ -> {
                verifyIfEnabled(options, reporter, paths.irFile());
                ensureParent(artifact);
                ProcessResult result = toolchain.emitObject(
                        paths.irFile(), artifact, options.optLevel(), target, options.clangArgs());
                reporter.command(result.command());
                if (!result.success()) {
                    throw clangFailure("l'objet relocatable", paths.irFile(), result, null);
                }
                reporter.verbose("Objet généré avec clang -c " + opt(options) + ".");
            }

            case EXE -> {
                verifyIfEnabled(options, reporter, paths.irFile());
                ensureParent(artifact);
                String windowsHint = target.windows()
                        ? "Pour produire un .exe Windows depuis Linux, installez une chaîne "
                          + "MinGW-w64 (par exemple : sudo apt install gcc-mingw-w64-x86-64) "
                          + "ou lancez le compilateur sur Windows. La génération d'assembleur "
                          + "(--emit asm) et d'objet (--emit obj) Windows fonctionne sans."
                        : null;

                RuntimeCache.CachedRuntime cached = options.useRuntimeCache()
                        ? RuntimeCache.getOrBuild(toolchain, target, options.optLevel(),
                                options.runtimeCacheDir(), options.rebuildRuntime(), reporter)
                        : null;

                if (cached != null) {
                    ProcessResult result = toolchain.linkWithArchive(
                            paths.irFile(), cached.archive(),
                            artifact, options.optLevel(), target, options.clangArgs());
                    reporter.command(result.command());
                    if (!result.success()) {
                        throw clangFailure("l'édition de liens", paths.irFile(), result, windowsHint);
                    }
                    reporter.verbose("Exécutable lié avec clang " + opt(options)
                            + " + runtime précompilé (" + (cached.cacheHit() ? "cache" : "reconstruit") + ").");
                } else {
                    RuntimeResources.NativeBundle nativeBundle = RuntimeResources.extractBundle();
                    reporter.verbose("Runtime C extrait : " + nativeBundle.runtimeC()
                            + " (modules : " + nativeBundle.moduleSources().size() + ")");
                    try {
                        ProcessResult result = toolchain.linkExecutable(
                                paths.irFile(), nativeBundle.runtimeC(), nativeBundle.moduleSources(),
                                artifact, options.optLevel(), target, options.clangArgs());
                        reporter.command(result.command());
                        if (!result.success()) {
                            throw clangFailure("l'édition de liens", paths.irFile(), result, windowsHint);
                        }
                    } finally {
                        nativeBundle.close();
                    }
                    reporter.verbose("Exécutable lié avec clang " + opt(options) + " + runtime MISPL (sources C).");
                }
            }

            case PARSE -> throw new IllegalStateException("Le mode PARSE est traité en amont.");
        }

        // 5) Nettoyage éventuel du .ll ----------------------------------------
        boolean irKept = options.keepIr() || mode == EmitMode.IR;
        if (!irKept) {
            deleteQuietly(paths.irFile());
            reporter.verbose("Fichier intermédiaire supprimé : " + paths.irFile());
        }

        long elapsedMs = (System.nanoTime() - start) / 1_000_000;
        reporter.verbose("Compilation terminée en " + elapsedMs + " ms.");

        return new CompilationResult(source, mode, target, paths.irFile(), artifact, irKept);
    }

    // ==================================================================
    // Étapes de vérification / helpers
    // ==================================================================

    private void verifyIfEnabled(CliOptions options, BuildReporter reporter, Path irFile) {
        if (!options.verify()) {
            reporter.warn("Contrôle llvm-as désactivé (--no-verify) ; le IR pourrait être invalide.");
            return;
        }
        Path tempBitcode;
        try {
            tempBitcode = Files.createTempFile("mispl-verify-", ".bc");
        } catch (IOException e) {
            throw new CompilerException("VERIFY",
                    "Impossible de créer le bitcode temporaire de vérification : " + e.getMessage(), e);
        }
        try {
            ProcessResult result = toolchain.verifyIr(irFile, tempBitcode);
            reporter.command(result.command());
            if (!result.success()) {
                throw llvmAsFailure(irFile, result);
            }
            reporter.verbose("Contrôle llvm-as réussi : IR valide.");
        } finally {
            deleteQuietly(tempBitcode);
        }
    }

    private static CompilerException llvmAsFailure(Path irFile, ProcessResult result) {
        String message = "Le contrôle de cohérence LLVM (llvm-as) a échoué.\n"
                + "Le fichier IR intermédiaire a été conservé : " + irFile + "\n\n"
                + "Sortie llvm-as :\n" + indent(result.output());
        return new CompilerException("VERIFY", message);
    }

    private static CompilerException clangFailure(String stage, Path irFile,
                                                  ProcessResult result, String hint) {
        String message = "La génération " + stage + " avec clang a échoué.\n"
                + "Fichier IR : " + irFile + "\n"
                + "Commande : " + String.join(" ", result.command()) + "\n\n"
                + "Sortie clang :\n" + indent(result.output())
                + (hint != null ? "\nConseil : " + hint : "");
        return new CompilerException("CLANG", message);
    }

    private static String opt(CliOptions options) {
        return "-O" + options.optLevel();
    }

    private static String indent(String text) {
        if (text == null || text.isBlank()) {
            return "  (aucune sortie)";
        }
        StringBuilder sb = new StringBuilder();
        for (String line : text.stripTrailing().split("\n")) {
            sb.append("  ").append(line).append('\n');
        }
        return sb.toString().stripTrailing();
    }

    private static void writeString(Path file, String content) {
        try {
            ensureParent(file);
            Files.writeString(file, content, StandardCharsets.UTF_8);
        } catch (IOException e) {
            throw new CompilerException("IO",
                    "Écriture impossible du fichier : " + file + " (" + e.getMessage() + ")", e);
        }
    }

    private static void ensureParent(Path file) {
        Path parent = file.toAbsolutePath().getParent();
        if (parent != null) {
            try {
                Files.createDirectories(parent);
            } catch (IOException e) {
                throw new CompilerException("IO",
                        "Création du dossier impossible : " + parent + " (" + e.getMessage() + ")", e);
            }
        }
    }

    private static void deleteQuietly(Path path) {
        if (path == null) {
            return;
        }
        try {
            Files.deleteIfExists(path);
        } catch (IOException ignored) {
            // Un échec de nettoyage ne doit pas masquer un succès de compilation.
        }
    }

    private static int countStatements(MISPLParser.ScriptContext script) {
        return script.statement() == null ? 0 : script.statement().size();
    }
}
