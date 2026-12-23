import java.io.File

plugins {
    id("com.android.application")
}

val versionFile = rootProject.file("../VERSION")
val rawVersion = if (versionFile.exists()) versionFile.readText().trim() else "1.1.0"

fun computeVersionCode(ver: String): Int {
    val m = Regex("""^(\d+)\.(\d+)\.(\d+)(?:-r(\d+))?""").find(ver) ?: return 1
    val major = m.groupValues[1].toIntOrNull() ?: 1
    val minor = m.groupValues[2].toIntOrNull() ?: 0
    val patch = m.groupValues[3].toIntOrNull() ?: 0
    val rev = if (m.groupValues[4].isNotEmpty()) (m.groupValues[4].toIntOrNull() ?: 0) else 99
    return major * 1000000 + minor * 10000 + patch * 100 + rev
}

android {
    namespace = "com.halfkite.kwifi"
    compileSdk = 36

    defaultConfig {
        applicationId = "com.halfkite.kwifi"
        minSdk = 26
        targetSdk = 35
        versionCode = computeVersionCode(rawVersion)
        versionName = rawVersion
    }

    buildFeatures {
        aidl = true
        buildConfig = true
    }
    sourceSets["main"].jniLibs.srcDir(layout.buildDirectory.dir("traffic/lib"))

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    signingConfigs {
        val ksPath = System.getenv("KWIFI_KEYSTORE_PATH")
        if (!ksPath.isNullOrBlank() && File(ksPath).exists()) {
            create("releaseCustom") {
                storeFile = File(ksPath)
                storePassword = System.getenv("KWIFI_KEYSTORE_PASSWORD") ?: ""
                keyAlias = System.getenv("KWIFI_KEY_ALIAS") ?: ""
                keyPassword = System.getenv("KWIFI_KEY_PASSWORD") ?: ""
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
            val custom = signingConfigs.findByName("releaseCustom")
            signingConfig = custom ?: signingConfigs.getByName("debug")
        }
        debug {
            isMinifyEnabled = false
        }
    }

    packaging {
        resources {
            excludes += setOf(
                "META-INF/*.version",
                "META-INF/*.kotlin_module",
                "META-INF/AL2.0",
                "META-INF/LGPL2.1",
                "kotlin/**",
                "DebugProbesKt.bin"
            )
        }
    }
}

// The VPN must always ship with a forwarding engine, including local debug builds.
val stackDir = rootProject.file("netstack")
val ndkDir = System.getenv("ANDROID_NDK_HOME")?.let { file(it) }
    ?: rootProject.file("build/android-ndk-r28c").takeIf { it.isDirectory }
    ?: androidComponents.sdkComponents.sdkDirectory.get().asFile.resolve("ndk/28.2.13676358")
val host = when {
    File.separator == "\\" -> "windows-x86_64"
    System.getProperty("os.name").startsWith("Mac") -> "darwin-x86_64"
    else -> "linux-x86_64"
}
val clang = ndkDir.resolve("toolchains/llvm/prebuilt/$host/bin/" +
    if (host.startsWith("windows")) "clang.exe" else "clang")
val goTool = System.getenv("GOROOT")?.let { File(it,"bin/go" + if (host.startsWith("windows")) ".exe" else "").absolutePath }
    ?: "go"
mapOf(
    "arm64-v8a" to ("arm64" to "aarch64-linux-android"),
    "armeabi-v7a" to ("arm" to "armv7a-linux-androideabi"),
    "x86_64" to ("amd64" to "x86_64-linux-android"),
    "x86" to ("386" to "i686-linux-android")
).forEach { (abi, spec) ->
    val library = layout.buildDirectory.file("traffic/lib/$abi/libkwtraffic.so")
    val compileTraffic = tasks.register<Exec>("buildTraffic" + abi.replace("-", "")) {
        inputs.files(fileTree(stackDir) { exclude("*_test.go") })
        outputs.file(library)
        workingDir(stackDir)
        environment("GOOS", "android")
        environment("GOARCH", spec.first)
        environment("CGO_ENABLED", "1")
        environment("CC", "\"${clang.absolutePath}\" --target=${spec.second}29")
        if (spec.first == "arm") environment("GOARM", "7")
        commandLine(goTool, "build", "-mod=readonly", "-trimpath", "-buildmode=c-shared",
            "-ldflags=-s -w -extldflags=-Wl,-z,max-page-size=16384", "-o", library.get().asFile.absolutePath, ".")
        doFirst {
            check(clang.isFile) { "Install Android NDK r28c or set ANDROID_NDK_HOME" }
            library.get().asFile.parentFile.mkdirs()
        }
    }
    tasks.named("preBuild").configure { dependsOn(compileTraffic) }
}

// Check the packaged manifest after merging, shrinking and resolving applicationId.
val buildToolsDir = androidComponents.sdkComponents.sdkDirectory.map {
    it.dir("build-tools/" + android.buildToolsVersion)
}
val releaseApk = layout.buildDirectory.file("outputs/apk/release/app-release.apk")
val shizukuAuthority = android.defaultConfig.applicationId + ".shizuku"
val verifyShizukuProvider by tasks.registering {
    dependsOn("packageRelease")
    inputs.file(releaseApk)
    doLast {
        val binary = if (File.separator == "\\") "aapt2.exe" else "aapt2"
        val tool = buildToolsDir.get().file(binary).asFile
        val dump = ProcessBuilder(tool.absolutePath, "dump", "xmltree",
            releaseApk.get().asFile.absolutePath, "--file", "AndroidManifest.xml")
            .redirectErrorStream(true).start()
        val xml = dump.inputStream.bufferedReader().use { it.readText() }
        check(dump.waitFor() == 0) { xml }
        val provider = xml.split("E: provider ").drop(1)
            .map { it.substringBefore("E: ") }
            .singleOrNull { it.contains("\"rikka.shizuku.ShizukuProvider\"") }
            ?: error("Missing or duplicate ShizukuProvider in release APK")
        fun attribute(name: String, value: String) = provider.lineSequence()
            .any { it.contains(":$name(") && it.substringAfter(")=").substringBefore(" ") == value }
        check(attribute("authorities", "\"$shizukuAuthority\"") &&
            attribute("permission", "\"android.permission.INTERACT_ACROSS_USERS_FULL\"") &&
            attribute("enabled", "true") && attribute("exported", "true") &&
            attribute("multiprocess", "false") &&
            xml.contains("\"moe.shizuku.manager.permission.API_V23\"")) {
            "ShizukuProvider configuration is invalid in the release APK"
        }
    }
}

tasks.matching { it.name == "assembleRelease" }.configureEach {
    dependsOn(verifyShizukuProvider)
}

dependencies {
    implementation("dev.rikka.shizuku:api:13.1.5")
    implementation("dev.rikka.shizuku:provider:13.1.5")
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.robolectric:robolectric:4.15.1")
}
