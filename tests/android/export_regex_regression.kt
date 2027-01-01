fun main() {
    val cpp = """
        #include <cstdint>
        namespace ps2_game {
        void region_100000(ps2sdk::ee::EeRuntime& ee) {
          if (true) { }
        }
        void region_100020(ps2sdk::ee::EeRuntime& ee) {
          ee.step();
        }
        }  // namespace ps2_game
    """.trimIndent()
    val regionPattern = Regex("(?m)^void\\s+(region_[0-9a-fA-F]+)\\s*\\(ps2sdk::ee::EeRuntime&\\s*ee\\)\\s*\\{")
    val matches = regionPattern.findAll(cpp).toList()
    check(matches.size == 2) { "expected 2 region functions, got ${matches.size}" }
    val namespaceEnd = Regex("(?m)^\\}\\s*//\\s*namespace ps2_game\\s*$")
        .findAll(cpp).lastOrNull()?.range?.first ?: cpp.length
    check(namespaceEnd < cpp.length) { "namespace terminator not detected" }
    val bodies = matches.mapIndexed { index, match ->
        val end = if (index + 1 < matches.size) matches[index + 1].range.first else namespaceEnd
        cpp.substring(match.range.first, end).trim()
    }
    check(bodies.all { it.endsWith("}") }) { "incomplete generated region" }
    println("PASS: region detection, namespace terminator, and body extraction")
}
