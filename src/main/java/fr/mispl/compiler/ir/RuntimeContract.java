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

package fr.mispl.compiler.ir;

import java.util.List;

/**
 * Contrat binaire entre le code IR généré et le runtime C
 * ({@code mispl_runtime.c}).
 *
 * <p>Toutes les valeurs MISPL sont manipulées comme des pointeurs opaques
 * {@code ptr} vers des {@code MisplValue} allouées par le runtime. Le
 * compilateur n'émet donc que des {@code ptr}, des {@code i64}, des
 * {@code double} et des {@code i32} (booléens C) à la frontière du runtime.</p>
 *
 * <p>La fonction point d'entrée du script est {@code @mispl_main()} et
 * retourne un {@code ptr}. Le {@code main} natif est fourni par le runtime C.</p>
 */
public final class RuntimeContract {

    private RuntimeContract() {
    }

    /** Nom de la fonction point d'entrée générée. */
    public static final String ENTRY_FUNCTION = "mispl_main";

    // ---- Fonctions de construction de valeurs -----------------------------
    public static final String UNKNOWN = "mispl_unknown";
    public static final String INT = "mispl_int";
    public static final String FLOAT = "mispl_float";
    public static final String BOOL = "mispl_bool";
    public static final String STR = "mispl_str";
    public static final String NULL = "mispl_null";
    public static final String BOX_NEW = "mispl_box_new";
    public static final String BOX_GET = "mispl_box_get";
    public static final String BOX_SET = "mispl_box_set";
    public static final String MAKE_FUNCTION = "mispl_make_function";
    public static final String CALL_VALUE = "mispl_call_value";
    public static final String CALL_VALUE_OR_BUILTIN = "mispl_call_value_or_builtin";
    public static final String CLOSURE_ARG = "mispl_closure_arg";
    public static final String ITER_COUNT = "mispl_iter_count";
    public static final String ITER_VALUE = "mispl_iter_value";
    public static final String ITER_KEY = "mispl_iter_key";
    public static final String FRAME_PUSH = "mispl_frame_push";
    public static final String FRAME_POP = "mispl_frame_pop";
    public static final String SET_LINE = "mispl_set_line";
    public static final String GC_SAFE_POINT = "mispl_gc_safe_point";

    // ---- Opérateurs arithmétiques / logiques -------------------------------
    public static final String ADD = "mispl_add";
    public static final String SUB = "mispl_sub";
    public static final String MUL = "mispl_mul";
    public static final String DIV = "mispl_div";
    public static final String NEG = "mispl_neg";
    public static final String POS = "mispl_pos";
    public static final String NOT = "mispl_not";
    public static final String IS_TRUE = "mispl_is_true";

    // ---- Comparaisons ------------------------------------------------------
    public static final String EQ = "mispl_eq";
    public static final String NEQ = "mispl_neq";
    public static final String LT = "mispl_lt";
    public static final String LE = "mispl_le";
    public static final String GT = "mispl_gt";
    public static final String GE = "mispl_ge";

    // ---- Membres, méthodes, indexation, fonctions natives ------------------
    public static final String GET_MEMBER = "mispl_get_member";
    public static final String SET_MEMBER = "mispl_set_member";
    public static final String CALL_METHOD = "mispl_call_method";
    public static final String INDEX = "mispl_index";
    public static final String SET_INDEX = "mispl_set_index";
    public static final String CALL_BUILTIN = "mispl_call_builtin";

    // ---- Collections natives -----------------------------------------------
    public static final String MAKE_ARRAY = "mispl_make_array";
    public static final String MAKE_DICT = "mispl_make_dict";

    // ---- Erreurs structurées ------------------------------------------------
    public static final String ERROR_ACTIVE = "mispl_error_active";
    public static final String THROW = "mispl_throw";
    public static final String CAPTURE_ERROR = "mispl_capture_error";
    public static final String FATAL_ERROR = "mispl_fatal_error";

    /**
     * Déclarations LLVM IR de toutes les fonctions runtime utilisées.
     * Les noms et signatures doivent correspondre exactement au C.
     */
    public static List<String> declarations() {
        return List.of(
                "declare ptr @mispl_unknown()",
                "declare ptr @mispl_int(i64)",
                "declare ptr @mispl_float(double)",
                "declare ptr @mispl_bool(i32)",
                "declare ptr @mispl_str(ptr)",
                "declare ptr @mispl_null()",
                "declare ptr @mispl_box_new(ptr)",
                "declare ptr @mispl_box_get(ptr)",
                "declare ptr @mispl_box_set(ptr, ptr)",
                "declare ptr @mispl_make_function(ptr, ptr)",
                "declare ptr @mispl_call_value(ptr, i32, ptr)",
                "declare ptr @mispl_call_value_or_builtin(ptr, ptr, i32, ptr)",
                "declare ptr @mispl_closure_arg(ptr, i32)",
                "declare i64 @mispl_iter_count(ptr)",
                "declare ptr @mispl_iter_value(ptr, i64)",
                "declare ptr @mispl_iter_key(ptr, i64)",
                "declare void @mispl_frame_push(ptr)",
                "declare void @mispl_frame_pop()",
                "declare void @mispl_set_line(i32)",
                "declare void @mispl_gc_safe_point()",
                "declare ptr @mispl_add(ptr, ptr)",
                "declare ptr @mispl_sub(ptr, ptr)",
                "declare ptr @mispl_mul(ptr, ptr)",
                "declare ptr @mispl_div(ptr, ptr)",
                "declare ptr @mispl_neg(ptr)",
                "declare ptr @mispl_pos(ptr)",
                "declare ptr @mispl_not(ptr)",
                "declare i32 @mispl_is_true(ptr)",
                "declare ptr @mispl_eq(ptr, ptr)",
                "declare ptr @mispl_neq(ptr, ptr)",
                "declare ptr @mispl_lt(ptr, ptr)",
                "declare ptr @mispl_le(ptr, ptr)",
                "declare ptr @mispl_gt(ptr, ptr)",
                "declare ptr @mispl_ge(ptr, ptr)",
                "declare ptr @mispl_get_member(ptr, ptr)",
                "declare ptr @mispl_set_member(ptr, ptr, ptr)",
                "declare ptr @mispl_call_method(ptr, ptr, i32, ptr)",
                "declare ptr @mispl_index(ptr, ptr)",
                "declare ptr @mispl_set_index(ptr, ptr, ptr)",
                "declare ptr @mispl_call_builtin(ptr, i32, ptr)",
                "declare ptr @mispl_make_array(i32, ptr)",
                "declare ptr @mispl_make_dict(i32, ptr)",
                "declare i32 @mispl_error_active()",
                "declare ptr @mispl_throw(ptr)",
                "declare ptr @mispl_capture_error()",
                "declare ptr @mispl_fatal_error()"
        );
    }
}
