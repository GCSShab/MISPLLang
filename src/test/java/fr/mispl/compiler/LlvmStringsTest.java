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
