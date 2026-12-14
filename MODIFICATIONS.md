# ShinkiEMU Leaf adapter

The adapter under `shinki/` builds the experimental native C++ engine from
[dorakyuraduang/whitealbum2-Android](https://github.com/dorakyuraduang/whitealbum2-Android)
at `bf4c1b400962baff13213395f23c668dff7fa60c`. It runs the existing VM and
SDL software renderer on a session worker, exposes a C ABI v3 frame lease, and
uses the engine's save and preference services rooted at the selected directory.
The host can supply the entry scene and alternate script, graphics and font
archive stems. The engine still owns archive loading and patch priority.
`title_logo=standalone` selects the native standalone title logo without
pretending that an introductory chapter is installed. Automatic selection
retains the upstream introductory-chapter behavior. The option changes
only logo selection; it does not change the title menu or scenario routing.
The ABI adapter originates in the
[reviewed contributor branch](https://github.com/KeepingRunning/whitealbum2-Android/tree/0c65eec729bbf22d834242cd277159c707c7c7e6)
(`0c65eec729bbf22d834242cd277159c707c7c7e6`).
The Android shared library uses AAudio so it can be loaded without SDLActivity.

Two engine fixes accompany the adapter. The VX voice command now distinguishes
the chapter and line operands, and archive lookup accepts the case used by the
original files on a case-sensitive filesystem. The regression fixtures are
synthetic. The Vorbis decoder and preferences parser include their required
standard library headers for MSVC.
The game installation is provided by the player.

The ABI header is from Project-Shinkirou/ShinkiEMU at
`1114b4ccf772557637dc6545d153356b31c0f1c4`, with its MIT and Apache-2.0
licenses alongside the header. The engine's LICENSE, NOTICE.md and
THIRD_PARTY_NOTICES.md and the original dependency notices continue to apply.
The standalone adapter's Cargo build uses ShinkiEMU CoreKit for FFmpeg and
build support, independently of the Manager workspace.
The native engine has partial game coverage. The upstream AOT host is a
separate implementation.

## Standalone releases

The standalone release matrix covers Windows x64, Linux x64, macOS arm64/x64,
and Android arm64/x86_64. The desktop CI gate loads the ABI v3 library
and runs synthetic logo and speech regressions. Android CI checks the ELF
architecture, load alignment, and query export without executing the core.
No game files enter the build or tests.

The tag uses the [upstream native development version](https://github.com/dorakyuraduang/whitealbum2-Android/blob/bf4c1b400962baff13213395f23c668dff7fa60c/scripts/package_native_preview.py#L23)
and the Shinki release sequence: `<upstream_version>-shinki-<release_sequence>`,
for example `0.3.3-native-development-shinki-1`. The `-shinki-` marker keeps
upstream tags from triggering the owner release workflow.
The ABI plugin ID and internal package version are separate from the Git tag.

The binary release corresponds to the exact source tree at the tag in
[Project-Shinkirou/shinki-leaf](https://github.com/Project-Shinkirou/shinki-leaf).
The producer lockfile records the CoreKit revision; that revision supplies
the pinned vcpkg and FFmpeg build recipes. To relink the Android core against
a compatible FFmpeg build, configure `shinki/` with the same Android NDK
and set `LEAF_FFMPEG_ROOT` to the replacement FFmpeg headers and libraries.

## Upstream review for sequence 4

The native engine, game and platform source trees are unchanged since
bf4c1b400962baff13213395f23c668dff7fa60c. The standalone Android launcher,
its subtitle packaging and the separate port/audio.cpp implementation are
outside this native adapter. This update records the reviewed upstream revision.
