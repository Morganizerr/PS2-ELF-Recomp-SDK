fun main() {
    val cpp = """
        #include <cstdint>
        namespace ps2_game {
        void func_00100000([[maybe_unused]] ps2sdk::ee::EeRuntime& ee) {
          if (true) { }
        }
        void func_00100020([[maybe_unused]] ps2sdk::ee::EeRuntime& ee) {
          ee.StepInterpreter(0x00100020u, 0x2408002Au);
        }
        inline void RegisterGeneratedFunctions(ps2sdk::ee::EeRuntime& ee) {
          ee.RegisterFunction(0x00100000, func_00100000);
          ee.RegisterFunction(0x00100020, func_00100020);
        }
        }  // namespace ps2_game
    """.trimIndent()
    val functionPattern = Regex(
        "(?m)^void\\s+(?!RegisterGeneratedFunctions\\b)([A-Za-z_][A-Za-z0-9_]*)\\s*\\(\\s*(?:\\[\\[maybe_unused\\]\\]\\s*)?ps2sdk::ee::EeRuntime&\\s+ee\\s*\\)\\s*\\{"
    )
    val matches = functionPattern.findAll(cpp).toList()
    check(matches.size == 2) { "expected 2 generated guest functions, got ${matches.size}" }
    val namespaceEnd = Regex("(?m)^}\\s*//\\s*namespace ps2_game\\s*$")
        .findAll(cpp).lastOrNull()?.range?.first ?: cpp.length
    val registryStart = Regex("(?m)^inline void RegisterGeneratedFunctions\\s*\\(")
        .find(cpp)?.range?.first ?: namespaceEnd
    val bodies = matches.mapIndexed { index, match ->
        val nextFunction = if (index + 1 < matches.size) matches[index + 1].range.first else namespaceEnd
        val end = minOf(nextFunction, registryStart, namespaceEnd)
        cpp.substring(match.range.first, end).trim()
    }
    check(bodies.all { it.endsWith("}") }) { "incomplete generated guest function" }
    val registrations = Regex(
        "(?m)^\\s*ee\\.RegisterFunction\\((0x[0-9a-fA-F]+),\\s*([A-Za-z_][A-Za-z0-9_]*)\\);\\s*$"
    ).findAll(cpp).toList()
    check(registrations.size == 2) { "expected 2 dispatch registrations, got ${registrations.size}" }
    println("PASS: current generated-function signatures, body extraction, and dispatch registry")
}
