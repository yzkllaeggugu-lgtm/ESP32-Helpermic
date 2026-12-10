package io.helpermic.companion.data

import org.junit.Assert.assertThrows
import org.junit.Test

class NoteLimitsTest {
    @Test fun normalMultilingualNotesAndMarkdownAreAccepted() {
        NoteLimits.check("Алгебра", "**Ответ:** формула и код")
    }
    @Test fun emptyTitlesAndOversizedDataAreRejected() {
        assertThrows(IllegalArgumentException::class.java) { NoteLimits.check("   ", "text") }
        assertThrows(IllegalArgumentException::class.java) { NoteLimits.check("a".repeat(65), "") }
        assertThrows(IllegalArgumentException::class.java) { NoteLimits.check("С".repeat(60), "") }
        assertThrows(IllegalArgumentException::class.java) { NoteLimits.check("OK", "a".repeat(8_001)) }
    }
    @Test fun externalNoteIdentifiersMustBeStrictHex() {
        assert(!NoteLimits.ID.matches("../settings"))
        assert(!NoteLimits.ID.matches("A".repeat(32)))
        assert(NoteLimits.ID.matches("a".repeat(32)))
    }
}
