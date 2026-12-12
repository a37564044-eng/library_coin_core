# LARB Mainnet Android

Build a debug APK from this directory with `./gradlew assembleDebug`. The
Android CMake project builds the `arm64-v8a` JNI library from the repository's
`src/` C++ sources; command-line translation units containing `main()` are not
linked into the shared library.

The app's `preBuild` task copies the repository-root `larb_chain.dat` into
assets without changing the source file. On first launch the app copies that
state into its private `filesDir`; subsequent launches keep the live state and
blocks written by the node. The asset is not compressed in the APK.

The repository does not publish a seed-node address. The suggested default is
`seed.larb.network:8333`; override it for a build using
`-PlarbSeedNode=HOST_OR_IPV4[:PORT]`. Seed connections use IPv4 after DNS
resolution because the current C++ P2P implementation accepts IPv4 addresses.
