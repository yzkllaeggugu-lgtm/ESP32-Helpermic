package io.helpermic.companion.service

import android.Manifest
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import io.helpermic.companion.core.CompanionManager

/** Opt-in reconnect after device reboot; force-stop intentionally remains respected. */
class BootReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action != Intent.ACTION_BOOT_COMPLETED) return
        if (!BackgroundConnectionPrefs.bootEnabled(context) ||
            !BackgroundConnectionPrefs.connectionRequested(context)) return
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S &&
            context.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED) return
        // Android may reject boot FGS starts under policy; never crash the receiver.
        runCatching { CompanionManager.get(context).start() }
    }
}
