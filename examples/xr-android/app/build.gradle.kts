plugins {
    id("com.android.application")
}
android {
    namespace = "com.evan.evan_android"
    compileSdk {
        version = release(36) {
            minorApiLevel = 1
        }
    }

    flavorDimensions += "device"

    productFlavors {
        create("quest") {
            dimension = "device"
        }
        create("pico") {
            dimension = "device"
        }
    }

    sourceSets {
        getByName("main") {
            assets.srcDirs("assets", "../../common/assets")
            manifest.srcFile("AndroidManifest.xml")
        }

        getByName("pico") {
            manifest.srcFile("AndroidManifest-pico.xml")
        }
    }

    defaultConfig {
        applicationId = "com.evan.evan_android"
        minSdk = 29
        targetSdk = 36
        versionCode = 1
        versionName = "1.0"

        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
        externalNativeBuild {
            cmake {
                cppFlags += "-std=c++20"
                arguments.add("-DANDROID_STL=c++_shared")
                arguments.add("-DANDROID_USE_LEGACY_TOOLCHAIN_FILE=OFF")
            }
        }
        ndk {
            abiFilters += listOf("arm64-v8a")
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
    externalNativeBuild {
        cmake {
            path = file("cpp/CMakeLists.txt")
            version = "3.31.5"
        }
    }
    sourceSets {
        getByName("main") {
            assets.srcDirs("assets", "../../common/assets")
            manifest.srcFile("AndroidManifest.xml")
        }
    }
    buildFeatures {
        viewBinding = true
    }
}

dependencies {
    implementation(libs.androidx.core.ktx)
    implementation(libs.androidx.appcompat)
    implementation(libs.material)
    implementation(libs.androidx.constraintlayout)
    testImplementation(libs.junit)
    androidTestImplementation(libs.androidx.junit)
    androidTestImplementation(libs.androidx.espresso.core)
}
