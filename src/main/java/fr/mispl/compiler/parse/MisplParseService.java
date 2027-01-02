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

package fr.mispl.compiler.parse;

import fr.mispl.compiler.CompilerException;
import fr.mispl.parser.MISPLLexer;
import fr.mispl.parser.MISPLParser;
import org.antlr.v4.runtime.BaseErrorListener;
import org.antlr.v4.runtime.CharStreams;
import org.antlr.v4.runtime.CommonTokenStream;
import org.antlr.v4.runtime.RecognitionException;
import org.antlr.v4.runtime.Recognizer;
import org.antlr.v4.runtime.atn.PredictionMode;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;

/**
 * Service d'analyse lexicale/syntaxique MISPL.
 *
 * <p>Applique le patron recommandé par le guide du projet : première passe
 * rapide en prédiction SLL, puis repli en LL complet si la première passe
 * remonte des erreurs. Les erreurs sont collectées proprement (pas de sortie
 * ANTLR sur la console) et transformées en {@link CompilerException}.</p>
 */
public final class MisplParseService {

    /** Une erreur syntaxique localisée. */
    public record SyntaxError(int line, int column, String message) {
        public String format() {
            return "  [ligne " + line + ":" + column + "] " + message;
        }
    }

    /** Résultat d'une analyse réussie. */
    public record ParseResult(MISPLParser.ScriptContext script, List<SyntaxError> errors) {
    }

    /**
     * Lit et analyse un fichier source MISPL.
     */
    public ParseResult parseFile(Path source) {
        String code;
        try {
            code = Files.readString(source, StandardCharsets.UTF_8);
        } catch (IOException e) {
            throw new CompilerException("IO",
                    "Lecture impossible du fichier source : " + source + " (" + e.getMessage() + ")", e);
        }
        return parse(code, source.toString());
    }

    /**
     * Analyse du code source fourni.
     *
     * @param code       texte MISPL
     * @param sourceName nom logique du source (messages d'erreur)
     */
    public ParseResult parse(String code, String sourceName) {
        List<SyntaxError> errors = new ArrayList<>();

        MISPLLexer lexer = new MISPLLexer(CharStreams.fromString(code, sourceName));
        lexer.removeErrorListeners();
        CollectingListener listener = new CollectingListener(errors);
        lexer.addErrorListener(listener);

        CommonTokenStream tokens = new CommonTokenStream(lexer);
        MISPLParser parser = new MISPLParser(tokens);
        parser.removeErrorListeners();
        parser.addErrorListener(listener);

        // 1re passe : SLL rapide.
        parser.getInterpreter().setPredictionMode(PredictionMode.SLL);
        MISPLParser.ScriptContext script = parser.script();

        // Repli LL complet si nécessaire.
        if (!errors.isEmpty()) {
            errors.clear();
            tokens.seek(0);
            parser.reset();
            parser.getInterpreter().setPredictionMode(PredictionMode.LL);
            script = parser.script();
        }

        if (!errors.isEmpty()) {
            StringBuilder sb = new StringBuilder();
            sb.append("Le source MISPL contient ").append(errors.size()).append(" erreur(s) syntaxique(s) :\n");
            int shown = 0;
            for (SyntaxError e : errors) {
                if (shown++ >= 50) {
                    sb.append("  ... et ").append(errors.size() - 50).append(" autre(s)\n");
                    break;
                }
                sb.append(e.format()).append('\n');
            }
            throw new CompilerException("PARSE", sb.toString().stripTrailing());
        }
        return new ParseResult(script, errors);
    }

    /** Listener ANTLR collectant les erreurs dans une liste. */
    private static final class CollectingListener extends BaseErrorListener {
        private final List<SyntaxError> errors;

        CollectingListener(List<SyntaxError> errors) {
            this.errors = errors;
        }

        @Override
        public void syntaxError(Recognizer<?, ?> recognizer, Object offendingSymbol,
                                int line, int charPositionInLine, String msg,
                                RecognitionException e) {
            errors.add(new SyntaxError(line, charPositionInLine + 1, msg));
        }
    }
}
