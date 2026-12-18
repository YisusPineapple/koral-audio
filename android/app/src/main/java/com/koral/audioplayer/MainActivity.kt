package com.koral.audioplayer

import android.Manifest
import android.content.ComponentName
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import androidx.media3.common.Player
import androidx.media3.session.MediaController
import androidx.media3.session.SessionCommand
import androidx.media3.session.SessionToken
import com.google.common.util.concurrent.ListenableFuture
import java.util.concurrent.Executors

class MainActivity : ComponentActivity() {
    private var controllerFuture: ListenableFuture<MediaController>? = null
    private var mediaController: MediaController? = null

    private val nativeLifecycleExecutor = Executors.newSingleThreadExecutor()
    private var trackCount by mutableStateOf(0)
    private var nowPlayingTitle by mutableStateOf("Fragments of Time (24-bit Master)")
    private var nowPlayingPlaying by mutableStateOf(false)

    private val requestMinimalPermissions =
        registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { _ -> }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        requestOnlyEssentialPermissions()
        val stateDir = filesDir.absolutePath
        nativeLifecycleExecutor.execute {
            NativeBridge.nativeInit(stateDir, 48000)
            val count = NativeBridge.nativeTrackCount()
            runOnUiThread {
                if (!isFinishing && !isDestroyed) {
                    trackCount = count
                }
            }
        }

        val emblemSpec = NativeBridge.nativeGetEmblemSpec("resonance_prism")

        setContent {
            MaterialTheme(colorScheme = darkColorScheme()) {
                KoralOfflineScreen(
                    trackCount = trackCount,
                    emblemSpec = emblemSpec,
                    nowPlayingTitle = nowPlayingTitle,
                    isPlaying = nowPlayingPlaying,
                    onPrev = { mediaController?.seekToPrevious() },
                    onTogglePlay = {
                        mediaController?.let { mc ->
                            if (mc.isPlaying) mc.pause() else mc.play()
                        }
                    },
                    onNext = { mediaController?.seekToNext() },
                    onNotifPrefsUpdated = { showLike, showShuffle, showRepeat ->
                        getSharedPreferences(KoralMediaService.PREFS_NAME, Context.MODE_PRIVATE)
                            .edit()
                            .putBoolean(KoralMediaService.KEY_SHOW_LIKE, showLike)
                            .putBoolean(KoralMediaService.KEY_SHOW_SHUFFLE, showShuffle)
                            .putBoolean(KoralMediaService.KEY_SHOW_REPEAT, showRepeat)
                            .apply()
                        mediaController?.sendCustomCommand(
                            SessionCommand(KoralMediaService.COMMAND_REFRESH_NOTIF_PREFS, Bundle.EMPTY),
                            Bundle.EMPTY
                        )
                    }
                )
            }
        }
    }

    override fun onStart() {
        super.onStart()
        val sessionToken = SessionToken(this, ComponentName(this, KoralMediaService::class.java))
        val future = MediaController.Builder(this, sessionToken).buildAsync()
        controllerFuture = future
        future.addListener(
            {
                try {
                    val controller = future.get()
                    mediaController = controller
                    nowPlayingTitle = controller.mediaMetadata.title?.toString() ?: nowPlayingTitle
                    nowPlayingPlaying = controller.isPlaying
                    controller.addListener(object : Player.Listener {
                        override fun onIsPlayingChanged(isPlaying: Boolean) {
                            nowPlayingPlaying = isPlaying
                        }

                        override fun onMediaMetadataChanged(mediaMetadata: androidx.media3.common.MediaMetadata) {
                            nowPlayingTitle = mediaMetadata.title?.toString() ?: nowPlayingTitle
                        }
                    })
                } catch (_: Exception) {
                }
            },
            ContextCompat.getMainExecutor(this)
        )
    }

    override fun onStop() {
        controllerFuture?.let { MediaController.releaseFuture(it) }
        controllerFuture = null
        mediaController = null
        super.onStop()
    }

    private fun requestOnlyEssentialPermissions() {
        val needed = mutableListOf<String>()
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            if (ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                needed += Manifest.permission.POST_NOTIFICATIONS
            }
        }
        if (needed.isNotEmpty()) {
            requestMinimalPermissions.launch(needed.toTypedArray())
        }
    }

    override fun onDestroy() {
        nativeLifecycleExecutor.execute {
            NativeBridge.nativeShutdown()
        }
        nativeLifecycleExecutor.shutdown()
        super.onDestroy()
    }
}

@Composable
fun KoralOfflineScreen(
    trackCount: Int,
    emblemSpec: String,
    nowPlayingTitle: String,
    isPlaying: Boolean,
    onPrev: () -> Unit,
    onTogglePlay: () -> Unit,
    onNext: () -> Unit,
    onNotifPrefsUpdated: (Boolean, Boolean, Boolean) -> Unit
) {
    var eqEnabled by remember { mutableStateOf(false) }
    var rgAuto by remember { mutableStateOf(true) }
    var bassGain by remember { mutableFloatStateOf(0f) }
    var notifShowLike by remember { mutableStateOf(true) }
    var notifShowShuffle by remember { mutableStateOf(true) }
    var notifShowRepeat by remember { mutableStateOf(true) }
    val cfg = LocalConfiguration.current
    val haptic = LocalHapticFeedback.current
    val compactViewport = cfg.screenWidthDp <= 680 || cfg.screenHeightDp <= 520

    Scaffold { padding ->
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(padding)
                .padding(if (compactViewport) 10.dp else 16.dp),
            verticalArrangement = Arrangement.spacedBy(if (compactViewport) 10.dp else 16.dp)
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                GeometricEmblemCanvas(
                    spec = emblemSpec,
                    accent = Color(0xFF3B82F6),
                    modifier = Modifier.size(if (compactViewport) 36.dp else 48.dp)
                )
                Column {
                    Text(
                        "Koral Audio (Offline)",
                        style = if (compactViewport) MaterialTheme.typography.titleMedium else MaterialTheme.typography.headlineSmall
                    )
                    Text("$nowPlayingTitle · Tracks: $trackCount", style = MaterialTheme.typography.bodySmall)
                }
            }

            Row(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                OutlinedButton(onClick = {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    onPrev()
                }) { Text("Ant.") }
                Button(onClick = {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    onTogglePlay()
                }) { Text(if (isPlaying) "Pausar" else "Reproducir") }
                OutlinedButton(onClick = {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    onNext()
                }) { Text("Sig.") }
            }

            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                Text("31-Band Parametric EQ")
                Switch(
                    checked = eqEnabled,
                    onCheckedChange = {
                        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                        eqEnabled = it
                        NativeBridge.nativeSetEqBand(0, bassGain.toDouble(), it)
                    }
                )
            }

            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                Text("ReplayGain Auto (-18 LUFS)")
                Switch(
                    checked = rgAuto,
                    onCheckedChange = {
                        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                        rgAuto = it
                        NativeBridge.nativeSetReplayGain(
                            if (it) 3 else 0,
                            -18f,
                            0f,
                            -4f,
                            true,
                            true,
                            false,
                            -3.2f,
                            0.95f,
                            -3.2f,
                            0.95f
                        )
                    }
                )
            }

            Text("Band 1 Gain: ${String.format("%.1f", bassGain)} dB")
            Slider(
                value = bassGain,
                onValueChange = {
                    bassGain = it
                    NativeBridge.nativeSetEqBand(0, it.toDouble(), eqEnabled)
                },
                onValueChangeFinished = {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                },
                valueRange = -12f..12f
            )

            Text("Notificación: Botones extra (Like / Shuffle / Repeat)", style = MaterialTheme.typography.labelMedium)
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                FilterChip(
                    selected = notifShowLike,
                    onClick = {
                        notifShowLike = !notifShowLike
                        onNotifPrefsUpdated(notifShowLike, notifShowShuffle, notifShowRepeat)
                    },
                    label = { Text("Like") }
                )
                FilterChip(
                    selected = notifShowShuffle,
                    onClick = {
                        notifShowShuffle = !notifShowShuffle
                        onNotifPrefsUpdated(notifShowLike, notifShowShuffle, notifShowRepeat)
                    },
                    label = { Text("Shuffle") }
                )
                FilterChip(
                    selected = notifShowRepeat,
                    onClick = {
                        notifShowRepeat = !notifShowRepeat
                        onNotifPrefsUpdated(notifShowLike, notifShowShuffle, notifShowRepeat)
                    },
                    label = { Text("Repeat") }
                )
            }
        }
    }
}

/**
 * Renders the exact normalized (0..100) geometric primitive vector list from C++20 UiIdentityManager,
 * guaranteeing identical visuals across Android and Linux.
 */
@Composable
fun GeometricEmblemCanvas(spec: String, accent: Color, modifier: Modifier = Modifier) {
    Canvas(modifier = modifier) {
        val sx = size.width / 100f
        val sy = size.height / 100f
        val accentDark = accent.copy(
            red = accent.red * 0.65f,
            green = accent.green * 0.65f,
            blue = accent.blue * 0.65f
        )

        spec.lineSequence().filter { it.isNotBlank() }.forEach { line ->
            val parts = line.split("|")
            if (parts.size < 4) return@forEach
            val kind = parts[0]
            val role = parts[1]
            val radius = parts[2].toFloatOrNull() ?: 0f
            val coords = parts[3].split(";").mapNotNull { pair ->
                val xy = pair.split(",")
                if (xy.size == 2) {
                    val x = xy[0].toFloatOrNull()
                    val y = xy[1].toFloatOrNull()
                    if (x != null && y != null) x to y else null
                } else null
            }
            val color = when (role) {
                "accent" -> accent
                "accent_dark" -> accentDark
                "light" -> Color(0xFFF8FAFC)
                "gold" -> Color(0xFFFBBF24)
                else -> Color(0xFF0F172A)
            }
            when (kind) {
                "C" -> if (coords.size >= 2) {
                    drawCircle(
                        color = color,
                        radius = coords[1].first * sx,
                        center = Offset(coords[0].first * sx, coords[0].second * sy)
                    )
                }
                "R" -> if (coords.size >= 2) {
                    drawRoundRect(
                        color = color,
                        topLeft = Offset(coords[0].first * sx, coords[0].second * sy),
                        size = Size(coords[1].first * sx, coords[1].second * sy),
                        cornerRadius = CornerRadius(radius * sx, radius * sy)
                    )
                }
                "P" -> if (coords.size >= 3) {
                    val path = Path().apply {
                        moveTo(coords[0].first * sx, coords[0].second * sy)
                        for (i in 1 until coords.size) {
                            lineTo(coords[i].first * sx, coords[i].second * sy)
                        }
                        close()
                    }
                    drawPath(path = path, color = color)
                }
            }
        }
    }
}
