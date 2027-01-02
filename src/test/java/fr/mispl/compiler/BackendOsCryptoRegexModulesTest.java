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

import fr.mispl.compiler.toolchain.ProcessResult;
import fr.mispl.compiler.toolchain.Toolchain;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.condition.EnabledOnOs;
import org.junit.jupiter.api.condition.OS;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.List;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;
import static org.junit.jupiter.api.Assumptions.assumeTrue;

/**
 * Tests d'intégration du socle backend OS/sécurité (env, args, exit, horloge,
 * SHA-256, HMAC-SHA-256, aléatoire, UUID v4, regex) et du chargeur de modules
 * natifs dynamiques ({@code dlopen} / {@code MISPL_MODULE_ENTRY}).
 */
class BackendOsCryptoRegexModulesTest {

    @Test
    void osEnvArgsSleepMonotonicAndExit() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("missing=" + (GetEnv("MISPL_ABSENT_VAR_999") = ?));
                Message("default=" + GetEnv("MISPL_ABSENT_VAR_999", "fallback"));
                Message("setenv=" + SetEnv("MISPL_TEST_KEY", "valeur42"));
                Message("getenv=" + GetEnv("MISPL_TEST_KEY"));
                Message("badenv=" + SetEnv("A=B", "x"));

                A := Args();
                Message("argc=" + Len(A));
                Message("args=" + ArrayJoin(A, "|"));
                Message("ctx=" + .Mode);

                T0 := MonotonicMs();
                Sleep(25);
                T1 := MonotonicMs();
                Message("elapsed=" + ((T1 - T0) >= 15));

                Exit(7);
                Message("NEVER_REACHED");
                """,
                List.of("Mode=prod"),
                List.of("un", "deux", "--", "--ctx", "literal=1"),
                List.of());

        String out = r.output();
        assertEquals(7, r.exitCode(), out);
        for (String expected : List.of(
                "missing=TRUE",
                "default=fallback",
                "setenv=TRUE",
                "getenv=valeur42",
                "badenv=FALSE",
                "argc=4",
                "args=un|deux|--ctx|literal=1",
                "ctx=prod",
                "elapsed=TRUE")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
        assertTrue(!out.contains("NEVER_REACHED"), "Exit() doit interrompre le script:\n" + out);
    }

    @Test
    void cryptoSha256HmacRandomAndUuid() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("empty=" + Sha256(""));
                Message("abc=" + Sha256("abc"));
                Message("bytes=" + ByteLen(Sha256Bytes("abc")));
                Message("hmac=" + HmacSha256("key", "The quick brown fox jumps over the lazy dog"));
                Message("hmacBytes=" + ByteLen(HmacSha256Bytes("key", Bytes("abc"))));

                R1 := RandomBytes(32);
                R2 := RandomBytes(32);
                Message("randLen=" + ByteLen(R1));
                Message("randDiff=" + (BytesHex(R1) <> BytesHex(R2)));
                Message("randBad=" + (RandomBytes(-1) = ?));

                U1 := Uuid();
                U2 := UuidV4();
                Message("u1=" + U1);
                Message("uDiff=" + (U1 <> U2));
                RETURN ?;
                """);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "empty=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
                "abc=ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                "bytes=32",
                "hmac=f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8",
                "hmacBytes=32",
                "randLen=32",
                "randDiff=TRUE",
                "randBad=TRUE",
                "uDiff=TRUE")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
        String u1 = out.lines()
                .filter(l -> l.startsWith("u1="))
                .map(l -> l.substring(3).trim())
                .findFirst()
                .orElse("");
        assertTrue(u1.matches("[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}"),
                "UUID v4 invalide : " + u1);
    }

    @Test
    @EnabledOnOs(OS.LINUX)
    void posixRegexOperationsAndErrorReporting() throws Exception {
        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                Message("match=" + RegexMatch("abc-123", "^[a-z]+-[0-9]+$"));
                Message("imatch=" + RegexMatch("ABC", "^abc$", "i"));
                Message("nomatch=" + RegexMatch("abc", "^[0-9]+$"));

                F := RegexFind("user=alice id=42", "user=([a-z]+) id=([0-9]+)");
                Message("find=" + F.Match + "|" + F.Start + "|" + F.End + "|" + F.Groups[0] + "|" + F.Groups[1]);

                All := RegexFindAll("a1 b22 c333", "[0-9]+");
                Message("all=" + ArrayJoin(All, ","));

                Message("rep=" + RegexReplace("2027-01-02", "([0-9]{4})-([0-9]{2})-([0-9]{2})", "$3/$2/$1"));
                Message("rep1=" + RegexReplace("a1 b2 c3", "[0-9]", "X", "1"));
                Message("repEsc=" + RegexReplace("prix 5", "([0-9]+)", "$$$1"));

                Message("bad=" + (RegexFind("abc", "[invalide") = ?));
                Message("err=" + (Len(RegexLastError()) > 0));
                RETURN ?;
                """);

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "match=TRUE",
                "imatch=TRUE",
                "nomatch=FALSE",
                "find=user=alice id=42|0|16|alice|42",
                "all=1,22,333",
                "rep=02/01/2027",
                "rep1=aX b2 c3",
                "repEsc=prix $5",
                "bad=TRUE",
                "err=TRUE")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }

    @Test
    @EnabledOnOs(OS.LINUX)
    void dynamicNativeModuleLoadsRegistersAndValidatesAbi(@TempDir Path dir) throws Exception {
        CompilerTestSupport.assumeTools();
        Path includeDir = Paths.get("src", "main", "resources", "runtime").toAbsolutePath().normalize();
        assumeTrue(Files.isRegularFile(includeDir.resolve("mispl_sdk.h")), "SDK header absent");

        Path modSource = dir.resolve("plugin_demo.c");
        Files.writeString(modSource, """
                #include "mispl_sdk.h"
                #include <stdio.h>

                static MisplValue* fn_demo_greet(int32_t argc, MisplValue** argv) {
                    const char* name = (argc >= 1 && argv && argv[0])
                        ? mispl_value_get_string(argv[0]) : "monde";
                    char buf[128];
                    snprintf(buf, sizeof(buf), "Hello %s!", name);
                    return mispl_str(buf);
                }

                static MisplValue* fn_demo_add(int32_t argc, MisplValue** argv) {
                    int64_t a = 0, b = 0;
                    if (argc >= 2 && argv) {
                        mispl_value_to_int(argv[0], &a);
                        mispl_value_to_int(argv[1], &b);
                    }
                    return mispl_int(a + b);
                }

                static void register_demo(void) {
                    mispl_register_native("DEMOGREET", fn_demo_greet);
                    mispl_register_native("DEMOADD", fn_demo_add);
                }

                MISPL_MODULE_ENTRY(register_demo)
                """);

        Path badAbiSource = dir.resolve("plugin_bad_abi.c");
        Files.writeString(badAbiSource, """
                #include "mispl_sdk.h"
                MisplValue* mispl_module_init(int32_t argc, MisplValue** argv) {
                    (void)argc; (void)argv;
                    return mispl_int(999);
                }
                """);

        Toolchain tc = new Toolchain(null, null, null);
        Path soPath = dir.resolve("libplugin_demo.so");
        ProcessResult buildOk = tc.run(List.of(
                tc.clang(), "-shared", "-fPIC", "-std=c11",
                "-I" + includeDir, modSource.toString(),
                "-o", soPath.toString()), dir, 60);
        assertTrue(buildOk.success(), "Compilation du module .so échouée:\n" + buildOk.output());

        Path badAbiSo = dir.resolve("libplugin_bad_abi.so");
        ProcessResult buildBad = tc.run(List.of(
                tc.clang(), "-shared", "-fPIC", "-std=c11",
                "-I" + includeDir, badAbiSource.toString(),
                "-o", badAbiSo.toString()), dir, 60);
        assertTrue(buildBad.success(), "Compilation du module ABI invalide échouée:\n" + buildBad.output());

        String soEsc = soPath.toAbsolutePath().toString().replace("\\", "/");
        String badEsc = badAbiSo.toAbsolutePath().toString().replace("\\", "/");
        String missingEsc = dir.resolve("absent.so").toAbsolutePath().toString().replace("\\", "/");

        CompilerTestSupport.RunResult r = CompilerTestSupport.compileAndRun("""
                M := LoadModule("%s");
                Message("loaded=" + M.Loaded + "/" + M.AbiVersion);
                M2 := LoadModule("%s");
                Message("dedup=" + Len(LoadedModules()));
                Message("greet=" + DemoGreet("MISPL"));
                Message("sum=" + DemoAdd(19, 23));
                Message("missing=" + (LoadModule("%s") = ?));
                Message("missingErr=" + (Len(ModuleLastError()) > 0));
                Message("badAbi=" + (LoadModule("%s") = ?));
                Message("badAbiErr=" + ModuleLastError());
                RETURN ?;
                """.formatted(soEsc, soEsc, missingEsc, badEsc));

        String out = r.output();
        assertEquals(0, r.exitCode(), out);
        for (String expected : List.of(
                "loaded=TRUE/1",
                "dedup=1",
                "greet=Hello MISPL!",
                "sum=42",
                "missing=TRUE",
                "missingErr=TRUE",
                "badAbi=TRUE",
                "ABI incompatible")) {
            assertTrue(out.contains(expected), "Attendu '" + expected + "' dans:\n" + out);
        }
    }
}
