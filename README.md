<img src="https://raw.githubusercontent.com/pytgcalls/ntgcalls/master/.github/images/banner.png" alt="pytgcalls logo" />
<p align="center">
    <b>A Native Implementation of Telegram Calls in a seamless way.</b>
    <br>
    <a href="https://github.com/pytgcalls/ntgcalls/tree/master/examples">
        Examples
    </a>
    •
    <a href="https://pytgcalls.github.io/">
        Documentation
    </a>
    •
    <a href="https://pypi.org/project/ntgcalls/">
        PyPi
    </a>
    •
    <a href="https://www.npmjs.com/package/ntgcalls">
        npm
    </a>
    •
    <a href="https://crates.io/crates/ntgcalls">
        crates.io
    </a>
    •
    <a href="https://central.sonatype.com/artifact/io.github.pytgcalls/ntgcalls">
        Maven Central
    </a>
    •
    <a href="https://github.com/pytgcalls/ntgcalls/releases">
        Releases
    </a>
    •
    <a href="https://t.me/pytgcallsnews">
        Channel
    </a>
    •
    <a href="https://t.me/pytgcallschat">
        Chat
    </a>
</p>

# NTgCalls [![Release](https://img.shields.io/github/v/release/pytgcalls/ntgcalls?include_prereleases&logo=github&logoColor=%23959DA5&label=release&labelColor=%23282f37)](https://github.com/pytgcalls/ntgcalls/releases) [![PyPI - Downloads](https://img.shields.io/pepy/dt/ntgcalls?logo=python&logoColor=%23959DA5&label=pypi&labelColor=%23282f37&color=%2328A745)](https://pepy.tech/project/ntgcalls) [![npm - Downloads](https://img.shields.io/npm/dm/ntgcalls?logo=npm&logoColor=%23959DA5&label=npm&labelColor=%23282f37&color=%2328A745)](https://www.npmjs.com/package/ntgcalls) [![Crates.io - Downloads](https://img.shields.io/crates/d/ntgcalls?logo=rust&logoColor=%23959DA5&label=crates.io&labelColor=%23282f37&color=%2328A745)](https://crates.io/crates/ntgcalls) [![OpenSSF Scorecard](https://img.shields.io/ossf-scorecard/github.com/pytgcalls/ntgcalls?logo=openssf&logoColor=%23959DA5&label=scorecard&labelColor=%23282f37)](https://scorecard.dev/viewer/?uri=github.com/pytgcalls/ntgcalls) [![OpenSSF Best Practices](https://img.shields.io/cii/level/18168?logo=openssf&logoColor=%23959DA5&label=best%20practices&labelColor=%23282f37)](https://www.bestpractices.dev/projects/18168)

NTgCalls is a lightweight open-source library for media streaming in Telegram calls. Built from scratch in C++ with WebRTC & Boost, it prioritizes accessibility to developers and resource efficiency.

|                                                                                     Powerful                                                                                      |                                                                                            Simple                                                                                            |                                                                                                   Light                                                                                                    |
|:---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------:|:--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------:|:----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------:|
| <img src="https://raw.githubusercontent.com/pytgcalls/ntgcalls/master/.github/images/fast.gif" width=150 alt="Fast Logo"/><br>Built from scratch in C++ using Boost and libwebrtc | <img src="https://raw.githubusercontent.com/pytgcalls/ntgcalls/master/.github/images/simple.gif" width=150 alt="Simple Logo"/><br>Simple Python, Node.js, Rust, GO, C Bindings and Java for Android SDK<br> | <img src="https://raw.githubusercontent.com/pytgcalls/ntgcalls/master/.github/images/light.gif" width=150 alt="Light logo"/><br>We removed anything that could burden the library, keeping every binding a thin layer over the same native core |

## Build Status
| Architecture |                                                                   Windows                                                                   |                                                                Linux                                                                |                                                                  MacOS                                                                  |
|:------------:|:-------------------------------------------------------------------------------------------------------------------------------------------:|:-----------------------------------------------------------------------------------------------------------------------------------:|:---------------------------------------------------------------------------------------------------------------------------------------:|
|    x86_64    |   ![BUILD](https://img.shields.io/badge/build-passing-dark_green?logo=windows11&logoColor=%23959DA5&labelColor=%23282f37&color=%2328A745)   | ![BUILD](https://img.shields.io/badge/build-passing-dark_green?logo=linux&logoColor=%23959DA5&labelColor=%23282f37&color=%2328A745) | ![BUILD](https://img.shields.io/badge/build-unsupported-dark_green?logo=apple&logoColor=%23959DA5&labelColor=%23282f37&color=%23959DA5) |
|    ARM64     | ![BUILD](https://img.shields.io/badge/build-unsupported-dark_green?logo=windows11&logoColor=%23959DA5&labelColor=%23282f37&color=%23959DA5) | ![BUILD](https://img.shields.io/badge/build-passing-dark_green?logo=linux&logoColor=%23959DA5&labelColor=%23282f37&color=%2328A745) |   ![BUILD](https://img.shields.io/badge/build-passing-dark_green?logo=apple&logoColor=%23959DA5&labelColor=%23282f37&color=%2328A745)   |

## Features
- Pre-built binaries for macOS (arm64-v8a), Linux (x86_64, arm64-v8a, glibc and musl), Windows (x86_64), and Android (x86, 86_64, arm64-v8a, armv7)
- Call flexibility: Group and private call support
- Media controls: pause/resume and mute/unmute
- Codec compatibility: H.264, HEVC (H.265), VP8, VP9, AV1, AAC, MP3, Opus
- Content sharing: Screen streaming, Microphone and Camera streaming
- Pre-built wheels for Python, npm packages for Node.js, crates for Rust & AAR SDK library for Android

## Benchmarks
<img src="https://raw.githubusercontent.com/pytgcalls/ntgcalls/master/.github/images/benchmark.svg" alt="CPU used by NTgCalls, MadelineProto, the official tgcalls, aytgcalls and gotgcall in Telegram group calls" />

CPU used while streaming the same 48 kHz stereo audio into group calls, as a share of one core. In brackets: CPU used compared with NTgCalls.

<!-- benchmark:start -->
| Calls | Source | NTgCalls | [MadelineProto](https://github.com/danog/MadelineProto) | [Official tgcalls](https://github.com/TelegramMessenger/tgcalls) | [aytgcalls](https://github.com/Sinchu-xD/aytgcalls) | [gotgcall](https://github.com/annihilatorrrr/gotgcall) |
| :-----: | :------- | :------: | :------: | :------: | :------: | :------: |
| 1 | PCM | **1.15%** | 1.36% (1.2×) | 1.62% (1.4×) | 17.9% (16×) | 1.20% (1.0×) |
| 1 | Opus | **0.70%** | 0.92% (1.3×) | 2.28% (3.3×) | 19.4% (28×) | 1.22% (1.7×) |
| 5 | PCM | **4.00%** | 5.05% (1.3×) | 5.19% (1.3×) | 82.9% (21×) | 4.05% (1.0×) |
| 5 | Opus | **1.80%** | 2.48% (1.4×) | 8.47% (4.7×) | 93.4% (52×) | 5.07% (2.8×) |
<!-- benchmark:end -->

- **Precision:** the same test can change by 20% or more during the day. All the results were taken in one evening, except those of the official tgcalls and the aytgcalls result with 1 Opus call, which were taken earlier the same day: in the evening, aytgcalls did not connect with that source.
- **Opus sources** (WebM, Ogg, most YouTube streams) are sent by NTgCalls without re-encoding, at their original bitrate: 148 kbps in this test, against the 32 kbps sent by the official engine. The official engine only accepts PCM, so its Opus rows are its PCM result plus the 0.7% of CPU per call that FFmpeg spends decoding each stream in real time.
- **Memory** added by one call and by five calls with a PCM source: about 59 and 65 MiB with NTgCalls, 10 and 20 MiB with MadelineProto, 10 and 19 MiB with the official engine, 66 and 294 MiB with aytgcalls, 5 MiB in both cases with gotgcall. The FFmpeg processes started by MadelineProto and gotgcall are not included. Much of the memory used by NTgCalls is the GPU drivers, loaded once at the first call.
- **Versions:** NTgCalls 4.0 with Py-TgCalls 4.0 on Python 3.15, MadelineProto 8.26.0, aytgcalls 0.7.0 and gotgcall at commit `cd38866`, on an AMD Ryzen 7 7700X with Linux. The scripts and the steps to repeat the test are in [benchmarks](benchmarks/README.md).

## Installing
Prebuilt packages are published for every supported language, so most users never need to compile anything.

| Language          | Package                                                                                              | Install                          |
|:------------------|:-----------------------------------------------------------------------------------------------------|:---------------------------------|
| Python            | [ntgcalls](https://pypi.org/project/ntgcalls/)                                                        | `pip install ntgcalls`           |
| Node.js           | [ntgcalls](https://www.npmjs.com/package/ntgcalls)                                                    | `npm install ntgcalls`           |
| Rust              | [ntgcalls](https://crates.io/crates/ntgcalls)                                                         | `cargo add ntgcalls`             |
| Java (Android)    | [io.github.pytgcalls:ntgcalls](https://central.sonatype.com/artifact/io.github.pytgcalls/ntgcalls)    | Gradle dependency                |
| C, C++ and Go     | [Release archives](https://github.com/pytgcalls/ntgcalls/releases)                                    | Download the shared or static zip |

## Building from source
Prerequisites are listed in the
[Build Guide](https://pytgcalls.github.io/NTgCalls/Build%20Guide#Installing=Prerequisites).
All commands are run from the root of the repository.

| Target       | Command                                    | Output                                     |
|:-------------|:-------------------------------------------|:-------------------------------------------|
| Python       | `python3 setup.py install`                 | Installed in the current environment       |
| Node.js      | `python3 setup.py build_lib --target=node` | `targets/node/build/Release/ntgcalls.node` |
| C and C++    | `python3 setup.py build_lib`               | `shared-output` and `static-output`        |

The C target builds both the shared and the static library in a single run. Each output directory also
contains an `include` folder with the headers to add to your project.

The Rust bindings do not build the native library: the `ntgcalls-sys` build script downloads the matching
static libraries from the GitHub release for your platform. Set `NTGCALLS_RELEASE_BASE` to build against a
local release instead.

<details>
<summary><b>Using the library from Go</b></summary>

> [!WARNING]
> Static linking for Windows is not supported yet since our library is built with MSVC and Go uses MinGW for static linking.
> More info can be found [here](https://github.com/golang/go/issues/63903)

Go consumes the C bindings through an example project in `./examples/go/`:
1. Download the **shared** or **static** release from the [Releases](https://github.com/pytgcalls/ntgcalls/releases) page
2. Copy `ntgcalls.h` into `./examples/go/ntgcalls/`
3. Copy the remaining files into `./examples/go/`
    * `ntgcalls.dll` or `ntgcalls.lib` on Windows amd64
    * `libntgcalls.so` or `libntgcalls.a` on Linux amd64
    * `libntgcalls.dylib` or `libntgcalls.a` on macOS
4. Run `go build` or `go run .` with `CGO_ENABLED=1`
    * `$env:CGO_ENABLED=1; go run .` on Windows PowerShell
    * `CGO_ENABLED=1 go run .` on UNIX

</details>

## Key Contributors
* <b><a href="https://github.com/Laky-64">@Laky-64</a> (DevOps Engineer, Software Architect, Porting Engineer):</b>
    * Played a crucial role in developing NTgCalls.
    * Created the Python Bindings that made the library accessible to Python developers.
    * Developed the C Bindings, enabling the library's use in various environments.
* <b><a href="https://github.com/dadadani">@dadadani</a> (Senior C++ Developer, Performance engineer):</b>
    * Contributed to setting up CMakeLists and integrating with pybind11,
      greatly simplifying the library's usage for C++ developers.
* <b><a href="https://github.com/kuogi">@kuogi</a> (Senior UI/UX designer, Documenter):</b>
    * As a Senior UI/UX Designer, Kuogi has significantly improved the user interface of our documentation,
      making it more visually appealing and user-friendly.
    * It Has also played a key role in writing and structuring our documentation, ensuring that it is clear,
      informative, and accessible to all users.
* <b><a href="https://github.com/vrumger">@vrumger</a> (Mid-level NodeJS Developer):</b>
    * Avrumy has made important fixes and enhancements to the WebRTC component of the library,
      improving its stability and performance.
* <b><a href="https://github.com/ankit-chaubey">@ankit-chaubey</a> (Rust Developer):</b>
    * Authored the first Rust bindings for NTgCalls and generously transferred the
      <a href="https://crates.io/crates/ntgcalls">ntgcalls</a> crate to the official project.

## Junior Developers
* <b><a href="https://github.com/TuriOG">@TuriOG</a> (Junior Python Developer):</b>
    * Currently working on integrating NTgCalls into <a href="//github.com/pytgcalls/pytgcalls">Py-TgCalls</a>, an important step
      in expanding the functionality and usability of the library.
* <b><a href="https://github.com/doggyhaha">@doggyhaha</a> (Junior DevOps, Tester):</b>
    * Performs testing of NTgCalls on Linux to ensure its reliability and compatibility.
    * Specializes in creating and maintaining GitHub Actions, focusing on automation tasks.
* <b><a href="https://github.com/tappo03">@tappo03</a> (Junior Go Developer, Tester):</b>
    * Performs testing of NTgCalls on Windows to ensure its reliability and compatibility.
    * It Is in the process of integrating NTgCalls into a Go wrapper, further enhancing the library's
      versatility and accessibility.

## Special Thanks
* <b><a href="https://github.com/shiguredo">@shiguredo</a>:</b>
  We extend our special thanks to 時雨堂 (shiguredo) for their invaluable assistance in integrating the WebRTC component. Their contributions,
  using the Sora C++ SDK, have been instrumental in enhancing the functionality of our library.

* <b><a href="https://github.com/evgeny-nadymov">@evgeny-nadymov</a>:</b>
  A heartfelt thank you to Evgeny Nadymov for graciously allowing us to use their code from telegram-react.
  His contribution has been pivotal to the success of this project.

* <b><a href="https://github.com/morethanwords">@morethanwords</a>:</b>
  We extend our special thanks to morethanwords for their invaluable help in integrating the connection to WebRTC with Telegram Web K.
  Their assistance has been instrumental in enhancing the functionality of our library.

* <b><a href="https://github.com/MarshalX">@MarshalX</a>:</b> for their generous assistance in answering questions and providing insights regarding WebRTC.
  The first version of the wrtc module (August 2023) was based on <a href="https://github.com/MarshalX/python-webrtc">python-webrtc</a>
  (BSD-3-Clause, © 2022 Il'ya (Marshal)), itself based on <a href="https://github.com/node-webrtc/node-webrtc">node-webrtc</a>
  (BSD, © 2019 The node-webrtc project authors). wrtc has since been completely rewritten.

* <b><a href="https://github.com/LyzCoote">@LyzCoote</a>:</b> for providing an ARM64 Server and allowing us to build an image with clang-18 preinstalled on manylinux2014 arm64.

_We would like to extend a special thanks to <b><a href='https://github.com/null-nick'>@null-nick</a></b>
and <b><a href='https://github.com/branchscope'>@branchscope</a></b> for their valuable contributions to the testing phase of the library and to
<b><a href='https://github.com/SadLuffy'>@SadLuffy</a></b> for his assistance as a copywriter.
Their dedication to testing and optimizing the library has been instrumental in its success._

_Additionally, we extend our gratitude to all contributors for their exceptional work in making this project a reality._
