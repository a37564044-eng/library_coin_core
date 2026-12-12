import org.gradle.api.tasks.Copy

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

val chainFile = rootProject.file("../larb_chain.dat")
val copyMainnetChain by tasks.registering(Copy::class) {
    from(chainFile)
    into(layout.projectDirectory.dir("src/main/assets"))
    rename { "larb_chain.dat" }
    doFirst {
        check(chainFile.isFile) {
            "Required mainnet state is missing: ${chainFile.absolutePath}"
        }
    }
}

tasks.named("preBuild").configure {
    dependsOn(copyMainnetChain)
}

val defaultSeedNode = providers.gradleProperty("larbSeedNode")
    .orElse("seed.larb.network")
    .get()
    .replace("\\", "\\\\")
    .replace("\"", "\\\"")

android {
    namespace = "com.larb.node"
    compileSdk = 35
    ndkVersion = "27.2.12479018"

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }

    defaultConfig {
        applicationId = "com.larb.node"
        minSdk = 24
        targetSdk = 35
        versionCode = 1
        versionName = "1.0"

        buildConfigField("String", "DEFAULT_SEED_NODE", "\"$defaultSeedNode\"")

        externalNativeBuild {
            cmake {
                cppFlags += listOf("-std=c++17")
                arguments += listOf("-DANDROID_STL=c++_shared")
            }
        }

        ndk {
            abiFilters += "arm64-v8a"
        }
    }

    androidResources {
        noCompress += "dat"
    }

    buildFeatures {
        buildConfig = true
        prefab = true
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }
}

dependencies {
    implementation("com.android.ndk.thirdparty:openssl:1.1.1q-beta-1")
}
