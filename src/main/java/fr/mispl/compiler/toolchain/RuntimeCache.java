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

import fr.mispl.compiler.BuildReporter;
import fr.mispl.compiler.CompilerException;
import fr.mispl.compiler.target.TargetInfo;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.HexFormat;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ConcurrentHashMap;

/**
 * Cache local du runtime C précompilé ({@code libmispl_runtime.a}).
 *
 * <p>Sans ce cache, chaque compilation d'exécutable recompile entièrement
 * {@code mispl_runtime.c} et {@code mispl_socket.c} (plus de 7 000 lignes de C).
 * La clé de cache combine l'empreinte SHA-256 des ressources natives embarquées,
 * le triple cible, le niveau d'optimisation et la version de {@code clang}.
 * L'archive est produite de façon atomique afin de rester sûre lors de builds
 * parallèles.</p>
 */
public final class RuntimeCache {

    /** Version logique du schéma de cache (à incrémenter si les flags C changent). */
    private static final String CACHE_SCHEMA_VERSION = "v1";

    private static final ConcurrentHashMap<String, Object> KEY_LOCKS = new ConcurrentHashMap<>();
    private static final ConcurrentHashMap<String, String> CLANG_VERSION_CACHE = new ConcurrentHashMap<>();

    private RuntimeCache() {
    }

    /** Résultat de résolution d'une archive précompilée. */
    public record CachedRuntime(Path archive, String key, boolean cacheHit) {
    }

    /**
     * Détermine le dossier de cache effectif : option explicite, variable
     * {@code MISPL_RUNTIME_CACHE_DIR}, répertoire de cache OS standard, puis
     * dossier temporaire système en dernier recours.
     */
    public static Path resolveCacheDirectory(String explicitDir) {
        if (explicitDir != null && !explicitDir.isBlank()) {
            return Paths.get(explicitDir.trim()).toAbsolutePath().normalize();
        }
        String envDir = System.getenv("MISPL_RUNTIME_CACHE_DIR");
        if (envDir != null && !envDir.isBlank()) {
            return Paths.get(envDir.trim()).toAbsolutePath().normalize();
        }
        String os = System.getProperty("os.name", "").toLowerCase(Locale.ROOT);
        if (os.contains("win")) {
            String localAppData = System.getenv("LOCALAPPDATA");
            if (localAppData != null && !localAppData.isBlank()) {
                return Paths.get(localAppData, "MISPLLang", "cache", "runtime").toAbsolutePath().normalize();
            }
        } else {
            String xdg = System.getenv("XDG_CACHE_HOME");
            if (xdg != null && !xdg.isBlank()) {
                return Paths.get(xdg, "mispllang", "runtime").toAbsolutePath().normalize();
            }
        }
        String home = System.getProperty("user.home");
        if (home != null && !home.isBlank()) {
            return Paths.get(home, ".cache", "mispllang", "runtime").toAbsolutePath().normalize();
        }
        return Paths.get(System.getProperty("java.io.tmpdir"), "mispllang-runtime-cache").toAbsolutePath().normalize();
    }

    /**
     * Retourne l'archive {@code libmispl_runtime.a} prête à être liée pour la
     * cible et le niveau d'optimisation demandés. Retourne {@code null} si aucun
     * archiveur ({@code llvm-ar} / {@code ar}) n'est disponible, permettant au
     * compilateur de se replier proprement sur la compilation directe des sources C.
     */
    public static CachedRuntime getOrBuild(Toolchain toolchain, TargetInfo target,
                                           String optLevel, String explicitCacheDir,
                                           boolean forceRebuild, BuildReporter reporter) {
        String archiver = toolchain.resolveArchiver();
        if (archiver == null) {
            reporter.verbose("Aucun archiveur (llvm-ar/ar) détecté : compilation directe du runtime C.");
            return null;
        }

        String bundleHash = RuntimeResources.bundleHash();
        String clangVersion = detectClangVersion(toolchain);
        String key = computeCacheKey(bundleHash, target.triple(), optLevel, clangVersion);
        Path cacheDir = resolveCacheDirectory(explicitCacheDir).resolve(key);
        Path archive = cacheDir.resolve("libmispl_runtime.a");

        Object lock = KEY_LOCKS.computeIfAbsent(key, ignored -> new Object());
        synchronized (lock) {
            if (!forceRebuild && isValidArchive(archive)) {
                reporter.verbose("Runtime précompilé (cache) : " + archive);
                return new CachedRuntime(archive, key, true);
            }

            try {
                Files.createDirectories(cacheDir);
            } catch (IOException e) {
                reporter.warn("Création du cache runtime impossible (" + cacheDir + ") : "
                        + e.getMessage() + " — compilation directe.");
                return null;
            }

            long start = System.nanoTime();
            reporter.verbose("Précompilation du runtime MISPL (" + target.triple()
                    + ", -O" + optLevel + ") -> " + archive);

            try (RuntimeResources.NativeBundle bundle = RuntimeResources.extractBundle()) {
                List<Path> objects = new ArrayList<>();

                Path runtimeObj = bundle.directory().resolve("mispl_runtime.o");
                ProcessResult runtimeRes = toolchain.compileObjectC(
                        bundle.runtimeC(), runtimeObj, optLevel, target);
                reporter.command(runtimeRes.command());
                if (!runtimeRes.success()) {
                    throw new CompilerException("RUNTIME",
                            "Échec de précompilation de mispl_runtime.c :\n" + runtimeRes.output());
                }
                objects.add(runtimeObj);

                for (Path moduleC : bundle.moduleSources()) {
                    String stem = moduleC.getFileName().toString().replaceFirst("\\.c$", "");
                    Path moduleObj = bundle.directory().resolve(stem + ".o");
                    ProcessResult modRes = toolchain.compileObjectC(
                            moduleC, moduleObj, optLevel, target);
                    reporter.command(modRes.command());
                    if (!modRes.success()) {
                        throw new CompilerException("RUNTIME",
                                "Échec de précompilation du module natif " + moduleC.getFileName()
                                        + " :\n" + modRes.output());
                    }
                    objects.add(moduleObj);
                }

                Path tempArchive = Files.createTempFile(cacheDir, "libmispl_runtime-", ".a.tmp");
                try {
                    // llvm-ar / ar exige que le fichier cible n'existe pas ou soit déjà une archive valide.
                    Files.deleteIfExists(tempArchive);
                    ProcessResult arRes = toolchain.createStaticArchive(archiver, tempArchive, objects);
                    reporter.command(arRes.command());
                    if (!arRes.success() || !isValidArchive(tempArchive)) {
                        throw new CompilerException("RUNTIME",
                                "Échec de création de l'archive statique avec " + archiver
                                        + " :\n" + arRes.output());
                    }
                    moveAtomically(tempArchive, archive);
                } finally {
                    deleteQuietly(tempArchive);
                    for (Path obj : objects) {
                        deleteQuietly(obj);
                    }
                }
            } catch (IOException e) {
                throw new CompilerException("RUNTIME",
                        "Impossible d'écrire l'archive runtime dans " + cacheDir + " : " + e.getMessage(), e);
            }

            long elapsedMs = (System.nanoTime() - start) / 1_000_000;
            reporter.verbose("Archive runtime précompilée en " + elapsedMs + " ms : " + archive);
            return new CachedRuntime(archive, key, false);
        }
    }

    private static String computeCacheKey(String bundleHash, String triple,
                                          String optLevel, String clangVersion) {
        String raw = CACHE_SCHEMA_VERSION + "\n"
                + bundleHash + "\n"
                + triple + "\n"
                + "O" + optLevel + "\n"
                + clangVersion;
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            byte[] digest = md.digest(raw.getBytes(StandardCharsets.UTF_8));
            return HexFormat.of().formatHex(digest).substring(0, 24);
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException("SHA-256 indisponible", e);
        }
    }

    private static String detectClangVersion(Toolchain toolchain) {
        return CLANG_VERSION_CACHE.computeIfAbsent(toolchain.clang(), clang -> {
            ProcessResult res = toolchain.run(List.of(clang, "--version"), null, 20);
            if (!res.success() || res.output().isBlank()) {
                return "unknown";
            }
            return res.output().lines().findFirst().orElse("unknown").trim();
        });
    }

    private static boolean isValidArchive(Path archive) {
        try {
            return Files.isRegularFile(archive) && Files.size(archive) > 8;
        } catch (IOException e) {
            return false;
        }
    }

    private static void moveAtomically(Path source, Path target) throws IOException {
        try {
            Files.move(source, target,
                    StandardCopyOption.REPLACE_EXISTING,
                    StandardCopyOption.ATOMIC_MOVE);
        } catch (AtomicMoveNotSupportedException e) {
            Files.move(source, target, StandardCopyOption.REPLACE_EXISTING);
        }
    }

    private static void deleteQuietly(Path path) {
        if (path == null) return;
        try {
            Files.deleteIfExists(path);
        } catch (IOException ignored) {
            // Nettoyage best-effort.
        }
    }
}
