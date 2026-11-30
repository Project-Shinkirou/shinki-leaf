use shinki_emu_build::{BuildAsset, CoreBuildManifest, configure_cmake, write_core_build_manifest};
use std::{env, error::Error, path::PathBuf};

// vcpkg supplies its own resolved copyright files via shinki-emu-ffmpeg's
// native-inputs.json. These are the notices for the vendored producer tree.
const LICENSES: &[&str] = &[
    "LICENSE",
    "NOTICE.md",
    "THIRD_PARTY_NOTICES.md",
    "MODIFICATIONS.md",
    "third_party/stb/README.md",
    "third_party/stb/stb_vorbis.c",
    "third_party/wa2_subtitles/LICENSE",
    "third_party/wa2_subtitles/FONT-NOTICE.txt",
    "third_party/wa2_subtitles/README.md",
    "third_party/wa2_subtitles/source.json",
    "third_party/ffmpeg/COPYING.LGPLv2.1",
    "third_party/ffmpeg/NOTICE.txt",
    "tools/SDL-release-2.32.10/LICENSE.txt",
    "tools/SDL-release-2.32.10/src/hidapi/LICENSE.txt",
    "tools/SDL-release-2.32.10/src/hidapi/LICENSE-bsd.txt",
    "tools/SDL-release-2.32.10/src/hidapi/LICENSE-gpl3.txt",
    "tools/SDL-release-2.32.10/src/hidapi/LICENSE-orig.txt",
    "tools/SDL-release-2.32.10/src/video/yuv2rgb/LICENSE",
    "tools/WindowsRecompTool-main/LICENSE",
    "tools/WindowsRecompTool-main/NOTICE.md",
    "tools/mojoshader-main/LICENSE.txt",
    "tools/mojoshader_assembler-main/LICENSE.txt",
    "shinki/vendor/shinki-emu-abi/LICENSE-MIT",
    "shinki/vendor/shinki-emu-abi/LICENSE-APACHE",
];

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
    for path in LICENSES {
        let source = upstream.join(path);
        println!("cargo:rerun-if-changed={}", source.display());
        manifest.licenses.push(BuildAsset {
            source: source.canonicalize()?,
            dest: format!("licenses/leaf/{path}"),
        });
    }
    write_core_build_manifest(&manifest)?;
    Ok(())
}
