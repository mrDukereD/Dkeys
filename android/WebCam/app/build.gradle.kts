plugins {
    id("com.android.application")
}

android {
    namespace = "com.dukered.webcam"
    compileSdk = 36

    defaultConfig {
        applicationId = "com.dukered.webcam"
        minSdk = 21  // Monitor mode works from Android 5.0; camera and screen need 10+ (checked at runtime)
        targetSdk = 36
        versionCode = 1
        versionName = "0.1"
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"))
            // Sideloaded over adb, never published: debug key, so release installs over debug.
            signingConfig = signingConfigs.getByName("debug")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

// No AndroidX: framework APIs only, the APK stays tiny.
