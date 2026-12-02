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

// OpenSSL for Android, from scripts/build-openssl.sh
val openssl: String = (findProperty("ctOpenssl") as String?) ?: rootProject.file("build/openssl-android").absolutePath

// Friends come from the page (web/friends.html and what it needs), into the APK's assets
val webAssets = layout.buildDirectory.dir("generated/webassets")
val copyWeb by tasks.registering(Sync::class) {
    from(rootProject.file("../../web")) {
        include("friends.html", "css/**", "js/**", "fonts/**", "img/**")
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
        versionCode = ctVersion[0] * 10000 + ctVersion[1] * 100 + ctVersion[2]
        versionName = ctVersion.joinToString(".")
        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
        externalNativeBuild {
            cmake {
                arguments += listOf("-DCT_OPENSSL_ANDROID=$openssl", "-DANDROID_STL=c++_static")
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = (findProperty("ctCmakeVersion") as String?) ?: "3.22.1"
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            // Test builds for now: signed with the build machine's debug key (see mobile/README.md)
            signingConfig = signingConfigs.getByName("debug")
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
    sourceSets["main"].assets.srcDir(webAssets)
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
}
