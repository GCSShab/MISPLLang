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
 * Vérifie le caractère réentrant / thread-local du runtime C.
 *
 * <p>Ce test compile un petit harness qui inclut directement
 * {@code mispl_runtime.c}, initialise l'état de chaque thread avec
 * {@code mispl_runtime_thread_init}, effectue des allocations et des GC
 * concurrents, puis vérifie les calculs et l'état d'erreur de chaque thread.</p>
 */
@EnabledOnOs(OS.LINUX)
class RuntimeNativeConcurrencyTest {

    @Test
    void threadLocalRuntimeStateSupportsConcurrentWorkers(@TempDir Path dir) throws Exception {
        CompilerTestSupport.assumeTools();
        Path runtimeC = Paths.get("src", "main", "resources", "runtime", "mispl_runtime.c")
                .toAbsolutePath().normalize();
        assumeTrue(Files.isRegularFile(runtimeC), "Runtime C source absent");

        Path harness = dir.resolve("mispl_thread_harness.c");
        String source = """
                #define main mispl_runtime_original_main
                #include "__RUNTIME_C__"
                #undef main

                #include <pthread.h>
                #include <stdio.h>

                MisplValue* mispl_main(void) {
                    return mispl_int(0);
                }

                static void* worker(void* argument) {
                    char stack_bottom = 0;
                    mispl_runtime_thread_init(&stack_bottom);

                    const int iterations = 5000;
                    MisplValue* sum = mispl_int(0);
                    for (int i = 0; i < iterations; i++) {
                        MisplValue* current = mispl_int((int64_t)i);
                        sum = mispl_add(sum, current);
                        if ((i & 127) == 0) {
                            (void)mispl_gc_collect();
                        }
                    }

                    int64_t expected = (int64_t)(iterations - 1) * iterations / 2;
                    if (!sum || sum->kind != MISPL_INT || sum->v.i != expected) {
                        return (void*)1;
                    }

                    mispl_throw(mispl_str("erreur thread"));
                    if (!mispl_error_active()) {
                        return (void*)2;
                    }
                    MisplValue* error = mispl_capture_error();
                    if (!error || error->kind != MISPL_DICT) {
                        return (void*)3;
                    }

                    mispl_runtime_cleanup();
                    return NULL;
                }

                int main(void) {
                    enum { THREAD_COUNT = 4 };
                    pthread_t threads[THREAD_COUNT];
                    for (int i = 0; i < THREAD_COUNT; i++) {
                        if (pthread_create(&threads[i], NULL, worker, (void*)(long)i) != 0) {
                            return 10;
                        }
                    }
                    for (int i = 0; i < THREAD_COUNT; i++) {
                        void* result = NULL;
                        pthread_join(threads[i], &result);
                        if (result != NULL) {
                            fprintf(stderr, "worker %d a echoue: %ld\\n", i, (long)result);
                            return 20 + i;
                        }
                    }
                    printf("THREADS_OK\\n");
                    return 0;
                }
                """.replace("__RUNTIME_C__", runtimeC.toString().replace("\\", "\\\\"));
        Files.writeString(harness, source);

        Toolchain toolchain = new Toolchain(null, null, null);
        Path executable = dir.resolve("thread-harness");
        ProcessResult compile = toolchain.run(List.of(
                toolchain.clang(),
                "-O0",
                "-g",
                "-pthread",
                harness.toString(),
                "-o", executable.toString(),
                "-lm"), dir, 120);
        assertTrue(compile.success(), "Compilation harness impossible:\n" + compile.output());

        ProcessResult run = toolchain.run(List.of(executable.toString()), dir, 120);
        assertEquals(0, run.exitCode(), "Execution harness impossible:\n" + run.output());
        assertTrue(run.output().contains("THREADS_OK"), run.output());
    }
}
