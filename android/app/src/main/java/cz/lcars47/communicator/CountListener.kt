package cz.lcars47.communicator

import android.app.Notification
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification

/**
 * Privacy: reads ONLY StatusBarNotification.packageName and Notification.flags.
 * Never touches extras, ticker, title, text, sender, intents or actions. Needs in-app opt-in AND system grant.
 */
class CountListener : NotificationListenerService() {
    companion object {
        @Volatile private var instance: CountListener? = null
        val connected: Boolean get() = instance != null
        fun refreshNow() { instance?.refresh() }
    }

    override fun onListenerConnected() { instance = this; refresh() }
    override fun onListenerDisconnected() { instance = null; CountStore.clear() }
    override fun onNotificationPosted(sbn: StatusBarNotification?) { refresh() }
    override fun onNotificationRemoved(sbn: StatusBarNotification?) { refresh() }
    override fun onDestroy() { instance = null; CountStore.clear(); super.onDestroy() }

    fun refresh() {
        val prefs = Prefs(this)
        if (!prefs.notifOptIn) { CountStore.clear(); return }
        val allowed = prefs.allowedSlots()
        CountStore.setAllowed(allowed)
        if (allowed.isEmpty()) { CountStore.clear(); return }
        val active = try { activeNotifications } catch (e: Exception) { null }
        if (active == null) { CountStore.clear(); return }
        val skip = Notification.FLAG_GROUP_SUMMARY or Notification.FLAG_ONGOING_EVENT
        val pk = ArrayList<String>(active.size)
        for (sbn in active) {
            if ((sbn.notification.flags and skip) != 0) continue
            pk.add(sbn.packageName)
        }
        CountStore.setRaw(CountEngine.count(pk, allowed))
    }
}