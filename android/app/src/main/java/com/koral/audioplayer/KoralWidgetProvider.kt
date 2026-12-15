package com.koral.audioplayer

import android.app.PendingIntent
import android.appwidget.AppWidgetManager
import android.appwidget.AppWidgetProvider
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.widget.RemoteViews
import androidx.core.content.ContextCompat

/**
 * Compact Home Screen AppWidget with direct Prev / Play-Pause / Next intents
 * forwarded to KoralMediaService without requiring extra permissions.
 */
class KoralWidgetProvider : AppWidgetProvider() {
    override fun onUpdate(context: Context, manager: AppWidgetManager, widgetIds: IntArray) {
        pushTrackUpdate(context, manager, widgetIds, "Koral Audio", "Offline · Ready")
    }

    override fun onReceive(context: Context, intent: Intent) {
        super.onReceive(context, intent)
        val serviceAction = when (intent.action) {
            ACTION_TOGGLE -> KoralMediaService.ACTION_SERVICE_TOGGLE
            ACTION_NEXT -> KoralMediaService.ACTION_SERVICE_NEXT
            ACTION_PREV -> KoralMediaService.ACTION_SERVICE_PREV
            else -> null
        }
        if (serviceAction != null) {
            val svcIntent = Intent(context, KoralMediaService::class.java).apply {
                action = serviceAction
            }
            try {
                ContextCompat.startForegroundService(context, svcIntent)
            } catch (_: Exception) {
                context.startService(svcIntent)
            }
            val manager = AppWidgetManager.getInstance(context)
            val ids = manager.getAppWidgetIds(ComponentName(context, KoralWidgetProvider::class.java))
            if (ids.isNotEmpty()) {
                val status = when (intent.action) {
                    ACTION_TOGGLE -> "Sincronizando..."
                    ACTION_NEXT -> "Siguiente pista..."
                    ACTION_PREV -> "Pista anterior..."
                    else -> "Offline"
                }
                pushTrackUpdate(context, manager, ids, "Koral Audio", status)
            }
        }
    }

    companion object {
        const val ACTION_TOGGLE = "com.koral.audioplayer.WIDGET_TOGGLE_PLAY"
        const val ACTION_NEXT = "com.koral.audioplayer.WIDGET_NEXT"
        const val ACTION_PREV = "com.koral.audioplayer.WIDGET_PREV"

        fun pushTrackUpdate(
            context: Context,
            manager: AppWidgetManager,
            widgetIds: IntArray,
            title: String,
            subtitle: String
        ) {
            for (widgetId in widgetIds) {
                val views = RemoteViews(context.packageName, R.layout.koral_widget)
                views.setTextViewText(R.id.widget_title, title)
                views.setTextViewText(R.id.widget_subtitle, subtitle)

                val openApp = PendingIntent.getActivity(
                    context,
                    0,
                    Intent(context, MainActivity::class.java),
                    PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
                )
                views.setOnClickPendingIntent(R.id.widget_title, openApp)
                views.setOnClickPendingIntent(R.id.widget_btn_prev, actionPendingIntent(context, ACTION_PREV, 1))
                views.setOnClickPendingIntent(R.id.widget_btn_play, actionPendingIntent(context, ACTION_TOGGLE, 2))
                views.setOnClickPendingIntent(R.id.widget_btn_next, actionPendingIntent(context, ACTION_NEXT, 3))

                manager.updateAppWidget(widgetId, views)
            }
        }

        private fun actionPendingIntent(context: Context, action: String, code: Int): PendingIntent {
            val intent = Intent(context, KoralWidgetProvider::class.java).apply { this.action = action }
            return PendingIntent.getBroadcast(
                context,
                code,
                intent,
                PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
            )
        }
    }
}
