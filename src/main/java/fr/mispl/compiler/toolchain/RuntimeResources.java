package fr.mispl.compiler.toolchain;

import fr.mispl.compiler.CompilerException;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;

/**
 * Extrait le runtime C embarqué ({@code runtime/mispl_runtime.c}) vers un
 * fichier temporaire afin que Clang puisse le compiler et le lier.
 */
public final class RuntimeResources {

    private static final String RESOURCE = "/runtime/mispl_runtime.c";

    private RuntimeResources() {
    }

    /**
     * Copie le runtime dans un fichier temporaire. Le fichier est marqué
     * {@code deleteOnExit} ; l'appelant peut aussi le supprimer explicitement
     * après l'édition de liens.
     */
    public static Path extractRuntimeC() {
        try (InputStream in = RuntimeResources.class.getResourceAsStream(RESOURCE)) {
            if (in == null) {
                throw new CompilerException("RUNTIME",
                        "Ressource introuvable dans le classpath : " + RESOURCE
                                + " (le fichier src/main/resources/runtime/mispl_runtime.c doit être embarqué).");
            }
            Path temp = Files.createTempFile("mispl_runtime_", ".c");
            Files.copy(in, temp, StandardCopyOption.REPLACE_EXISTING);
            temp.toFile().deleteOnExit();
            return temp;
        } catch (IOException e) {
            throw new CompilerException("RUNTIME",
                    "Impossible d'extraire le runtime MISPL : " + e.getMessage(), e);
        }
    }
}
