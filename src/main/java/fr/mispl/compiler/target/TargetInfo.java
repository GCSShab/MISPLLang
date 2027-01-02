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

package fr.mispl.compiler.target;

import java.util.Locale;

/**
 * Description de la cible de compilation : triple LLVM/Clang et suffixes de
 * fichiers associés.
 *
 * @param triple     triple cible passé à LLVM et Clang
 * @param exeSuffix  suffixe de l'exécutable ({@code ""} pour ELF, {@code ".exe"} pour PE)
 * @param objSuffix  suffixe de l'objet relocatable
 * @param asmSuffix  suffixe du fichier d'assembleur
 * @param linkLibm   vrai s'il faut ajouter {@code -lm} à l'édition de liens
 * @param windows    vrai pour une cible Windows/PE
 */
public record TargetInfo(String triple,
                         String exeSuffix,
                         String objSuffix,
                         String asmSuffix,
                         boolean linkLibm,
                         boolean windows) {

    /**
     * Résout la cible effective à partir du format demandé et d'un triple
     * explicite optionnel ({@code --target}).
     */
    public static TargetInfo resolve(OutputFormat format, String explicitTriple) {
        if (explicitTriple != null && !explicitTriple.isBlank()) {
            String triple = explicitTriple.trim();
            String lower = triple.toLowerCase(Locale.ROOT);
            boolean windows = lower.contains("windows") || lower.contains("mingw") || lower.contains("msvc");
            boolean linux = lower.contains("linux");
            return new TargetInfo(
                    triple,
                    windows ? ".exe" : "",
                    windows ? ".obj" : ".o",
                    ".s",
                    linux,
                    windows);
        }

        String os = System.getProperty("os.name", "").toLowerCase(Locale.ROOT);
        String arch = System.getProperty("os.arch", "").toLowerCase(Locale.ROOT);
        String cpu = switch (arch) {
            case "amd64", "x86_64", "x64" -> "x86_64";
            case "aarch64", "arm64" -> "aarch64";
            case "arm" -> "arm";
            default -> "x86_64";
        };

        boolean hostWindows = os.contains("win");
        boolean hostMac = os.contains("mac") || os.contains("darwin");

        return switch (format == null ? OutputFormat.AUTO : format) {
            // Forme canonique LLVM/Clang 18 (l'ancien alias -w64-mingw32 est
            // normalisé vers -w64-windows-gnu, ce qui générerait un avertissement
            // de triple IR/Clang différent ; on utilise donc directement la forme
            // canonique dans le .ll ET sur la ligne clang).
            case EXE -> new TargetInfo(
                    cpu + "-w64-windows-gnu", ".exe", ".obj", ".s", false, true);
            case ELF -> new TargetInfo(
                    cpu + "-pc-linux-gnu", "", ".o", ".s", true, false);
            case AUTO -> {
                if (hostWindows) {
                    yield new TargetInfo(cpu + "-pc-windows-gnu", ".exe", ".obj", ".s", false, true);
                } else if (hostMac) {
                    yield new TargetInfo(cpu + "-apple-darwin", "", ".o", ".s", false, false);
                } else {
                    yield new TargetInfo(cpu + "-pc-linux-gnu", "", ".o", ".s", true, false);
                }
            }
        };
    }

    /** Cible native de la machine (pratique pour les tests). */
    public static TargetInfo host() {
        return resolve(OutputFormat.AUTO, null);
    }
}
