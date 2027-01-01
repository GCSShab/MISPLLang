package fr.mispl.compiler.parse;

import fr.mispl.compiler.BuildReporter;
import fr.mispl.compiler.CompilerException;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.stream.Stream;

/**
 * Mode maintenance : analyse syntaxiquement tous les fichiers {@code .mispl}
 * d'un dossier (récursivement) et produit un bilan. Utile pour vérifier la
 * conformité de la grammaire sur un corpus réel (les 4 302 scripts du projet).
 */
public final class CorpusValidator {

    private final MisplParseService parseService = new MisplParseService();

    /**
     * @return 0 si tous les fichiers sont valides, 1 sinon
     */
    public int validate(Path root, BuildReporter reporter) throws IOException {
        List<Path> files = new ArrayList<>();
        try (Stream<Path> walk = Files.walk(root)) {
            walk.filter(Files::isRegularFile)
                    .filter(p -> p.getFileName().toString().toLowerCase(Locale.ROOT).endsWith(".mispl"))
                    .sorted()
                    .forEach(files::add);
        }

        if (files.isEmpty()) {
            reporter.warn("Aucun fichier .mispl trouvé sous " + root);
            return 1;
        }

        int ok = 0;
        List<String> failures = new ArrayList<>();
        for (Path file : files) {
            try {
                parseService.parseFile(file);
                ok++;
            } catch (CompilerException e) {
                failures.add(file + "\n" + indent(e.getMessage()));
            }
        }

        reporter.info("Analyse de " + files.size() + " fichier(s) MISPL sous " + root);
        reporter.info("  Réussis : " + ok);
        reporter.info("  Échecs  : " + failures.size());

        int shown = 0;
        for (String failure : failures) {
            if (shown++ >= 50) {
                reporter.error("... " + (failures.size() - 50) + " autre(s) échec(s) non affiché(s)");
                break;
            }
            reporter.error("ÉCHEC : " + failure);
        }

        return failures.isEmpty() ? 0 : 1;
    }

    private static String indent(String text) {
        StringBuilder sb = new StringBuilder();
        for (String line : text.strip().split("\n")) {
            sb.append("    ").append(line).append('\n');
        }
        return sb.toString().stripTrailing();
    }
}
