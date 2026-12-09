package io.helpermic.companion.net

import kotlinx.coroutines.CancellationException
import org.junit.Assert.assertFalse
import org.junit.Assert.assertSame
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.IOException
import java.net.SocketException
import java.net.SocketTimeoutException

class SetupNetworkErrorsTest {
    @Test fun recognizesBoundSocketPermissionErrorsThroughTheirCauses() {
        for (detail in listOf(
            "socket failed: EPERM (Operation not permitted)",
            "connect failed: EACCES (Permission denied)",
            "Operation not permitted",
            "Permission denied",
        )) {
            val error = IOException("Failed to connect to setup network", SocketException(detail))
            assertTrue(detail, SetupNetworkErrors.isPermissionDenied(error))
        }
    }

    @Test fun doesNotTurnOrdinaryNetworkOrMalformedErrorsIntoPermissionFailures() {
        for (error in listOf(
            SocketTimeoutException("connect timed out"),
            SocketException("ECONNREFUSED (Connection refused)"),
            SocketException("ENETUNREACH (Network is unreachable)"),
            IOException("HTTP 403 Forbidden"),
            IOException("<html>malformed reply</html>"),
            IOException(),
        )) {
            assertFalse(error.toString(), SetupNetworkErrors.isPermissionDenied(error))
        }
    }

    @Test(timeout = 1000) fun cyclicCauseChainsCannotHangErrorReporting() {
        val first = IOException("connect failed")
        val second = IOException("unclassified transport failure")
        first.initCause(second)
        second.initCause(first)
        assertFalse(SetupNetworkErrors.isPermissionDenied(first))
    }

    @Test fun permissionFailureProducesTypedGuidanceAndPreservesItsCause() {
        val cause = SocketException("socket failed: EPERM (Operation not permitted)")
        val error = SetupNetworkErrors.explain(cause, vpnActive = true)
        assertTrue(error.problem.title.isNotBlank())
        assertTrue(error.problem.message.isNotBlank())
        assertTrue(error.problem.showVpnSettings)
        assertSame(cause, error.cause)
        assertSame(error, SetupNetworkErrors.explain(error, vpnActive = false))
    }

    @Test fun cancellationIsRethrownWithoutBeingPresentedAsAConnectionError() {
        val cancellation = CancellationException("user cancelled setup")
        val thrown = assertThrows(CancellationException::class.java) {
            SetupNetworkErrors.explain(cancellation, vpnActive = true)
        }
        assertSame(cancellation, thrown)
    }
}
