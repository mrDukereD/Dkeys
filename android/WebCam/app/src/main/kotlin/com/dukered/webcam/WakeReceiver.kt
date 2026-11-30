package com.dukered.webcam

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.os.Build

/**
 * `adb shell am broadcast -n com.dukered.webcam/.WakeReceiver` — the PC calls it just before connecting over USB.
 * EMUI freezes the process of a background app whose camera is paused, and a connection through `adb forward`
 * (loopback) does not thaw it, while a broadcast does; the receiver then wakes the paused source.
 */
class WakeReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent?) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) StreamService.instance?.wakeFromOutside()
    }
}
