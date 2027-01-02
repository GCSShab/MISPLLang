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

/**
 * Erreur de compilation MISPL. Peut provenir de l'analyse syntaxique, de la
 * génération IR, de la validation {@code llvm-as} ou de la chaîne Clang.
 *
 * <p>C'est une exception non vérifiée afin de pouvoir être levée depuis le
 * visitor ANTLR (dont les méthodes surchargées ne déclarent pas de
 * {@code throws}).</p>
 */
public class CompilerException extends RuntimeException {

    private final String stage;
    private final int exitCode;

    public CompilerException(String stage, String message) {
        this(stage, message, null, 1);
    }

    public CompilerException(String stage, String message, Throwable cause) {
        this(stage, message, cause, 1);
    }

    public CompilerException(String stage, String message, Throwable cause, int exitCode) {
        super(message, cause);
        this.stage = stage;
        this.exitCode = exitCode;
    }

    /** Étape du pipeline concernée (PARSE, IR, VERIFY, CLANG, IO, ...). */
    public String getStage() {
        return stage;
    }

    /** Code de sortie processus recommandé. */
    public int getExitCode() {
        return exitCode;
    }
}
