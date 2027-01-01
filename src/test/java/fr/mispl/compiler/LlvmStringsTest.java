package fr.mispl.compiler;

import fr.mispl.compiler.ir.LlvmStrings;
import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

class LlvmStringsTest {

    @Test
    void decodeSimpleString() {
        assertEquals("Bonjour", LlvmStrings.decodeMispl("\"Bonjour\""));
    }

    @Test
    void decodeDoubledQuotes() {
        // "a""b" en MISPL représente a"b
        assertEquals("a\"b", LlvmStrings.decodeMispl("\"a\"\"b\""));
    }

    @Test
    void decodeEmptyString() {
        assertEquals("", LlvmStrings.decodeMispl("\"\""));
    }

    @Test
    void backslashIsLiteral() {
        // Les antislashs sont littéraux en MISPL (chemins Windows).
        assertEquals("C:\\temp\\f.txt",
                LlvmStrings.decodeMispl("\"C:\\temp\\f.txt\""));
    }

    @Test
    void encodeAsciiTerminatedByNul() {
        String escaped = LlvmStrings.toLlvmEscaped("AB");
        assertEquals("AB\\00", escaped);
        assertEquals(3, LlvmStrings.llvmByteLength("AB"));
    }

    @Test
    void encodeQuotesAndBackslashAsHex() {
        String escaped = LlvmStrings.toLlvmEscaped("\"\\");
        assertTrue(escaped.contains("\\22"), escaped);
        assertTrue(escaped.contains("\\5C"), escaped);
        assertTrue(escaped.endsWith("\\00"));
    }

    @Test
    void encodeUtf8Multibyte() {
        // "é" = C3 A9 en UTF-8, puis NUL => 3 octets.
        assertEquals(3, LlvmStrings.llvmByteLength("é"));
        String escaped = LlvmStrings.toLlvmEscaped("é");
        assertTrue(escaped.contains("\\C3"), escaped);
        assertTrue(escaped.contains("\\A9"), escaped);
    }

    @Test
    void encodeNewlineAsHex() {
        String escaped = LlvmStrings.toLlvmEscaped("a\nb");
        assertTrue(escaped.contains("\\0A"), escaped);
    }
}
