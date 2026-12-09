package io.helpermic.companion.format

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class AnswerMarkdownTest {
    @Test fun inlineDollarBecomesMarkwonMath() {
        assertEquals("Расстояние \$\$s=vt\$\$.", AnswerMarkdown.normalize("Расстояние \$s=vt\$."))
    }
    @Test fun bracketMathBlockBecomesDisplayMath() {
        assertEquals("Формула\n\$\$\n\\frac{a}{b}\n\$\$\nпосле",
            AnswerMarkdown.normalize("Формула\\[\\frac{a}{b}\\]после"))
    }
    @Test fun fencedCodeIsPreserved() {
        val markdown = "```python\nprice = '\$123'\nx = '\\(2\\)'\n```\nТеперь \$x\$"
        val output = AnswerMarkdown.normalize(markdown)
        assertTrue(output.contains("price = '\$123'"))
        assertTrue(output.contains("x = '\\(2\\)'"))
        assertTrue(output.endsWith("Теперь \$\$x\$\$"))
    }
    @Test fun inlineCodeIsPreserved() {
        assertEquals("Пример `\$x\$` и \$\$x\$\$",
            AnswerMarkdown.normalize("Пример `\$x\$` и \$x\$"))
    }
}
