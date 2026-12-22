// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

// The app's version, from the top CMakeLists.txt (PSRPT_VERSION_MAJOR/MINOR/PATCH), as the desktop app's
val ctVersion: List<Int> = run {
    val text = rootProject.file("../../CMakeLists.txt").readText()
    listOf("MAJOR", "MINOR", "PATCH").map { part ->
        Regex("set\\(PSRPT_VERSION_$part (\\d+)\\)").find(text)?.groupValues?.get(1)?.toInt() ?: 0
    }
}

// The project's own signing key (scripts/android-signing-key.sh puts it into the repository's
// secrets, mobile.yml hands it over in these variables): every version signed with it installs over
// the one before, so the app can update itself. Without it (a pull request from a fork, a build of
// your own) the build machine's debug key, which no release can update.
val ctKeystore: File? = System.getenv("CT_ANDROID_KEYSTORE")
    ?.takeIf { it.isNotBlank() }
    ?.let { file(it) }
    ?.takeIf { it.isFile }

// OpenSSL for Android, from scripts/build-openssl.sh
val openssl: String = (findProperty("ctOpenssl") as String?) ?: rootProject.file("build/openssl-android").absolutePath
// libplacebo for Android, from scripts/build-placebo.sh: Settings › Picture's renderer (left out where not built)
val placebo: String = (findProperty("ctPlacebo") as String?) ?: rootProject.file("build/placebo-android").absolutePath
// The core's libraries, already fetched (mobile/scripts/fetch-sources.sh); without it CMake downloads them for each ABI
val sources: String? = findProperty("ctSources") as String?

// Friends come from the page (web/friends.html and what it needs), into the APK's assets
val webAssets = layout.buildDirectory.dir("generated/webassets")
val copyWeb by tasks.registering(Sync::class) {
    from(rootProject.file("../../web")) {
        include("friends.html", "hud.html", "looks.html", "keys.html", "clip.html", "companionsettings.html", "padpicture.html", "css/**", "js/**", "fonts/**", "img/**", "pad/**")
        // The emotes' sounds (the display plays them, web/js/emotes.js), the app's own small sounds (CtSound) and the
        // controller presses' (web/js/presssounds.js)
        include("sounds/emotes/**", "sounds/entrances/**", "sounds/*.flac")
        include("sounds/presses/presses.mp3", "sounds/presses/presses.json")
        // Going live (web/js/live/bridge.js): its pages
        include("live.html", "livesettings.html", "livescene.html", "livealerts.html", "livealertslayer.html", "livetwitch.html", "livechat.html", "looknotice.html")
    }
    // ... the desktop's own OBS pages for the scenes, the alerts and the Twitch elements, with their icons
    // (one Sync for all of web/: a second one into the same folder would delete what this one copies)
    from(rootProject.file("../../gui/res/overlay")) {
        include("scene.js", "scene.css", "alerts.js", "alerts.css", "twitch.js", "twitch.css")
        into("live/obs")
    }
    from(rootProject.file("../../gui/src/qml/scenes/AlertMotion.js")) {
        rename { "alertmotion.js" }
        into("live/obs")
    }
    from(rootProject.file("../../gui/res/twitch")) {
        include("*.svg")
        into("live/obs/twitch")
    }
    // ... and the alerts' sounds and the scenes' music
    from(rootProject.file("../../gui/res/sounds")) {
        include("*.flac")
        exclude("intro.flac")
        into("live/sounds")
    }
    // ... and the pictures of its settings' previews
    from(rootProject.file("../../gui/src/qml/scenes/preview")) {
        include("*.jpg")
        into("live/preview")
    }
    into(webAssets.map { it.dir("web") })
}
tasks.named("preBuild") { dependsOn(copyWeb) }

android {
    namespace = "net.gamernova.controltogether"
    compileSdk = 35
    ndkVersion = (findProperty("ctNdkVersion") as String?) ?: "27.2.12479018"

    defaultConfig {
        applicationId = "net.gamernova.controltogether"
        minSdk = 24
        targetSdk = 35
        // Grows with every version (1.0.1 is 10001, 1.0.2 10002, 1.1.0 10100), as Android wants of an update
        versionCode = ctVersion[0] * 10000 + ctVersion[1] * 100 + ctVersion[2]
        versionName = ctVersion.joinToString(".")
        // Whether this build can be updated by a release (signed with the project's key): Updater.kt
        buildConfigField("boolean", "PROJECT_KEY", "false")
        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
        externalNativeBuild {
            cmake {
                arguments += listOf("-DCT_OPENSSL_ANDROID=$openssl", "-DCT_PLACEBO_ANDROID=$placebo", "-DANDROID_STL=c++_static")
                sources?.let { arguments += "-DCTMOBILE_SOURCES=$it" }
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = (findProperty("ctCmakeVersion") as String?) ?: "3.22.1"
        }
    }

    signingConfigs {
        if (ctKeystore != null) {
            create("project") {
                storeFile = ctKeystore
                storePassword = System.getenv("CT_ANDROID_KEYSTORE_PASSWORD")
                keyAlias = System.getenv("CT_ANDROID_KEY_ALIAS")
                // A PKCS12 keystore (keytool's kind since Java 9) has one password for both
                keyPassword = System.getenv("CT_ANDROID_KEY_PASSWORD")?.takeIf { it.isNotEmpty() }
                    ?: System.getenv("CT_ANDROID_KEYSTORE_PASSWORD")
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            // The project's key when CI has it, else the build machine's debug key (see mobile/README.md)
            signingConfig = signingConfigs.getByName(if (ctKeystore != null) "project" else "debug")
            buildConfigField("boolean", "PROJECT_KEY", (ctKeystore != null).toString())
        }
    }

    buildFeatures {
        compose = true
        buildConfig = true
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
    packaging {
        jniLibs.useLegacyPackaging = false
    }
    // The JVM tests (app/src/test): android.jar's methods answer with nothing there instead of failing
    testOptions {
        unitTests.isReturnDefaultValues = true
    }
    sourceSets["main"].assets.srcDir(webAssets)
    // The intro film (mobile/intro/raw), shared with the iOS app
    sourceSets["main"].res.srcDir(rootProject.file("../intro"))
}

dependencies {
    implementation(platform("androidx.compose:compose-bom:2024.12.01"))
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.foundation:foundation")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("androidx.core:core-ktx:1.15.0")
    implementation("androidx.lifecycle:lifecycle-runtime-ktx:2.8.7")
    implementation("androidx.webkit:webkit:1.12.1")
    implementation("androidx.camera:camera-core:1.4.1")
    implementation("androidx.camera:camera-camera2:1.4.1")
    implementation("androidx.camera:camera-lifecycle:1.4.1")
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.9.0")
    // Friends' news while the app is closed: Android's periodic work (FriendsNotify, FriendsCheck)
    implementation("androidx.work:work-runtime-ktx:2.10.0")
    testImplementation("junit:junit:4.13.2")
}
