package com.koral.audioplayer

object NativeBridge {
    init {
        System.loadLibrary("koral_jni")
    }

    external fun nativeInit(stateDir: String, sampleRate: Int): Boolean
    external fun nativeInitWithProfile(stateDir: String, sampleRate: Int, lowSpec: Boolean): Boolean
    external fun nativeShutdown()
    external fun nativeSetEqBand(band: Int, gainDb: Double, enabled: Boolean)
    external fun nativeSetParametricEq(
        bandCount: Int,
        gainsDb: DoubleArray,
        freqsHz: DoubleArray,
        qFactors: DoubleArray,
        filterTypes: IntArray,
        preampDb: Double,
        autoHeadroom: Boolean,
        stereoWidth: Float,
        balance: Float,
        enabled: Boolean
    )
    external fun nativeGetEmblemSpec(emblemId: String): String
    external fun nativeSetBs2bPreset(preset: Int)
    external fun nativeRenderAudio(outBuffer: FloatArray, frameCount: Int): Int
    external fun nativeTrackCount(): Int
    external fun nativeImportCuePlaylist(playlistName: String, cueText: String, baseDir: String): Int
    external fun nativeProbeCodecName(headerBytes: ByteArray, extHint: String): String
    external fun nativeScanSilencePoints(trackId: Long, interleavedPcm: FloatArray, sampleRate: Int, channels: Int): IntArray
    external fun nativeSetReplayGain(
        mode: Int,
        targetLufs: Float,
        preampDb: Float,
        fallbackGainDb: Float,
        preventClipping: Boolean,
        softLimiter: Boolean,
        isAlbumContext: Boolean,
        trackGainDb: Float,
        trackPeak: Float,
        albumGainDb: Float,
        albumPeak: Float
    )
    external fun nativeSetTrackLyricOffset(trackId: Long, offsetMs: Long): Boolean
    external fun nativeGetTrackLyricOffset(trackId: Long): Long
    external fun nativeReconfigureBuffers(
        ringBufferMs: Int,
        periodFrames: Int,
        periodCount: Int,
        decodeChunkFrames: Int,
        memoryPoolMb: Int,
        lockMemory: Boolean,
        flushDenormals: Boolean,
        posixSchedPolicy: Int,
        posixRtPriority: Int,
        posixNiceLevel: Int,
        cpuAffinity: Int,
        oboePerfMode: Int,
        oboeSharingMode: Int,
        androidBurstFrames: Int
    ): Boolean
    external fun nativePlayFile(filePath: String): Boolean
    external fun nativePausePlayback()
    external fun nativeResumePlayback()
    external fun nativeStopPlayback()
    external fun nativeSeekFrame(frameIndex: Long): Boolean
    external fun nativeIsPlaying(): Boolean
}
