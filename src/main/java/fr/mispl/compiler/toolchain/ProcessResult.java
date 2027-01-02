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

import java.util.List;

/**
 * Résultat de l'exécution d'un processus externe (clang, llvm-as, ...).
 *
 * @param exitCode code de sortie (ou -1 en cas de timeout)
 * @param output   sortie standard et erreur fusionnées
 * @param command  commande complète exécutée (journalisation)
 * @param timedOut vrai si le processus a dû être détruit après délai
 */
public record ProcessResult(int exitCode, String output, List<String> command, boolean timedOut) {

    public boolean success() {
        return exitCode == 0 && !timedOut;
    }
}
