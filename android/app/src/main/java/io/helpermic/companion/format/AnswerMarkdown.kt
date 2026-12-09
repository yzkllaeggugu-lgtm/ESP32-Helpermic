package io.helpermic.companion.format

/**
 * Markwon's LaTeX plugin recognizes $$...$$ but many LLMs output $...$,
 * \\( ... \\) or \\[ ... \\]. Normalize those delimiters without modifying
 * fenced code blocks or inline backtick spans.
 */
object AnswerMarkdown {
    fun normalize(input: String): String {
        if (input.isEmpty()) return ""
        val source = input.replace("\r\n", "\n")
        val out = StringBuilder(source.length + 32)
        var i = 0
        var fence = '\u0000'
        var fenceCount = 0
        var ticks = 0
        var lineStart = true

        while (i < source.length) {
            if (lineStart) {
                var j = i
                while (j < source.length && j - i < 4 && source[j] == ' ') j++
                val marker = source.getOrNull(j)
                if (marker == '`' || marker == '~') {
                    var end = j
                    while (source.getOrNull(end) == marker) end++
                    val count = end - j
                    if (count >= 3 && (fence == '\u0000' || (fence == marker && count >= fenceCount))) {
                        val lineEnd = source.indexOf('\n', end).let { if (it < 0) source.length else it }
                        out.append(source, i, lineEnd)
                        if (lineEnd < source.length) out.append('\n')
                        if (fence == '\u0000') { fence = marker!!; fenceCount = count }
                        else { fence = '\u0000'; fenceCount = 0 }
                        i = (lineEnd + 1).coerceAtMost(source.length)
                        lineStart = true
                        ticks = 0
                        continue
                    }
                }
            }

            val ch = source[i]
            if (fence != '\u0000') {
                out.append(ch); i++; lineStart = ch == '\n'
                continue
            }
            if (ch == '`') {
                var count = 0
                while (source.getOrNull(i + count) == '`') count++
                if (ticks == 0) ticks = count
                else if (count == ticks) ticks = 0
                repeat(count) { out.append('`') }
                i += count; lineStart = false
                continue
            }
            if (ticks == 0) {
                val delimiter = when {
                    source.startsWith("\\(", i) -> "\\)"
                    source.startsWith("\\[", i) -> "\\]"
                    else -> null
                }
                if (delimiter != null) {
                    val end = source.indexOf(delimiter, i + 2)
                    if (end > i + 2) {
                        val display = delimiter == "\\]"
                        if (display && out.isNotEmpty() && out.last() != '\n') out.append('\n')
                        out.append(if (display) "$$\n" else "$$")
                        out.append(source, i + 2, end)
                        out.append(if (display) "\n$$" else "$$")
                        i = end + 2
                        if (display && i < source.length && source[i] != '\n') out.append('\n')
                        lineStart = display
                        continue
                    }
                }
                if (ch == '$' && source.getOrNull(i + 1) != '$') {
                    var end = i + 1
                    while (end < source.length && source[end] != '\n') {
                        if (source[end] == '\\' && end + 1 < source.length) { end += 2; continue }
                        if (source[end] == '$') break
                        end++
                    }
                    if (end < source.length && source[end] == '$' && end > i + 1 &&
                        source.getOrNull(end + 1) != '$') {
                        out.append("$$").append(source, i + 1, end).append("$$")
                        i = end + 1; lineStart = false
                        continue
                    }
                }
            }
            out.append(ch)
            i++; lineStart = ch == '\n'
        }
        return out.toString()
    }
}
