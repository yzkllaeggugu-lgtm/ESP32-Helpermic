package io.helpermic.companion.service

import android.content.Context

/** Stores non-secret user opt-in flags; API credentials remain encrypted separately. */
object BackgroundConnectionPrefs {
    private const val FILE = "helpermic_background_service"
    private const val CONNECTION = "connection_requested"
    private const val START_ON_BOOT = "start_after_reboot"
    private const val KEEP_CPU_AWAKE = "keep_cpu_awake"

    private fun prefs(context: Context) =
        context.applicationContext.getSharedPreferences(FILE, Context.MODE_PRIVATE)

    fun connectionRequested(context: Context) = prefs(context).getBoolean(CONNECTION, false)

    fun setConnectionRequested(context: Context, enabled: Boolean) {
        check(prefs(context).edit().putBoolean(CONNECTION, enabled).commit()) {
            "Не удалось сохранить состояние фонового подключения"
        }
    }

    fun bootEnabled(context: Context) = prefs(context).getBoolean(START_ON_BOOT, false)

    fun setBootEnabled(context: Context, enabled: Boolean) {
        check(prefs(context).edit().putBoolean(START_ON_BOOT, enabled).commit()) {
            "Не удалось сохранить автозапуск"
        }
    }

    fun keepCpuAwake(context: Context) = prefs(context).getBoolean(KEEP_CPU_AWAKE, true)

    fun setKeepCpuAwake(context: Context, enabled: Boolean) {
        check(prefs(context).edit().putBoolean(KEEP_CPU_AWAKE, enabled).commit()) {
            "Не удалось сохранить режим энергопотребления"
        }
    }
}
