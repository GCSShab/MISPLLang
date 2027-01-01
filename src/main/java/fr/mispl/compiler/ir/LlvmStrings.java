package fr.mispl.compiler.ir;

import java.nio.charset.StandardCharsets;

/**
 * Outils de conversion entre les chaînes MISPL (telles que capturées par
 * ANTLR) et les littéraux chaînes du langage intermédiaire LLVM.
 *
 * <p>Deux responsabilités :</p>
 * <ul>
 *   <li>{@link #decodeMispl(String)} : transforme le texte brut d'un token
 *       {@code STRING_LITERAL} en valeur Java (suppression des guillemets
 *       externes, dé-doublement des {@code ""}). Les antislashs sont
 *       littéraux en MISPL (cf. grammaire).</li>
 *   <li>{@link #toLlvmBytes(String)} : produit le contenu d'un littéral
 *       {@code c"..."} LLVM en échappant proprement les octets non imprimables,
 *       les guillemets et les antislashs, avec un NUL terminal.</li>
 * </ul>
 */
public final class LlvmStrings {

    private LlvmStrings() {
    }

    /**
     * Décode un littéral chaîne MISPL.
     *
     * @param raw texte complet du token, guillemets ouvrants/fermants inclus
     * @return la chaîne Java représentée
     */
    public static String decodeMispl(String raw) {
        if (raw == null || raw.length() < 2) {
            return "";
        }
        // Supprime les guillemets externes.
        String body = raw.substring(1, raw.length() - 1);
        StringBuilder sb = new StringBuilder(body.length());
        for (int i = 0; i < body.length(); i++) {
            char c = body.charAt(i);
            if (c == '"' && i + 1 < body.length() && body.charAt(i + 1) == '"') {
                sb.append('"');
                i++; // saute le second guillemet
            } else {
                sb.append(c);
            }
        }
        return sb.toString();
    }

    /**
     * Encode une chaîne Java en littéral octets LLVM (sans le préfixe
     * {@code c"} ni le guillemet final), NUL terminal inclus.
     *
     * <p>La longueur du tableau LLVM à déclarer est
     * {@link #llvmByteLength(String)}.</p>
     */
    public static String toLlvmEscaped(String value) {
        byte[] bytes = (value == null ? "" : value).getBytes(StandardCharsets.UTF_8);
        StringBuilder out = new StringBuilder(bytes.length + 8);
        for (byte b : bytes) {
            appendEscaped(out, b & 0xFF);
        }
        appendEscaped(out, 0); // NUL terminal
        return out.toString();
    }

    /**
     * Nombre d'octets du tableau constant LLVM (chaîne UTF-8 + NUL).
     */
    public static int llvmByteLength(String value) {
        byte[] bytes = (value == null ? "" : value).getBytes(StandardCharsets.UTF_8);
        return bytes.length + 1;
    }

    private static void appendEscaped(StringBuilder out, int b) {
        if (b == '"') {
            out.append("\\22");
        } else if (b == '\\') {
            out.append("\\5C");
        } else if (b >= 0x20 && b < 0x7F) {
            out.append((char) b);
        } else {
            out.append('\\');
            String hex = Integer.toHexString(b).toUpperCase();
            if (hex.length() == 1) {
                out.append('0');
            }
            out.append(hex);
        }
    }
}
