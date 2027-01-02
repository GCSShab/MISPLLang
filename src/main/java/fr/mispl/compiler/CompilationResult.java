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

/**
 * Résultat d'une compilation réussie (ou d'une analyse seule).
 *
 * @param source   fichier source MISPL d'origine
 * @param mode     mode de génération utilisé
 * @param target   cible LLVM/Clang retenue
 * @param irFile   fichier LLVM IR (.ll), ou {@code null} en mode parse
 * @param artifact artefact final (exe/asm/obj/bc/ll), ou {@code null} en mode parse
 * @param irKept   vrai si le fichier IR a été conservé sur disque
 */
public record CompilationResult(Path source,
                                EmitMode mode,
                                TargetInfo target,
                                Path irFile,
                                Path artifact,
                                boolean irKept) {

    /** Description courte du produit pour les messages de succès. */
    public String describeArtifact() {
        if (mode == EmitMode.PARSE) {
            return "analyse syntaxique OK";
        }
        return switch (mode) {
            case IR -> "LLVM IR : " + artifact;
            case BC -> "bitcode LLVM : " + artifact;
            case ASM -> "assembleur : " + artifact;
            case OBJ -> "objet : " + artifact;
            case EXE -> "exécutable : " + artifact;
            case PARSE -> "analyse syntaxique OK";
        };
    }
}
