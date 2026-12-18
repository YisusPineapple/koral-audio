plugins {
    id("com.android.application") version "8.5.0"
    id("org.jetbrains.kotlin.android") version "2.0.0"
    id("org.jetbrains.kotlin.plugin.compose") version "2.0.0"
}

android {
    namespace = "com.koral.audioplayer"
    compileSdk = 35

    val enableSplitApks = project.hasProperty("splitApks") &&
        project.property("splitApks").toString().equals("true", ignoreCase = true)

    defaultConfig {
        applicationId = "com.koral.audioplayer"
        minSdk = 24
        targetSdk = 35
        versionCode = 10000
        versionName = "1.0.0"

        externalNativeBuild {
            cmake {
                cppFlags += listOf("-std=c++20", "-O2")
                arguments += listOf("-DKORAL_BUILD_LINUX=OFF", "-DKORAL_BUILD_TESTS=OFF", "-DKORAL_BUILD_BENCH=OFF")
            }
        }
        if (!enableSplitApks) {
            ndk {
                abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64", "x86")
            }
        }
    }

    splits {
        abi {
            isEnable = enableSplitApks
            reset()
            include("arm64-v8a", "armeabi-v7a", "x86_64", "x86")
            isUniversalApk = true
        }
    }

    val ksPath = System.getenv("KORAL_KEYSTORE_PATH")
    val hasReleaseKeystore = !ksPath.isNullOrBlank() && file(ksPath).exists()
    signingConfigs {
        if (hasReleaseKeystore) {
            create("release") {
                storeFile = file(ksPath!!)
                storePassword = System.getenv("KORAL_KEYSTORE_PASSWORD")
                keyAlias = System.getenv("KORAL_KEY_ALIAS")
                keyPassword = System.getenv("KORAL_KEY_PASSWORD")
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            if (hasReleaseKeystore) {
                signingConfig = signingConfigs.getByName("release")
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("../../CMakeLists.txt")
            version = "3.22.1"
        }
    }

    buildFeatures {
        compose = true
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
}

dependencies {
    implementation("androidx.core:core-ktx:1.13.1")
    implementation("androidx.activity:activity-compose:1.9.1")
    implementation(platform("androidx.compose:compose-bom:2024.06.00"))
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.media3:media3-session:1.4.0")
}
