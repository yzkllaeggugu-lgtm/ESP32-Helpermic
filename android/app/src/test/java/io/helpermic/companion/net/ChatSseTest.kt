package io.helpermic.companion.net

import org.junit.Assert.*
import org.junit.Test
import java.io.IOException

class ChatSseTest {
    @Test fun streamsOnlyVisibleContent() {
        val chunks = mutableListOf<String>()
        val p = ChatSse { chunks.add(it) }
        fun event(data: String) { p.line("data: " + data); p.line("") }
        p.line(": keepalive")
        event("""{"choices":[{"delta":{"reasoning_content":"private"}}]}""")
        event("""{"choices":[{"delta":{"content":"Привет"}}]}""")
        event("""{"choices":[{"delta":{"content":" мир"}}]}""")
        event("""{"choices":[{"delta":{},"finish_reason":"stop"}]}""")
        event("[DONE]")
        assertEquals(listOf("Привет","Привет мир"), chunks)
        assertEquals("Привет мир",p.finish())
    }
    @Test fun rejectsIncompleteAndErrorStreams() {
        val p = ChatSse {}
        p.line("""data: {"choices":[{"delta":{"content":"partial"}}]}""")
        p.line("")
        assertThrows(IOException::class.java) { p.finish() }
        val e = ChatSse {}
        e.line("""data: {"error":{"message":"failure"}}""")
        assertThrows(IOException::class.java) { e.line("") }
    }
    @Test fun supportsMultilineDataAndFinalReason() {
        val p=ChatSse {}
        p.line("""data: {"choices":[""")
        p.line("""data: {"delta":{"content":"OK"},"finish_reason":"stop"}]}""")
        p.line("")
        assertEquals("OK",p.finish())
    }
}
