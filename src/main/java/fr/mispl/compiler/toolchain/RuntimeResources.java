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

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.List;

/**
 * Extrait le runtime C embarqué ({@code runtime/mispl_runtime.c}), son SDK
 * public et les modules natifs vers un dossier temporaire afin que Clang
 * puisse les compiler et les lier.
 */
public final class RuntimeResources {

    private static final String RUNTIME_RESOURCE = "/runtime/mispl_runtime.c";
    private static final String SDK_RESOURCE = "/runtime/mispl_sdk.h";
    private static final String SOCKET_RESOURCE = "/runtime/modules/mispl_socket.c";

    private RuntimeResources() {
    }

    /** Ensemble des sources natives extraites dans un même dossier. */
    public record NativeBundle(Path directory, Path runtimeC, Path sdkHeader,
                               Path socketC) implements AutoCloseable {

        /** Sources C supplémentaires à compiler après le runtime. */
        public List<Path> moduleSources() {
            return List.of(socketC);
        }

        @Override
        public void close() {
            deleteQuietly(socketC);
            deleteQuietly(sdkHeader);
            deleteQuietly(runtimeC);
            try {
                Files.deleteIfExists(directory);
            } catch (IOException ignored) {
                // Le dossier temporaire sera nettoyé par le système.
            }
        }
    }

    /** Extrait le runtime, le SDK et les modules natifs dans un dossier commun. */
    public static NativeBundle extractBundle() {
        try {
            Path directory = Files.createTempDirectory("mispl-native-");
            Path runtimeC = extractResource(RUNTIME_RESOURCE, directory.resolve("mispl_runtime.c"));
            Path sdkHeader = extractResource(SDK_RESOURCE, directory.resolve("mispl_sdk.h"));
            Path socketC = extractResource(SOCKET_RESOURCE, directory.resolve("mispl_socket.c"));
            return new NativeBundle(directory, runtimeC, sdkHeader, socketC);
        } catch (IOException e) {
            throw new CompilerException("RUNTIME",
                    "Impossible d'extraire les ressources natives MISPL : " + e.getMessage(), e);
        }
    }

    private static Path extractResource(String resource, Path target) throws IOException {
        try (InputStream in = RuntimeResources.class.getResourceAsStream(resource)) {
            if (in == null) {
                throw new CompilerException("RUNTIME",
                        "Ressource native introuvable dans le classpath : " + resource);
            }
            Files.copy(in, target, StandardCopyOption.REPLACE_EXISTING);
            target.toFile().deleteOnExit();
            return target;
        }
    }

    private static void deleteQuietly(Path path) {
        if (path == null) return;
        try {
            Files.deleteIfExists(path);
        } catch (IOException ignored) {
            // Le nettoyage des fichiers temporaires n'est pas critique.
        }
    }
}
