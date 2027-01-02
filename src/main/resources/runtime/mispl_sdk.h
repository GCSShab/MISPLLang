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
 * MISPL SDK native — ABI publique pour modules C/C++
 *
 * Cette en-tête est volontairement autonome : elle ne dépend d'aucune
 * structure interne de mispl_runtime.c. Les modules natifs manipulent des
 * MisplValue* opaques et les fonctions publiques ci-dessous.
 *
 * Un module peut définir des fonctions de la forme :
 *
 *   static MisplValue* ma_fonction(int32_t argc, MisplValue** argv) { ... }
 *
 * puis les enregistrer avec mispl_register_native("MAFONCTION", ma_fonction).
 * Les noms sont comparés sans tenir compte de la casse.
 * ==========================================================================*/
#ifndef MISPL_SDK_H
#define MISPL_SDK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Le runtime est actuellement lié statiquement à chaque exécutable. Les
   modules tiers compilés dans le même binaire n'ont donc pas besoin de
   décorations d'export. Ce macro pourra être spécialisé pour un futur .so/.dll
   via -DMISPL_SDK_SHARED. */
#ifndef MISPL_API
#  define MISPL_API
#endif

/* Type opaque : la représentation reste privée au runtime. */
typedef struct MisplValue MisplValue;

/* Doit rester aligné sur l'enum MisplKind de mispl_runtime.c. */
enum MisplValueType {
    MISPL_VALUE_UNKNOWN  = 0,
    MISPL_VALUE_INT      = 1,
    MISPL_VALUE_FLOAT    = 2,
    MISPL_VALUE_BOOL     = 3,
    MISPL_VALUE_STRING   = 4,
    MISPL_VALUE_OBJECT   = 5,
    MISPL_VALUE_ARRAY    = 6,
    MISPL_VALUE_DICT     = 7,
    MISPL_VALUE_NULL     = 8,
    MISPL_VALUE_DECIMAL  = 9,
    MISPL_VALUE_DATE     = 10,
    MISPL_VALUE_DATETIME = 11,
    MISPL_VALUE_BINARY   = 12,
    MISPL_VALUE_FUNCTION = 13
};

/* Signature d'une fonction native appelable depuis MISPL. */
typedef MisplValue* (*MisplNativeFn)(int32_t argc, MisplValue** argv);

/* Version de l'ABI. Incrémentée en cas de changement incompatibles. */
#define MISPL_SDK_ABI_VERSION 1
MISPL_API int mispl_sdk_abi_version(void);

/* ---- Constructeurs de valeurs ------------------------------------------- */
MISPL_API MisplValue* mispl_unknown(void);
MISPL_API MisplValue* mispl_null(void);
MISPL_API MisplValue* mispl_int(int64_t value);
MISPL_API MisplValue* mispl_float(double value);
MISPL_API MisplValue* mispl_bool(int32_t value);
MISPL_API MisplValue* mispl_str(const char* value);
MISPL_API MisplValue* mispl_string_new_len(const char* value, size_t length);
MISPL_API MisplValue* mispl_bytes_new(const void* data, size_t length);
MISPL_API MisplValue* mispl_make_array(int32_t argc, MisplValue** argv);
MISPL_API MisplValue* mispl_make_dict(int32_t argc, MisplValue** argv);

/* ---- Lecture dynamique --------------------------------------------------- */
MISPL_API int mispl_value_type(const MisplValue* value);
MISPL_API int mispl_value_is_kind(const MisplValue* value, int type);
MISPL_API int64_t mispl_value_get_int(const MisplValue* value);
MISPL_API double mispl_value_get_float(const MisplValue* value);
MISPL_API int32_t mispl_value_get_bool(const MisplValue* value);
MISPL_API const char* mispl_value_get_string(const MisplValue* value);
MISPL_API int mispl_value_to_int(const MisplValue* value, int64_t* out);
MISPL_API int mispl_value_to_double(const MisplValue* value, double* out);

MISPL_API const void* mispl_bytes_data(const MisplValue* value);
MISPL_API size_t mispl_bytes_length(const MisplValue* value);

MISPL_API size_t mispl_array_length(const MisplValue* value);
MISPL_API MisplValue* mispl_array_get(const MisplValue* value, size_t index);
MISPL_API int mispl_array_push(MisplValue* array, MisplValue* item);

MISPL_API size_t mispl_dict_length(const MisplValue* value);
MISPL_API const char* mispl_dict_key(const MisplValue* value, size_t index);
MISPL_API MisplValue* mispl_dict_value(const MisplValue* value, size_t index);
MISPL_API MisplValue* mispl_dict_get(const MisplValue* dict, const char* key);
MISPL_API int mispl_dict_set(MisplValue* dict, const char* key, MisplValue* value);

/* ---- Erreurs et mémoire -------------------------------------------------- */
MISPL_API MisplValue* mispl_throw(MisplValue* value);
MISPL_API int32_t mispl_error_active(void);
MISPL_API size_t mispl_gc_collect(void);

/* ---- Registre dynamique de fonctions ------------------------------------ */
/*
 * Enregistre une fonction sous un nom insensible à la casse.
 * Retourne 0 en cas de succès, -1 argument invalide, -2 doublon,
 * -3 registre plein.
 */
MISPL_API int mispl_register_native(const char* name, MisplNativeFn fn);
MISPL_API MisplNativeFn mispl_native_lookup(const char* name);

/*
 * Macro de déclaration d'un module chargé dynamiquement. Le module peut
 * aussi utiliser un constructeur C classique ; cette macro fournit un point
 * d'entrée standard utilisé par le chargeur de modules MISPL.
 */
#define MISPL_MODULE_ENTRY(register_fn) \
    MisplValue* mispl_module_init(int32_t argc, MisplValue** argv) { \
        (void)argc; (void)argv; \
        register_fn(); \
        return mispl_int(MISPL_SDK_ABI_VERSION); \
    }

#ifdef __cplusplus
}
#endif

#endif /* MISPL_SDK_H */
