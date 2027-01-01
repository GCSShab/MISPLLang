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
