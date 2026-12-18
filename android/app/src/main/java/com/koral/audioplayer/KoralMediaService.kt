package com.koral.audioplayer

import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.appwidget.AppWidgetManager
import android.content.BroadcastReceiver
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.media.AudioManager
import android.os.Build
import android.os.Bundle
import android.os.IBinder
import androidx.media3.common.C
import androidx.media3.common.MediaItem
import androidx.media3.common.MediaMetadata
import androidx.media3.common.Player
import androidx.media3.common.SimpleBasePlayer
import androidx.media3.common.util.UnstableApi
import androidx.media3.session.CommandButton
import androidx.media3.session.DefaultMediaNotificationProvider
import androidx.media3.session.MediaSession
import androidx.media3.session.MediaSessionService
import androidx.media3.session.SessionCommand
import androidx.media3.session.SessionResult
import com.google.common.util.concurrent.Futures
import com.google.common.util.concurrent.ListenableFuture

/**
 * 100% Offline MediaSessionService driving Android Lock Screen controls,
 * Persistent Shade Notification (configurable Like, Shuffle, Repeat, Seek ±10s + Prev/Play/Next),
 * Bluetooth AVRCP metadata + BecomingNoisy auto-pause, and Widget sync.
 */
@UnstableApi
class KoralMediaService : MediaSessionService() {
    private var mediaSession: MediaSession? = null
    private lateinit var offlinePlayer: OfflineQueuePlayer

    private val becomingNoisyReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            if (intent.action == AudioManager.ACTION_AUDIO_BECOMING_NOISY) {
                offlinePlayer.setPlayWhenReady(false)
            }
        }
    }

    private data class LocalQueueTrack(
        val id: String,
        val path: String,
        val title: String,
        val artist: String,
        val album: String,
        val durationMs: Long
    )

    private fun scanAppLocalAudioTracks(): MutableList<LocalQueueTrack> {
        val supportedExts = setOf("wav", "wave", "flac", "mp3", "ogg", "oga")
        val dirs = listOfNotNull(
            java.io.File(filesDir, "music"),
            getExternalFilesDir("music")
        )
        val found = mutableListOf<LocalQueueTrack>()
        for (dir in dirs) {
            if (!dir.exists() || !dir.isDirectory) continue
            val files = dir.listFiles()?.sortedBy { it.name.lowercase() } ?: continue
            for (f in files) {
                if (!f.isFile) continue
                if (f.extension.lowercase() !in supportedExts) continue
                found += LocalQueueTrack(
                    id = f.absolutePath,
                    path = f.absolutePath,
                    title = f.nameWithoutExtension,
                    artist = "Archivo local",
                    album = dir.name,
                    durationMs = 0L
                )
            }
        }
        return found
    }

    private inner class OfflineQueuePlayer : SimpleBasePlayer(mainLooper) {
        private val queue: MutableList<LocalQueueTrack> = scanAppLocalAudioTracks()
        private val favorites = mutableSetOf<String>()
        private var currentIndex = 0
        private var playing = false
        private var activeTrackPath: String? = null
        private var positionMs = 0L
        private var shuffleEnabled = false
        private var repeatModeState = Player.REPEAT_MODE_OFF

        fun isCurrentTrackLiked(): Boolean {
            val id = queue.getOrNull(currentIndex)?.id ?: return false
            return favorites.contains(id)
        }

        fun isShuffleOn(): Boolean = shuffleEnabled
        fun currentRepeatMode(): Int = repeatModeState

        fun toggleLike() {
            val id = queue.getOrNull(currentIndex)?.id ?: return
            if (!favorites.add(id)) {
                favorites.remove(id)
            }
            invalidateState()
            refreshCustomNotificationButtons()
            syncWidgetState()
        }

        fun toggleShuffle() {
            shuffleEnabled = !shuffleEnabled
            invalidateState()
            refreshCustomNotificationButtons()
        }

        fun cycleRepeatMode() {
            repeatModeState = when (repeatModeState) {
                Player.REPEAT_MODE_OFF -> Player.REPEAT_MODE_ALL
                Player.REPEAT_MODE_ALL -> Player.REPEAT_MODE_ONE
                else -> Player.REPEAT_MODE_OFF
            }
            invalidateState()
            refreshCustomNotificationButtons()
        }

        fun playFile(filePath: String) {
            val f = java.io.File(filePath)
            if (!f.isFile) return
            val existingIdx = queue.indexOfFirst { it.path == f.absolutePath }
            currentIndex = if (existingIdx >= 0) {
                existingIdx
            } else {
                queue.add(
                    LocalQueueTrack(
                        id = f.absolutePath,
                        path = f.absolutePath,
                        title = f.nameWithoutExtension,
                        artist = "Archivo local",
                        album = f.parentFile?.name ?: "",
                        durationMs = 0L
                    )
                )
                queue.lastIndex
            }
            positionMs = 0L
            playing = NativeBridge.nativePlayFile(f.absolutePath)
            activeTrackPath = if (playing) f.absolutePath else null
            invalidateState()
            refreshCustomNotificationButtons()
            syncWidgetState()
        }

        fun seekRelative(deltaMs: Long) {
            val track = queue.getOrNull(currentIndex) ?: return
            val maxDur = if (track.durationMs > 0L) track.durationMs else Long.MAX_VALUE
            positionMs = (positionMs + deltaMs).coerceIn(0L, maxDur)
            NativeBridge.nativeSeekFrame((positionMs * 48L).coerceAtLeast(0L))
            invalidateState()
        }

        override fun getState(): State {
            val mediaItems = queue.map { track ->
                MediaItemData.Builder(track.id)
                    .setMediaItem(MediaItem.Builder().setMediaId(track.id).build())
                    .setDurationUs(track.durationMs * 1000L)
                    .setMediaMetadata(
                        MediaMetadata.Builder()
                            .setTitle(track.title)
                            .setArtist(track.artist)
                            .setAlbumTitle(track.album)
                            .build()
                    )
                    .build()
            }
            return State.Builder()
                .setAvailableCommands(
                    Player.Commands.Builder()
                        .addAll(
                            Player.COMMAND_PLAY_PAUSE,
                            Player.COMMAND_SEEK_IN_CURRENT_MEDIA_ITEM,
                            Player.COMMAND_SEEK_TO_NEXT,
                            Player.COMMAND_SEEK_TO_NEXT_MEDIA_ITEM,
                            Player.COMMAND_SEEK_TO_PREVIOUS,
                            Player.COMMAND_SEEK_TO_PREVIOUS_MEDIA_ITEM,
                            Player.COMMAND_SET_SHUFFLE_MODE,
                            Player.COMMAND_SET_REPEAT_MODE,
                            Player.COMMAND_GET_CURRENT_MEDIA_ITEM,
                            Player.COMMAND_GET_TIMELINE,
                            Player.COMMAND_GET_METADATA
                        )
                        .build()
                )
                .setPlayWhenReady(playing, Player.PLAY_WHEN_READY_CHANGE_REASON_USER_REQUEST)
                .setPlaybackState(if (queue.isEmpty()) Player.STATE_IDLE else Player.STATE_READY)
                .setShuffleModeEnabled(shuffleEnabled)
                .setRepeatMode(repeatModeState)
                .setPlaylist(mediaItems)
                .setCurrentMediaItemIndex(currentIndex)
                .setContentPositionMs { positionMs }
                .build()
        }

        override fun handleSetPlayWhenReady(playWhenReady: Boolean): ListenableFuture<*> {
            val track = queue.getOrNull(currentIndex)
            if (playWhenReady && track != null) {
                if (activeTrackPath == track.path) {
                    NativeBridge.nativeResumePlayback()
                    playing = true
                } else {
                    playing = NativeBridge.nativePlayFile(track.path)
                    activeTrackPath = if (playing) track.path else null
                }
            } else {
                NativeBridge.nativePausePlayback()
                playing = false
            }
            invalidateState()
            syncWidgetState()
            return Futures.immediateVoidFuture()
        }

        override fun handleSetShuffleModeEnabled(shuffleModeEnabled: Boolean): ListenableFuture<*> {
            shuffleEnabled = shuffleModeEnabled
            invalidateState()
            refreshCustomNotificationButtons()
            return Futures.immediateVoidFuture()
        }

        override fun handleSetRepeatMode(repeatMode: Int): ListenableFuture<*> {
            repeatModeState = repeatMode
            invalidateState()
            refreshCustomNotificationButtons()
            return Futures.immediateVoidFuture()
        }

        override fun handleSeek(
            mediaItemIndex: Int,
            positionMs: Long,
            seekCommand: Int
        ): ListenableFuture<*> {
            val targetIdx = if (mediaItemIndex == C.INDEX_UNSET) {
                currentIndex
            } else if (shuffleEnabled && mediaItemIndex != currentIndex && queue.size > 1) {
                (currentIndex + 2) % queue.size
            } else {
                mediaItemIndex.coerceIn(0, (queue.size - 1).coerceAtLeast(0))
            }
            currentIndex = targetIdx
            this.positionMs = if (positionMs == C.TIME_UNSET) 0L else positionMs.coerceAtLeast(0L)
            invalidateState()
            refreshCustomNotificationButtons()
            syncWidgetState()
            return Futures.immediateVoidFuture()
        }

        fun toggleFromIntent() {
            handleSetPlayWhenReady(!playing)
        }

        fun skipNextFromIntent() {
            if (queue.isEmpty()) return
            currentIndex = if (shuffleEnabled && queue.size > 1) {
                (currentIndex + 2) % queue.size
            } else {
                (currentIndex + 1) % queue.size
            }
            positionMs = 0L
            playing = NativeBridge.nativePlayFile(queue[currentIndex].path)
            activeTrackPath = if (playing) queue[currentIndex].path else null
            invalidateState()
            refreshCustomNotificationButtons()
            syncWidgetState()
        }

        fun skipPrevFromIntent() {
            if (queue.isEmpty()) return
            currentIndex = (currentIndex - 1 + queue.size) % queue.size
            positionMs = 0L
            playing = NativeBridge.nativePlayFile(queue[currentIndex].path)
            activeTrackPath = if (playing) queue[currentIndex].path else null
            invalidateState()
            refreshCustomNotificationButtons()
            syncWidgetState()
        }

        fun syncWidgetState() {
            val track = queue.getOrNull(currentIndex) ?: return
            val manager = AppWidgetManager.getInstance(this@KoralMediaService)
            val ids = manager.getAppWidgetIds(ComponentName(this@KoralMediaService, KoralWidgetProvider::class.java))
            if (ids.isNotEmpty()) {
                val statusPrefix = if (playing) "▶ " else "⏸ "
                val likeSuffix = if (favorites.contains(track.id)) " ♥" else ""
                KoralWidgetProvider.pushTrackUpdate(
                    this@KoralMediaService,
                    manager,
                    ids,
                    track.title + likeSuffix,
                    statusPrefix + track.artist
                )
            }
        }
    }

    private val sessionCallback = object : MediaSession.Callback {
        override fun onConnect(
            session: MediaSession,
            controller: MediaSession.ControllerInfo
        ): MediaSession.ConnectionResult {
            val sessionCommands = MediaSession.ConnectionResult.DEFAULT_SESSION_COMMANDS.buildUpon()
                .add(SessionCommand(COMMAND_TOGGLE_LIKE, Bundle.EMPTY))
                .add(SessionCommand(COMMAND_TOGGLE_SHUFFLE, Bundle.EMPTY))
                .add(SessionCommand(COMMAND_CYCLE_REPEAT, Bundle.EMPTY))
                .add(SessionCommand(COMMAND_SEEK_BACK_10S, Bundle.EMPTY))
                .add(SessionCommand(COMMAND_SEEK_FWD_10S, Bundle.EMPTY))
                .add(SessionCommand(COMMAND_REFRESH_NOTIF_PREFS, Bundle.EMPTY))
                .build()
            return MediaSession.ConnectionResult.AcceptedResultBuilder(session)
                .setAvailableSessionCommands(sessionCommands)
                .build()
        }

        override fun onCustomCommand(
            session: MediaSession,
            controller: MediaSession.ControllerInfo,
            customCommand: SessionCommand,
            args: Bundle
        ): ListenableFuture<SessionResult> {
            when (customCommand.customAction) {
                COMMAND_TOGGLE_LIKE -> offlinePlayer.toggleLike()
                COMMAND_TOGGLE_SHUFFLE -> offlinePlayer.toggleShuffle()
                COMMAND_CYCLE_REPEAT -> offlinePlayer.cycleRepeatMode()
                COMMAND_SEEK_BACK_10S -> offlinePlayer.seekRelative(-10_000L)
                COMMAND_SEEK_FWD_10S -> offlinePlayer.seekRelative(10_000L)
                COMMAND_REFRESH_NOTIF_PREFS -> refreshCustomNotificationButtons()
            }
            return Futures.immediateFuture(SessionResult(SessionResult.RESULT_SUCCESS))
        }
    }

    private fun buildCustomNotificationLayout(): List<CommandButton> {
        val prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE)
        val showLike = prefs.getBoolean(KEY_SHOW_LIKE, true)
        val showShuffle = prefs.getBoolean(KEY_SHOW_SHUFFLE, true)
        val showRepeat = prefs.getBoolean(KEY_SHOW_REPEAT, true)
        val showSeek10s = prefs.getBoolean(KEY_SHOW_SEEK_10S, false)

        val buttons = mutableListOf<CommandButton>()
        if (showLike) {
            val liked = offlinePlayer.isCurrentTrackLiked()
            buttons += CommandButton.Builder()
                .setDisplayName(if (liked) "Quitar Me gusta" else "Me gusta")
                .setIconResId(if (liked) android.R.drawable.btn_star_big_on else android.R.drawable.btn_star_big_off)
                .setSessionCommand(SessionCommand(COMMAND_TOGGLE_LIKE, Bundle.EMPTY))
                .setEnabled(true)
                .build()
        }
        if (showShuffle) {
            val shuf = offlinePlayer.isShuffleOn()
            buttons += CommandButton.Builder()
                .setDisplayName(if (shuf) "Aleatorio: On" else "Aleatorio: Off")
                .setIconResId(android.R.drawable.ic_menu_sort_by_size)
                .setSessionCommand(SessionCommand(COMMAND_TOGGLE_SHUFFLE, Bundle.EMPTY))
                .setEnabled(true)
                .build()
        }
        if (showRepeat) {
            val repeatLabel = when (offlinePlayer.currentRepeatMode()) {
                Player.REPEAT_MODE_ONE -> "Repetir: Pista"
                Player.REPEAT_MODE_ALL -> "Repetir: Lista"
                else -> "Repetir: Off"
            }
            buttons += CommandButton.Builder()
                .setDisplayName(repeatLabel)
                .setIconResId(android.R.drawable.ic_menu_rotate)
                .setSessionCommand(SessionCommand(COMMAND_CYCLE_REPEAT, Bundle.EMPTY))
                .setEnabled(true)
                .build()
        }
        if (showSeek10s) {
            buttons += CommandButton.Builder()
                .setDisplayName("-10s")
                .setIconResId(android.R.drawable.ic_media_rew)
                .setSessionCommand(SessionCommand(COMMAND_SEEK_BACK_10S, Bundle.EMPTY))
                .setEnabled(true)
                .build()
            buttons += CommandButton.Builder()
                .setDisplayName("+10s")
                .setIconResId(android.R.drawable.ic_media_ff)
                .setSessionCommand(SessionCommand(COMMAND_SEEK_FWD_10S, Bundle.EMPTY))
                .setEnabled(true)
                .build()
        }
        return buttons
    }

    private fun refreshCustomNotificationButtons() {
        mediaSession?.setCustomLayout(buildCustomNotificationLayout())
    }

    override fun onCreate() {
        super.onCreate()
        ensurePlaybackChannel()

        setMediaNotificationProvider(
            DefaultMediaNotificationProvider.Builder(this)
                .setChannelId(CHANNEL_ID)
                .build()
        )

        offlinePlayer = OfflineQueuePlayer()

        val launchIntent = PendingIntent.getActivity(
            this,
            0,
            Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )

        mediaSession = MediaSession.Builder(this, offlinePlayer)
            .setCallback(sessionCallback)
            .setSessionActivity(launchIntent)
            .build()

        refreshCustomNotificationButtons()

        registerReceiver(
            becomingNoisyReceiver,
            IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY)
        )
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_SERVICE_PLAY_FILE -> intent.getStringExtra(EXTRA_FILE_PATH)?.let { offlinePlayer.playFile(it) }
            ACTION_SERVICE_TOGGLE -> offlinePlayer.toggleFromIntent()
            ACTION_SERVICE_NEXT -> offlinePlayer.skipNextFromIntent()
            ACTION_SERVICE_PREV -> offlinePlayer.skipPrevFromIntent()
            COMMAND_TOGGLE_LIKE -> offlinePlayer.toggleLike()
            COMMAND_TOGGLE_SHUFFLE -> offlinePlayer.toggleShuffle()
            COMMAND_CYCLE_REPEAT -> offlinePlayer.cycleRepeatMode()
            COMMAND_REFRESH_NOTIF_PREFS -> refreshCustomNotificationButtons()
        }
        return super.onStartCommand(intent, flags, startId)
    }

    override fun onGetSession(controllerInfo: MediaSession.ControllerInfo): MediaSession? {
        return mediaSession
    }

    override fun onBind(intent: Intent?): IBinder? {
        return super.onBind(intent)
    }

    override fun onDestroy() {
        try {
            unregisterReceiver(becomingNoisyReceiver)
        } catch (_: IllegalArgumentException) {
        }
        NativeBridge.nativeStopPlayback()
        mediaSession?.run {
            player.release()
            release()
            mediaSession = null
        }
        super.onDestroy()
    }

    private fun ensurePlaybackChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val nm = getSystemService(NotificationManager::class.java) ?: return
            val channel = NotificationChannel(
                CHANNEL_ID,
                "Koral Audio Playback",
                NotificationManager.IMPORTANCE_LOW
            ).apply {
                description = "Offline playback notification, Like/Shuffle/Repeat controls & AVRCP"
                setShowBadge(false)
            }
            nm.createNotificationChannel(channel)
        }
    }

    companion object {
        const val CHANNEL_ID = "koral_playback"
        const val PREFS_NAME = "koral_notif_prefs"
        const val KEY_SHOW_LIKE = "show_like"
        const val KEY_SHOW_SHUFFLE = "show_shuffle"
        const val KEY_SHOW_REPEAT = "show_repeat"
        const val KEY_SHOW_SEEK_10S = "show_seek_10s"

        const val ACTION_SERVICE_PLAY_FILE = "com.koral.audioplayer.SERVICE_PLAY_FILE"
        const val EXTRA_FILE_PATH = "com.koral.audioplayer.EXTRA_FILE_PATH"
        const val ACTION_SERVICE_TOGGLE = "com.koral.audioplayer.SERVICE_TOGGLE_PLAY"
        const val ACTION_SERVICE_NEXT = "com.koral.audioplayer.SERVICE_NEXT"
        const val ACTION_SERVICE_PREV = "com.koral.audioplayer.SERVICE_PREV"

        const val COMMAND_TOGGLE_LIKE = "com.koral.audioplayer.CMD_TOGGLE_LIKE"
        const val COMMAND_TOGGLE_SHUFFLE = "com.koral.audioplayer.CMD_TOGGLE_SHUFFLE"
        const val COMMAND_CYCLE_REPEAT = "com.koral.audioplayer.CMD_CYCLE_REPEAT"
        const val COMMAND_SEEK_BACK_10S = "com.koral.audioplayer.CMD_SEEK_BACK_10S"
        const val COMMAND_SEEK_FWD_10S = "com.koral.audioplayer.CMD_SEEK_FWD_10S"
        const val COMMAND_REFRESH_NOTIF_PREFS = "com.koral.audioplayer.CMD_REFRESH_NOTIF_PREFS"
    }
}
