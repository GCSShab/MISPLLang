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

import java.io.PrintStream;
import java.util.List;

/**
 * Sortie de diagnostic du compilateur.
 *
 * <p>Par convention (comme clang/gcc), tous les messages de diagnostic
 * (information, commandes, avertissements, erreurs) sont écrits sur
 * {@code stderr}. La sortie standard {@code stdout} est réservée au LLVM IR
 * demandé avec {@code --print-ir} et à la sortie du programme compilé exécuté
 * via {@code --run}. Ainsi {@code --print-ir} reste exploitable par
 * redirection.</p>
 */
public final class BuildReporter {

    private final boolean verbose;
    private final boolean quiet;
    private final PrintStream out;
    private final PrintStream err;

    public BuildReporter(boolean verbose, boolean quiet) {
        this(verbose, quiet, System.out, System.err);
    }

    public BuildReporter(boolean verbose, boolean quiet, PrintStream out, PrintStream err) {
        this.verbose = verbose;
        this.quiet = quiet;
        this.out = out;
        this.err = err;
    }

    public boolean isVerbose() {
        return verbose;
    }

    public boolean isQuiet() {
        return quiet;
    }

    /** Sortie standard brute (IR imprimé). */
    public void raw(String text) {
        out.print(text);
        if (!text.endsWith("\n")) {
            out.println();
        }
    }

    public void info(String message) {
        if (!quiet) {
            err.println(message);
        }
    }

    public void verbose(String message) {
        if (verbose && !quiet) {
            err.println(message);
        }
    }

    public void command(List<String> command) {
        if (verbose && !quiet) {
            err.println("    $ " + String.join(" ", command));
        }
    }

    public void warn(String message) {
        if (!quiet) {
            err.println("Attention : " + message);
        }
    }

    public void error(String message) {
        err.println(message);
    }
}
