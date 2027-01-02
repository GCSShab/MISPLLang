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

import java.nio.file.Path;
import java.nio.file.Paths;

/**
 * Chemins des fichiers manipulés par une compilation : le fichier IR
 * intermédiaire (.ll) et l'artefact final (exécutable, assembleur, objet,
 * bitcode ou IR lui-même).
 *
 * <p>Règles de nommage :</p>
 * <ul>
 *   <li>{@code -o} fixe exactement l'artefact final ;</li>
 *   <li>{@code -d/--output-dir} fixe le dossier de sortie (défaut : répertoire courant) ;</li>
 *   <li>sinon le nom de base du source est conservé avec le suffixe du mode/cible ;</li>
 *   <li>le .ll intermédiaire est dérivé de l'artefact (même base, extension
 *       {@code .ll}), sauf si {@code --ir} est fourni ;</li>
 *   <li>en mode {@code ir}, le .ll est l'artefact final.</li>
 * </ul>
 */
public final class OutputPaths {

    private final Path irFile;
    private final Path artifact;

    private OutputPaths(Path irFile, Path artifact) {
        this.irFile = irFile;
        this.artifact = artifact;
    }

    public Path irFile() {
        return irFile;
    }

    public Path artifact() {
        return artifact;
    }

    public static OutputPaths resolve(Path source, CliOptions options, TargetInfo target) {
        String baseName = stripMisplSuffix(source.getFileName().toString());
        Path currentDir = Paths.get("").toAbsolutePath();

        // Mode IR : le .ll est le produit final.
        if (options.emitMode() == EmitMode.IR) {
            Path ir = options.irFile() != null
                    ? Paths.get(options.irFile()).toAbsolutePath()
                    : options.outputFile() != null
                        ? Paths.get(options.outputFile()).toAbsolutePath()
                        : defaultInDir(options.outputDir(), currentDir, baseName + ".ll");
            return new OutputPaths(ir, ir);
        }

        // Artefact final.
        Path artifact;
        if (options.outputFile() != null) {
            artifact = Paths.get(options.outputFile()).toAbsolutePath();
        } else {
            String suffix = options.emitMode().defaultSuffix(target);
            artifact = defaultInDir(options.outputDir(), currentDir, baseName + suffix);
        }

        // IR intermédiaire.
        Path ir;
        if (options.irFile() != null) {
            ir = Paths.get(options.irFile()).toAbsolutePath();
        } else {
            ir = replaceExtension(artifact, ".ll");
        }
        return new OutputPaths(ir, artifact);
    }

    private static Path defaultInDir(String outputDir, Path currentDir, String fileName) {
        Path dir = outputDir != null ? Paths.get(outputDir).toAbsolutePath() : currentDir;
        return dir.resolve(fileName);
    }

    /** Remplace (ou ajoute) l'extension d'un fichier tout en conservant son dossier. */
    public static Path replaceExtension(Path file, String newExtension) {
        Path absolute = file.toAbsolutePath();
        Path parent = absolute.getParent();
        String fileName = absolute.getFileName().toString();
        int dot = fileName.lastIndexOf('.');
        String stem = dot > 0 ? fileName.substring(0, dot) : fileName;
        Path baseDir = parent != null ? parent : Paths.get("").toAbsolutePath();
        return baseDir.resolve(stem + newExtension);
    }

    /** Retire l'extension .mispl (insensible à la casse) d'un nom de fichier. */
    public static String stripMisplSuffix(String fileName) {
        if (fileName.toLowerCase(java.util.Locale.ROOT).endsWith(".mispl")) {
            return fileName.substring(0, fileName.length() - ".mispl".length());
        }
        int dot = fileName.lastIndexOf('.');
        return dot > 0 ? fileName.substring(0, dot) : fileName;
    }
}
