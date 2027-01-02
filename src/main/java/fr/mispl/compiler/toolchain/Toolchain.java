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

package fr.mispl.compiler.toolchain;

import fr.mispl.compiler.CompilerException;
import fr.mispl.compiler.target.TargetInfo;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.TimeUnit;

/**
 * Localisation et invocation des outils LLVM/Clang.
 *
 * <p>Les chemins sont résolus dans l'ordre : option explicite, variable
 * d'environnement dédiée ({@code MISPL_CLANG}, {@code MISPL_LLVM_AS},
 * {@code MISPL_LLC}), puis nom nu recherché sur le PATH.</p>
 */
public final class Toolchain {

    private final String clang;
    private final String llvmAs;
    private final String llc;

    public Toolchain(String clangPath, String llvmAsPath, String llcPath) {
        this.clang = resolve(clangPath, "MISPL_CLANG", "clang");
        this.llvmAs = resolve(llvmAsPath, "MISPL_LLVM_AS", "llvm-as");
        this.llc = resolve(llcPath, "MISPL_LLC", "llc");
    }

    private static String resolve(String explicit, String envVar, String fallback) {
        if (explicit != null && !explicit.isBlank()) {
            return explicit.trim();
        }
        String env = System.getenv(envVar);
        if (env != null && !env.isBlank()) {
            return env.trim();
        }
        return fallback;
    }

    public String clang() {
        return clang;
    }

    public String llvmAs() {
        return llvmAs;
    }

    public String llc() {
        return llc;
    }

    /**
     * Résout un archiveur statique ({@code MISPL_LLVM_AR}, {@code llvm-ar} à côté
     * de {@code llvm-as} ou sur le {@code PATH}, sinon {@code ar}). Retourne
     * {@code null} si aucun outil fonctionnel n'est disponible.
     */
    public String resolveArchiver() {
        String explicit = System.getenv("MISPL_LLVM_AR");
        if (explicit != null && !explicit.isBlank()) {
            String candidate = explicit.trim();
            if (run(List.of(candidate, "--version"), null, 15).success()) {
                return candidate;
            }
        }
        Path llvmAsPath = Path.of(llvmAs);
        Path parent = llvmAsPath.getParent();
        if (parent != null) {
            Path sibling = parent.resolve("llvm-ar");
            if (run(List.of(sibling.toString(), "--version"), null, 15).success()) {
                return sibling.toString();
            }
        }
        if (run(List.of("llvm-ar", "--version"), null, 15).success()) {
            return "llvm-ar";
        }
        if (run(List.of("ar", "--version"), null, 15).success()) {
            return "ar";
        }
        return null;
    }

    /** Compile une source C du runtime en fichier objet relocatable. */
    public ProcessResult compileObjectC(Path sourceC, Path objectFile,
                                        String optLevel, TargetInfo target) {
        List<String> command = new ArrayList<>();
        command.add(clang);
        command.add("-c");
        command.add(sourceC.toAbsolutePath().toString());
        command.add(optFlag(optLevel));
        command.add("-std=c11");
        command.add("--target=" + target.triple());
        if (!target.windows()) {
            command.add("-fPIC");
        }
        command.add("-I" + sourceC.toAbsolutePath().getParent().toString());
        command.add("-Wno-unused-function");
        command.add("-Wno-unused-variable");
        command.add("-Wno-unused-parameter");
        command.add("-Wno-unused-but-set-variable");
        command.add("-o");
        command.add(objectFile.toAbsolutePath().toString());
        return run(command, sourceC.getParent(), 300);
    }

    /** Crée une archive statique ({@code libmispl_runtime.a}) à partir de fichiers objets. */
    public ProcessResult createStaticArchive(String archiver, Path archiveFile, List<Path> objectFiles) {
        List<String> command = new ArrayList<>();
        command.add(archiver);
        command.add("rcs");
        command.add(archiveFile.toAbsolutePath().toString());
        for (Path obj : objectFiles) {
            command.add(obj.toAbsolutePath().toString());
        }
        return run(command, archiveFile.getParent(), 120);
    }

    /**
     * Lie le LLVM IR généré contre une archive runtime précompilée.
     *
     * <p>L'archive est entourée de {@code --whole-archive} / {@code --no-whole-archive}
     * (ou {@code -force_load} sous macOS) afin de conserver systématiquement les
     * constructeurs {@code __attribute__((constructor))} des modules embarqués
     * (tels que {@code mispl_socket.c}).</p>
     */
    public ProcessResult linkWithArchive(Path irFile, Path runtimeArchive, Path executable,
                                         String optLevel, TargetInfo target,
                                         List<String> extraArgs) {
        List<String> command = new ArrayList<>();
        command.add(clang);
        command.add(irFile.toAbsolutePath().toString());
        String tripleLower = target.triple().toLowerCase(java.util.Locale.ROOT);
        String archivePath = runtimeArchive.toAbsolutePath().toString();
        if (tripleLower.contains("darwin") || tripleLower.contains("apple")) {
            command.add("-Wl,-force_load," + archivePath);
        } else {
            command.add("-Wl,--whole-archive");
            command.add(archivePath);
            command.add("-Wl,--no-whole-archive");
        }
        command.add(optFlag(optLevel));
        command.add("--target=" + target.triple());
        if (target.linkLibm()) {
            command.add("-lm");
            command.add("-ldl");
            command.add("-rdynamic");
        }
        if (target.windows()) {
            command.add("-lws2_32");
            command.add("-lbcrypt");
        }
        command.add("-o");
        command.add(executable.toAbsolutePath().toString());
        command.addAll(extraArgs);
        return run(command, irFile.getParent(), 300);
    }

    /** Vérifie que clang et llvm-as sont joignables ; erreur explicite sinon. */
    public void checkAvailable() {
        checkTool(clang, "clang", "Installez LLVM/Clang (paquet clang) ou passez --clang <chemin>.");
        checkTool(llvmAs, "llvm-as", "Installez LLVM (paquet llvm) ou passez --llvm-as <chemin>.");
    }

    private void checkTool(String tool, String display, String hint) {
        ProcessResult result = run(List.of(tool, "--version"), null, 30);
        if (!result.success()) {
            throw new CompilerException("TOOLCHAIN",
                    "Impossible d'exécuter " + display + " ('" + tool + "').\n" + hint
                            + (result.output().isBlank() ? "" : "\nDétail : " + result.output().strip()));
        }
    }

    // ==================================================================
    // Opérations LLVM / Clang
    // ==================================================================

    /** Valide le IR textuel avec llvm-as en produisant un bitcode temporaire.
     * @param irFile
     * @param bitcodeFile
     * @return  */
    public ProcessResult verifyIr(Path irFile, Path bitcodeFile) {
        List<String> command = List.of(
                llvmAs, irFile.toAbsolutePath().toString(),
                "-o", bitcodeFile.toAbsolutePath().toString());
        return run(command, irFile.getParent(), 120);
    }

    /** Compile le .ll en assembleur via Clang (-S).
     * @param irFile
     * @param extraArgs
     * @param optLevel
     * @param asmFile
     * @param target
     * @return  */
    public ProcessResult emitAssembly(Path irFile, Path asmFile, String optLevel,
                                      TargetInfo target, List<String> extraArgs) {
        List<String> command = new ArrayList<>();
        command.add(clang);
        command.add(irFile.toAbsolutePath().toString());
        command.add("-S");
        command.add(optFlag(optLevel));
        command.add("--target=" + target.triple());
        command.add("-o");
        command.add(asmFile.toAbsolutePath().toString());
        command.addAll(extraArgs);
        return run(command, irFile.getParent(), 300);
    }

    /** Compile le .ll en objet relocatable via Clang (-c).
     * @param irFile
     * @param objectFile
     * @param optLevel
     * @param extraArgs
     * @param target
     * @return  */
    public ProcessResult emitObject(Path irFile, Path objectFile, String optLevel,
                                    TargetInfo target, List<String> extraArgs) {
        List<String> command = new ArrayList<>();
        command.add(clang);
        command.add(irFile.toAbsolutePath().toString());
        command.add("-c");
        command.add(optFlag(optLevel));
        command.add("--target=" + target.triple());
        command.add("-o");
        command.add(objectFile.toAbsolutePath().toString());
        command.addAll(extraArgs);
        return run(command, irFile.getParent(), 300);
    }

    /** Compile le .ll et le runtime C puis édite les liens en exécutable.
     * @param irFile
     * @param runtimeC
     * @param extraArgs
     * @param optLevel
     * @param executable
     * @param target
     * @return  */
    public ProcessResult linkExecutable(Path irFile, Path runtimeC, Path executable,
                                        String optLevel, TargetInfo target,
                                        List<String> extraArgs) {
        return linkExecutable(irFile, runtimeC, List.of(), executable,
                optLevel, target, extraArgs);
    }

    /** Compile le .ll, le runtime et les modules natifs puis édite les liens.
     * @param irFile
     * @param runtimeC
     * @param executable
     * @param nativeSources
     * @param optLevel
     * @param target
     * @param extraArgs
     * @return  */
    public ProcessResult linkExecutable(Path irFile, Path runtimeC,
                                        List<Path> nativeSources, Path executable,
                                        String optLevel, TargetInfo target,
                                        List<String> extraArgs) {
        List<String> command = new ArrayList<>();
        command.add(clang);
        command.add(irFile.toAbsolutePath().toString());
        command.add(runtimeC.toAbsolutePath().toString());
        for (Path nativeSource : nativeSources) {
            command.add(nativeSource.toAbsolutePath().toString());
        }
        command.add(optFlag(optLevel));
        command.add("-std=c11");
        command.add("--target=" + target.triple());
        // Le runtime C contient des helpers potentiellement non utilisés selon le script.
        command.add("-Wno-unused-function");
        command.add("-Wno-unused-variable");
        command.add("-Wno-unused-parameter");
        command.add("-Wno-unused-but-set-variable");
        if (target.linkLibm()) {
            command.add("-lm");
            command.add("-ldl");
            command.add("-rdynamic");
        }
        if (target.windows()) {
            command.add("-lws2_32");
            command.add("-lbcrypt");
        }
        command.add("-o");
        command.add(executable.toAbsolutePath().toString());
        // Les arguments utilisateur sont ajoutés en dernier (ex. bibliothèques -l...).
        command.addAll(extraArgs);
        return run(command, irFile.getParent(), 300);
    }

    private static String optFlag(String level) {
        return "-O" + level;
    }

    /**
     * Exécute un programme compilé en héritant des flux d'entrée/sortie.
     *
     * @param command
     * @param workDir
     * @return le code de sortie du programme
     */
    public int runInherited(List<String> command, Path workDir) {
        try {
            ProcessBuilder pb = new ProcessBuilder(command);
            if (workDir != null) {
                pb.directory(workDir.toFile());
            }
            pb.inheritIO();
            Process process = pb.start();
            return process.waitFor();
        } catch (IOException e) {
            throw new CompilerException("RUN",
                    "Impossible d'exécuter le programme : " + command.get(0) + " (" + e.getMessage() + ")", e);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            throw new CompilerException("RUN", "Exécution interrompue", e);
        }
    }

    // ==================================================================
    // Exécution générique avec capture
    // ==================================================================

    /** Exécute une commande et capture sa sortie fusionnée.
     * @param command
     * @param workDir
     * @param timeoutSeconds
     * @return  */
    public ProcessResult run(List<String> command, Path workDir, long timeoutSeconds) {
        ProcessBuilder pb = new ProcessBuilder(command);
        if (workDir != null) {
            pb.directory(workDir.toFile());
        }
        pb.redirectErrorStream(true);

        Process process;
        try {
            process = pb.start();
        } catch (IOException e) {
            return new ProcessResult(-1,
                    "Commande introuvable ou impossible à lancer : " + command.get(0)
                            + "\n(" + e.getMessage() + ")",
                    command, false);
        }

        StringBuilder output = new StringBuilder();
        Thread reader = new Thread(() -> {
            try (BufferedReader br = new BufferedReader(
                    new InputStreamReader(process.getInputStream(), StandardCharsets.UTF_8))) {
                String line;
                while ((line = br.readLine()) != null) {
                    synchronized (output) {
                        output.append(line).append('\n');
                    }
                }
            } catch (IOException ignored) {
                // Le processus a pu être détruit ; la sortie capturée reste exploitable.
            }
        }, "mispl-tool-reader");
        reader.setDaemon(true);
        reader.start();

        boolean finished;
        try {
            finished = process.waitFor(timeoutSeconds, TimeUnit.SECONDS);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            process.destroyForcibly();
            return new ProcessResult(-1, output.toString(), command, true);
        }

        if (!finished) {
            process.destroyForcibly();
            try {
                reader.join(2000);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
            return new ProcessResult(-1,
                    output + "\n[Délai d'exécution dépassé (" + timeoutSeconds + " s), processus détruit]",
                    command, true);
        }

        try {
            reader.join(2000);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
        return new ProcessResult(process.exitValue(), output.toString(), command, false);
    }
}
