plugins {
    id("com.android.application")
}

android {
    namespace = "com.payment.song.capturedebug"
    compileSdk = 34

    ndkVersion = "28.0.13004108"

    defaultConfig {
        applicationId = "com.payment.song.capturedebug"
        minSdk = 24
        targetSdk = 34
        versionCode = 2
        versionName = "1.1-40.9.0"
        ndk {
            // 抖音 40.9.0 只提供 arm64-v8a，收敛 ABI 省一半编译时间
            abiFilters += listOf("arm64-v8a")
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    // ShadowHook(prefab) 暴露 native 头/库给 CMake
    buildFeatures {
        prefab = true
    }

    // LSPosed 从 base.apk!/lib/<abi> 直接加载模块 so，要求 so 不压缩且页对齐
    packaging {
        jniLibs {
            useLegacyPackaging = false
        }
    }

    signingConfigs {
        create("ci") {
            // CI 环境下用工作流生成的 keystore；本地无 keystore 时回退 debug 默认值
            val ksPath = System.getenv("SIGN_KEYSTORE") ?: "${System.getProperty("user.home")}/.android/debug.keystore"
            storeFile = file(ksPath)
            storePassword = System.getenv("SIGN_STORE_PASSWORD") ?: "android"
            keyAlias = System.getenv("SIGN_KEY_ALIAS") ?: "androiddebugkey"
            keyPassword = System.getenv("SIGN_KEY_PASSWORD") ?: "android"
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName("ci")
        }
        debug {
            signingConfig = signingConfigs.getByName("ci")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    lint {
        abortOnError = false
        checkReleaseBuilds = false
    }
}

dependencies {
    compileOnly("de.robv.android.xposed:api:82")
    // 字节开源 inline hook 引擎：arm64 用 4 字节近跳，能安全 hook 12 字节小函数
    // (SSL_CTX_set_custom_verify) 而不破坏相邻函数
    implementation("com.bytedance.android:shadowhook:2.0.0")
}