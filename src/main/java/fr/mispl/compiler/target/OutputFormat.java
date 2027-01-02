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

/**
 * Format de sortie souhaité.
 * <ul>
 *   <li>{@link #AUTO} : détecte le système hôte (ELF sur Linux, EXE/PE sur Windows).</li>
 *   <li>{@link #ELF} : force un exécutable/objet ELF (Linux).</li>
 *   <li>{@link #EXE} : force une cible Windows PE (.exe/.obj), via la cross-compilation Clang.</li>
 * </ul>
 */
public enum OutputFormat {
    AUTO,
    ELF,
    EXE;

    public static OutputFormat parse(String raw) {
        if (raw == null || raw.isBlank()) {
            return AUTO;
        }
        return switch (raw.trim().toLowerCase(java.util.Locale.ROOT)) {
            case "auto", "automatic", "host" -> AUTO;
            case "elf", "linux", "unix" -> ELF;
            case "exe", "pe", "windows", "win32", "win64" -> EXE;
            default -> throw new IllegalArgumentException(
                    "Format de sortie inconnu : '" + raw + "' (attendu : auto, elf ou exe)");
        };
    }
}
