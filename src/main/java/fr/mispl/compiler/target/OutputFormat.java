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
