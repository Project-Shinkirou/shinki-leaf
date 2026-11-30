use shinki_emu_build::{CoreBuildManifest, configure_cmake, write_core_build_manifest};
use std::{env, error::Error, path::PathBuf};

fn main() -> Result<(), Box<dyn Error>> {
    let root = PathBuf::from(env::var("CARGO_MANIFEST_DIR")?);
    let target = env::var("TARGET")?;
    let mut definitions = vec![(
        "LEAF_FFMPEG_ROOT".into(),
        env::var("DEP_SHINKI_FFMPEG_ROOT")?,
    )];
    if target.ends_with("-linux-android") {
        let arch = match target.split('-').next() {
            Some("aarch64") => "arm64-v8a",
            Some("x86_64") => "x86_64",
            _ => return Err(format!("Unsupported Android target {target}").into()),
        };
        let toolchain =
            shinki_emu_build::android_ndk()?.join("build/cmake/android.toolchain.cmake");
        definitions.extend([
            (
                "CMAKE_TOOLCHAIN_FILE".into(),
                toolchain.display().to_string(),
            ),
            ("ANDROID_ABI".into(), arch.into()),
            ("ANDROID_PLATFORM".into(), "android-28".into()),
            ("ANDROID_STL".into(), "c++_static".into()),
        ]);
    }
    let upstream = root.parent().ok_or("missing engine tree")?;
    for dir in [
        "engine",
        "game",
        "platform",
        "third_party",
        "tools/SDL-release-2.32.10",
    ] {
        println!("cargo:rerun-if-changed={}", upstream.join(dir).display());
    }
    let build = configure_cmake(&root, &definitions, &["install"])?;
    let library = if target.contains("windows") {
        "bin/shinki_emu_whitealbum2.dll"
    } else if target.contains("apple") {
        "lib/libshinki_emu_whitealbum2.dylib"
    } else {
        "lib/libshinki_emu_whitealbum2.so"
    };
    let mut manifest = CoreBuildManifest::new("whitealbum2-Android", "native-shared")?;
    manifest.native_library = Some(build.join("install").join(library).canonicalize()?);
    write_core_build_manifest(&manifest)?;
    Ok(())
}
