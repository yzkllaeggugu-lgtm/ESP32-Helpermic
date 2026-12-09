package io.helpermic.companion.net

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class ApiUrlsTest {
    @Test fun supportsLocalHttpAndRemoteHttps() {
        assertEquals("http://192.168.1.5:8080/v1/chat/completions", ApiUrls.endpoint("http://192.168.1.5:8080", "chat/completions").toString())
        assertEquals("https://api.example.com/v1/audio/transcriptions", ApiUrls.endpoint("https://api.example.com/v1/", "audio/transcriptions").toString())
    }

    @Test fun acceptsBasePathAndFullEndpointWithoutDuplicatingRoutes() {
        assertEquals("https://example.com/proxy/v1/chat/completions", ApiUrls.endpoint("https://example.com/proxy/v1/audio/transcriptions", "chat/completions").toString())
        assertEquals("http://10.0.0.1:20128/api/models", ApiUrls.endpoint("http://10.0.0.1:20128/api", "models").toString())
    }

    @Test fun rejectsAmbiguousUrlsCredentialsAndNonHttpSchemes() {
        for (url in listOf("192.168.4.1", "ftp://example.com", "https://user:pass@example.com", "https://example.com?token=secret", "https://example.com/#test", "http://example .com", "https://example.com\r\nAuthorization:x")) {
            assertThrows(IllegalArgumentException::class.java) { ApiUrls.base(url) }
        }
    }

    @Test fun acceptsEmptyKeysForLocalServersButRejectsHeaderInjection() {
        ApiUrls.validateKey("")
        ApiUrls.validateKey("local-token")
        assertThrows(IllegalArgumentException::class.java) { ApiUrls.validateKey("token\r\nX-Header:bad") }
    }
}
