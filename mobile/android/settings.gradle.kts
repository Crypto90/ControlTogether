// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// Maven Central through Google's copy of it first: Maven Central itself turns build machines away
// with "Too Many Requests" when they ask often (GitHub's runners do), and the copy has the same files
val centralCopy = "https://maven-central.storage-download.googleapis.com/maven2/"

pluginManagement {
    repositories {
        google()
        maven("https://maven-central.storage-download.googleapis.com/maven2/")
        mavenCentral()
        gradlePluginPortal()
    }
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        maven(centralCopy)
        mavenCentral()
    }
}
rootProject.name = "ControlTogether"
include(":app")
