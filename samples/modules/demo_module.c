/*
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
 */

/* ============================================================================
 * demo_module.c — Exemple de module natif MISPL chargé dynamiquement.
 *
 * Compilation Linux :
 *   clang -shared -fPIC -std=c11 -Isrc/main/resources/runtime \
 *         samples/modules/demo_module.c -o /tmp/libdemo_module.so
 *
 * Exécution avec l'exemple MISPL :
 *   ./misplc -r samples/21_modules_dynamiques.mispl --run-arg /tmp/libdemo_module.so
 * ==========================================================================*/

#include "mispl_sdk.h"

#include <stdio.h>

static MisplValue* fn_demo_greet(int32_t argc, MisplValue** argv) {
    const char* name = (argc >= 1 && argv && argv[0])
        ? mispl_value_get_string(argv[0])
        : "monde";
    char buffer[160];
    snprintf(buffer, sizeof(buffer), "Bonjour %s depuis un module dynamique !", name);
    return mispl_str(buffer);
}

static MisplValue* fn_demo_add(int32_t argc, MisplValue** argv) {
    int64_t a = 0;
    int64_t b = 0;
    if (argc >= 2 && argv) {
        mispl_value_to_int(argv[0], &a);
        mispl_value_to_int(argv[1], &b);
    }
    return mispl_int(a + b);
}

static void register_demo_module(void) {
    mispl_register_native("DEMOGREET", fn_demo_greet);
    mispl_register_native("DEMOADD", fn_demo_add);
}

MISPL_MODULE_ENTRY(register_demo_module)
