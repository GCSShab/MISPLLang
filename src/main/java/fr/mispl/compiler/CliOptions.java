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

import fr.mispl.compiler.target.OutputFormat;

import java.util.ArrayList;
import java.util.List;

/**
 * Options de ligne de commande du compilateur MISPLLang.
 *
 * <p>Le parseur est volontairement sans dépendance externe (pas de Picocli)
 * afin de conserver un projet Maven léger et de fonctionner hors-ligne. Il
 * accepte les formes longues {@code --opt=val} / {@code --opt val}, les
 * raccourcis courants de Clang ({@code -O3}, {@code -S}, {@code -c}) et
 * collecte les erreurs plutôt que de quitter brutalement.</p>
 */
public final class CliOptions {

    public static final String VERSION = "1.0.0";

    // ---- Entrées / sorties -------------------------------------------------
    private final List<String> inputs = new ArrayList<>();
    private String outputFile;
    private String outputDir;
    private EmitMode emitMode = EmitMode.EXE;
    private OutputFormat format = OutputFormat.AUTO;
    private String targetTriple;

    // ---- Optimisation / IR -------------------------------------------------
    private String optLevel = "3";
    private boolean keepIr = true;
    private String irFile;
    private boolean printIr = false;
    private boolean verify = true;
    private boolean useRuntimeCache = true;
    private boolean rebuildRuntime = false;
    private String runtimeCacheDir;

    // ---- Exécution ---------------------------------------------------------
    private boolean run = false;
    private final List<String> runArgs = new ArrayList<>();
    private final List<String> ctxArgs = new ArrayList<>();

    // ---- Clang / outils ----------------------------------------------------
    private final List<String> clangArgs = new ArrayList<>();
    private String clangPath;
    private String llvmAsPath;
    private String llcPath;

    // ---- Modes spéciaux / diagnostic --------------------------------------
    private String parseAllDir;
    private boolean verbose = false;
    private boolean quiet = false;
    private boolean helpRequested = false;
    private boolean versionRequested = false;
    private final List<String> parseErrors = new ArrayList<>();

    private CliOptions() {
    }

    // ==================================================================
    // Parsing
    // ==================================================================

    public static CliOptions parse(String[] args) {
        CliOptions o = new CliOptions();

        for (int i = 0; i < args.length; i++) {
            String arg = args[i];

            if ("--".equals(arg)) {
                for (int j = i + 1; j < args.length; j++) {
                    o.inputs.add(args[j]);
                }
                break;
            }

            // Forme --cle=valeur
            String key = arg;
            String attachedValue = null;
            int eq = arg.indexOf('=');
            if (arg.startsWith("--") && eq > 0) {
                key = arg.substring(0, eq);
                attachedValue = arg.substring(eq + 1);
            }

            switch (key) {
                case "-h", "--help" -> o.helpRequested = true;
                case "-V", "--version" -> o.versionRequested = true;
                case "-v", "--verbose" -> o.verbose = true;
                case "-q", "--quiet" -> o.quiet = true;

                case "-r", "--run" -> o.run = true;
                case "-k", "--keep-ir" -> o.keepIr = true;
                case "--delete-ir", "--clean-ir", "--no-keep-ir" -> o.keepIr = false;
                case "--print-ir" -> o.printIr = true;
                case "--no-verify", "--skip-verify" -> o.verify = false;
                case "--no-runtime-cache" -> o.useRuntimeCache = false;
                case "--rebuild-runtime" -> o.rebuildRuntime = true;

                case "-S", "--assembly", "--asm" -> o.emitMode = EmitMode.ASM;
                case "-c", "--object", "--obj" -> o.emitMode = EmitMode.OBJ;
                case "--bitcode", "--bc" -> o.emitMode = EmitMode.BC;
                case "--parse-only", "--syntax-only", "--check" -> o.emitMode = EmitMode.PARSE;

                case "-O" -> {
                    String level = attachedValue != null ? attachedValue : nextValue(args, ++i, "-O", o);
                    if (level != null) {
                        o.optLevel = normalizeOpt(level, o);
                    }
                }
                case "--opt", "--optimize", "--optimization" -> {
                    String level = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (level != null) {
                        o.optLevel = normalizeOpt(level, o);
                    }
                }

                case "-o", "--output" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.outputFile = v;
                }
                case "-d", "--output-dir", "--outdir" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.outputDir = v;
                }
                case "-m", "--emit", "--emit-mode" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) {
                        try {
                            o.emitMode = EmitMode.parse(v);
                        } catch (IllegalArgumentException e) {
                            o.parseErrors.add(e.getMessage());
                        }
                    }
                }
                case "--format" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) {
                        try {
                            o.format = OutputFormat.parse(v);
                        } catch (IllegalArgumentException e) {
                            o.parseErrors.add(e.getMessage());
                        }
                    }
                }
                case "--target", "--triple" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.targetTriple = v;
                }
                case "--ir", "--ir-file", "--ll" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.irFile = v;
                }
                case "--run-arg", "--arg" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.runArgs.add(v);
                }
                case "--ctx", "--context" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) {
                        if (!v.contains("=")) {
                            o.parseErrors.add("Option --ctx invalide : '" + v + "' (format attendu cle=valeur)");
                        }
                        o.ctxArgs.add(v);
                    }
                }
                case "--clang-arg", "-Xclang-arg" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.clangArgs.add(v);
                }
                case "--clang" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.clangPath = v;
                }
                case "--llvm-as" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.llvmAsPath = v;
                }
                case "--llc" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.llcPath = v;
                }
                case "--runtime-cache-dir" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.runtimeCacheDir = v;
                }
                case "--parse-all", "--validate-corpus" -> {
                    String v = attachedValue != null ? attachedValue : nextValue(args, ++i, key, o);
                    if (v != null) o.parseAllDir = v;
                }

                default -> {
                    // Forme -O3 / -O2 collée.
                    if (arg.startsWith("-O") && arg.length() > 2 && !arg.startsWith("--")) {
                        o.optLevel = normalizeOpt(arg.substring(2), o);
                    } else if (arg.startsWith("-")) {
                        o.parseErrors.add("Option inconnue : " + arg + " (utilisez --help pour la liste)");
                    } else {
                        o.inputs.add(arg);
                    }
                }
            }
        }

        o.validate();
        return o;
    }

    private static String nextValue(String[] args, int index, String option, CliOptions o) {
        if (index >= args.length) {
            o.parseErrors.add("L'option " + option + " attend une valeur");
            return null;
        }
        return args[index];
    }

    private static String normalizeOpt(String level, CliOptions o) {
        String l = level.trim().toLowerCase(java.util.Locale.ROOT);
        return switch (l) {
            case "0", "1", "2", "3", "s", "z", "g", "fast" -> l;
            case "ofast" -> "fast";
            case "o0", "o1", "o2", "o3" -> l.substring(1);
            case "os" -> "s";
            case "oz" -> "z";
            case "og" -> "g";
            default -> {
                o.parseErrors.add("Niveau d'optimisation invalide : '" + level
                        + "' (attendu : 0, 1, 2, 3, s, z, g ou fast)");
                yield "3";
            }
        };
    }

    private void validate() {
        if (helpRequested || versionRequested || parseAllDir != null) {
            return;
        }
        if (inputs.isEmpty()) {
            parseErrors.add("Aucun fichier source MISPL fourni (utilisez --help pour l'usage)");
        }
        if (outputFile != null && inputs.size() > 1) {
            parseErrors.add("L'option -o/--output ne peut être utilisée qu'avec un seul fichier source");
        }
        if (run && emitMode != EmitMode.EXE) {
            parseErrors.add("L'option --run nécessite une génération d'exécutable (--emit exe)");
        }
        if (run && inputs.size() > 1) {
            parseErrors.add("L'option --run ne peut être utilisée qu'avec un seul fichier source");
        }
    }

    // ==================================================================
    // Aide
    // ==================================================================

    public static String helpText() {
        return """
                MISPLLang %s - Compilateur MISPL vers LLVM IR / ELF / EXE
                TONDEUR, Hervé, copyleft (c) 2027
                ================================================================================

                USAGE
                  mispl-compiler [options] <fichier.mispl> [<fichier2.mispl> ...]

                DESCRIPTION
                  Compile un script MISPL en LLVM IR (.ll), valide le IR avec
                  llvm-as, puis enchaîne automatiquement la compilation Clang et
                  l'édition de liens avec le runtime MISPL (MisplValue dynamique).
                  Sur Linux, l'exécutable produit est un ELF directement exécutable.

                OPTIONS DE SORTIE
                  -o, --output <fichier>   Chemin exact du fichier produit.
                  -d, --output-dir <dir>  Dossier de sortie (défaut : répertoire courant).
                  -m, --emit <mode>       Type de sortie :
                                            exe    exécutable lié (défaut)
                                            asm    assembleur .s (raccourci -S)
                                            obj    objet relocatable .o/.obj (raccourci -c)
                                            bc     bitcode LLVM .bc
                                            ir     LLVM IR textuel .ll
                                            parse  analyse syntaxique seule
                  --format <auto|elf|exe> Format/cible binaire (défaut : auto = hôte).
                  --target <triple>       Triple cible LLVM/Clang explicite
                                          (ex. x86_64-pc-linux-gnu,
                                               x86_64-w64-mingw32).

                OPTIONS LLVM / CLANG
                  -O, --opt <niveau>      Optimisation Clang : 0,1,2,3,s,z,g,fast
                                          (défaut : 3 = meilleure optimisation standard).
                                          Forme collée acceptée : -O2, -Os ...
                  --clang-arg <arg>       Argument Clang supplémentaire (répétable).
                  --ir <fichier>          Chemin exact du fichier .ll intermédiaire.
                  -k, --keep-ir           Conserve le .ll après compilation (défaut).
                  --delete-ir             Supprime le .ll après une compilation réussie.
                  --print-ir              Affiche le LLVM IR généré sur la sortie standard.
                  --no-verify             Saute le contrôle llvm-as (déconseillé).
                  --no-runtime-cache      Recompile le runtime C directement sans utiliser
                                          libmispl_runtime.a.
                  --rebuild-runtime       Force la reconstruction de libmispl_runtime.a
                                          dans le cache.
                  --runtime-cache-dir <d> Dossier du cache runtime précompilé.
                  --clang <chemin>        Chemin de l'exécutable clang.
                  --llvm-as <chemin>      Chemin de l'exécutable llvm-as.
                  --llc <chemin>          Chemin de l'exécutable llc.

                EXÉCUTION APRÈS COMPILATION
                  -r, --run               Exécute le binaire après succès.
                  --run-arg <arg>         Argument transmis au programme (répétable).
                  --ctx <cle=valeur>      Valeur de contexte MISPL transmise via
                                          --ctx au programme exécuté (répétable).

                MAINTENANCE / VALIDATION
                  --parse-all <dossier>   Analyse tous les *.mispl du dossier (récursif)
                                          et affiche le bilan de conformité syntaxique.

                DIAGNOSTIC
                  -v, --verbose           Affiche les commandes et étapes détaillées.
                  -q, --quiet             Mode silencieux (seules les erreurs et la
                                          sortie du programme compilé sont affichées).
                  -h, --help              Affiche cette aide.
                  -V, --version           Affiche la version.

                EXEMPLES
                  # Compile et produit ./monprog (ELF), avec monprog.ll conservé
                  java -jar MISPLLang-%s.jar monprog.mispl

                  # Compile, exécute et passe une valeur de contexte
                  java -jar MISPLLang-%s.jar -r --ctx Id=42 monprog.mispl

                  # Optimisation taille, assembleur seul, IR dans /tmp
                  java -jar MISPLLang-%s.jar -Os -S --ir /tmp/mon.ll monprog.mispl

                  # Ne garder que le .ll, puis validation llvm-as automatique
                  java -jar MISPLLang-%s.jar --emit ir monprog.mispl

                  # Vérifier la syntaxe de tout le corpus d'exemples
                  java -jar MISPLLang-%s.jar --parse-all examples
                """.formatted(VERSION, VERSION, VERSION, VERSION, VERSION, VERSION);
    }

    // ==================================================================
    // Accesseurs
    // ==================================================================

    public List<String> inputs() {
        return inputs;
    }

    public String outputFile() {
        return outputFile;
    }

    public String outputDir() {
        return outputDir;
    }

    public EmitMode emitMode() {
        return emitMode;
    }

    public OutputFormat format() {
        return format;
    }

    public String targetTriple() {
        return targetTriple;
    }

    public String optLevel() {
        return optLevel;
    }

    public boolean keepIr() {
        return keepIr;
    }

    public String irFile() {
        return irFile;
    }

    public boolean printIr() {
        return printIr;
    }

    public boolean verify() {
        return verify;
    }

    public boolean useRuntimeCache() {
        return useRuntimeCache;
    }

    public boolean rebuildRuntime() {
        return rebuildRuntime;
    }

    public String runtimeCacheDir() {
        return runtimeCacheDir;
    }

    public boolean run() {
        return run;
    }

    public List<String> runArgs() {
        return runArgs;
    }

    public List<String> ctxArgs() {
        return ctxArgs;
    }

    public List<String> clangArgs() {
        return clangArgs;
    }

    public String clangPath() {
        return clangPath;
    }

    public String llvmAsPath() {
        return llvmAsPath;
    }

    public String llcPath() {
        return llcPath;
    }

    public String parseAllDir() {
        return parseAllDir;
    }

    public boolean verbose() {
        return verbose;
    }

    public boolean quiet() {
        return quiet;
    }

    public boolean helpRequested() {
        return helpRequested;
    }

    public boolean versionRequested() {
        return versionRequested;
    }

    public List<String> parseErrors() {
        return parseErrors;
    }
}
