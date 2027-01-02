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

import java.util.Locale;

/**
 * Type de sortie demandé au compilateur.
 */
public enum EmitMode {
    /** Exécutable natif lié (ELF ou EXE selon la cible). */
    EXE,
    /** Fichier assembleur texte (.s). */
    ASM,
    /** Objet relocatable (.o/.obj). */
    OBJ,
    /** Bitcode LLVM (.bc), via llvm-as. */
    BC,
    /** LLVM IR textuel (.ll). */
    IR,
    /** Analyse syntaxique seule, aucune génération. */
    PARSE;

    public static EmitMode parse(String raw) {
        if (raw == null || raw.isBlank()) {
            return EXE;
        }
        return switch (raw.trim().toLowerCase(Locale.ROOT).replace('-', '_')) {
            case "exe", "executable", "bin", "binary" -> EXE;
            case "asm", "assembly", "assembler", "s" -> ASM;
            case "obj", "object", "o" -> OBJ;
            case "bc", "bitcode" -> BC;
            case "ir", "ll", "llvm", "llvm_ir" -> IR;
            case "parse", "parse_only", "syntax", "check" -> PARSE;
            default -> throw new IllegalArgumentException(
                    "Mode de génération inconnu : '" + raw
                            + "' (attendu : exe, asm, obj, bc, ir ou parse)");
        };
    }

    /** Suffixe de fichier par défaut pour ce mode et cette cible. */
    public String defaultSuffix(TargetInfo target) {
        return switch (this) {
            case EXE -> target.exeSuffix();
            case ASM -> target.asmSuffix();
            case OBJ -> target.objSuffix();
            case BC -> ".bc";
            case IR -> ".ll";
            case PARSE -> "";
        };
    }
}
