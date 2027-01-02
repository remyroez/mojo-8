# MOJO-8

[![CI](https://github.com/remyroez/mojo-8/actions/workflows/ci.yml/badge.svg)](https://github.com/remyroez/mojo-8/actions/workflows/ci.yml)

[English](README.md)

> この文書は日本語の入口です。正本は英語の [`README.md`](README.md) で、内容が異なる場合は英語版が優先します。

**MOJO-8** は、8 ビット機の映像と音声の制約を再現する、依存ライブラリなしの **C11** ライブラリです。ファンタジーコンソールを作るための部品として設計しています。

> **コンセプト：「Emulator as Game Engine」**
> 実機の CPU やアセンブリ言語の開発環境に縛られることも、ハードウェアの制約を無視することもなく、8 ビット機の**映像（PPU/VDP）**と**音声（APU/PSG）**の制約だけを、移植性の高い C API として提供します。

MOJO-8 のコアが提供するのは PPU と APU だけです。入力、ゲームロジック、素材、ウィンドウ、音声デバイスへの出力は、ホスト（MOJO-8 を組み込むプログラム）が受け持ちます。レトロ機の制約を自分のプログラムに組み込みたい開発者向けであり、完結したゲームエンジンでも、単体で遊べるファンタジーコンソールでもありません。

**[▶ ライブデモ](https://remyroez.github.io/mojo-8/)**：SDL3 版のサンプルをブラウザで動かせます。

同じデモシーンの同じフレームを、3 つの[サンプルプリセット](examples/sdl3_sandbox/README.md#preset-specifications)で描画したものです。

| Console-8 | Handheld-8 | Master-8 |
| :---: | :---: | :---: |
| ![青いグラデーションの空の下に、ロボット、おばけ、緑の土管が並ぶ横スクロールの場面](docs/images/preset-console8.png) | ![同じ場面を、小さな画面とオリーブ色の 4 階調で描いたもの](docs/images/preset-handheld8.png) | ![同じ場面を、より暗い空と鮮やかな色で描いたもの](docs/images/preset-master8.png) |
| 256 × 240、4 色の BG パレット 4 本 | 160 × 144、4 階調 | 256 × 192、16 色の BG パレット 1 本 |

## MOJO-8 を使った作品

* **[FES (Fantasy Entertainment System)](https://github.com/remyroez/fes)**：MOJO-8 の作者による、NES 風のファンタジーコンソールです。内蔵エディタと、3 面の横スクロールゲームを備えています。映像と音声には MOJO-8 を無改変で使い、MOJO-8 がホストに任せている部分を加えています。**[▶ ブラウザで遊ぶ](https://remyroez.github.io/fes/)**

## 設計原則

* **純粋な C11**：外部依存も、隠れたグローバル状態もありません。整数演算だけで動くので、どの環境でも同じ結果になります。
* **ホストを選ばない出力**：映像はパレット番号（`uint8_t`）、音声は `int16_t` の PCM です。RGB への変換と表示はホストが行います。
* **制約は設定で決める**：解像度、タイル、パレット、スプライト数、音源の構成などを `mojo8_config_t` で指定します。
* **セーブステートを標準装備**：映像と音声の全状態を、メモリ確保なしで保存・復元できます。
* **プリセットは同梱しない**：機種設定やマスターパレットはコアに含みません。[`examples/common/presets.hpp`](examples/common/presets.hpp) のサンプルをコピーして調整してください。

## クイックスタート

Nix を使う場合は、次の手順でビルドとテストができます。

```bash
nix develop

cmake --preset debug
cmake --build --preset debug
ctest --preset debug

# SDL3 版のサンプルを起動
./build/debug/examples/sdl3_sandbox/mojo8_sdl3_sandbox
```

Nix を使わない場合は、C11 と C++20 のコンパイラ、CMake 3.21 以降、Ninja、SDL3 を用意して、`cmake` 以降を実行してください。

### 自分のプロジェクトで使う

いちばん手軽なのは、[`single_header/mojo8.h`](single_header/mojo8.h) をコピーする方法です。1 つのソースファイルでだけ、次のように書きます。

```c
#define MOJO8_IMPLEMENTATION
#include "mojo8.h"
```

CMake の `FetchContent` も使えます。

```cmake
include(FetchContent)
FetchContent_Declare(
  mojo8
  GIT_REPOSITORY https://github.com/remyroez/mojo-8.git
  GIT_TAG v0.1.1 # 最新のリリースタグに置き換えてください。
)
FetchContent_MakeAvailable(mojo8)

target_link_libraries(my_console PRIVATE mojo8::mojo8)
```

インストール済みパッケージ、pkg-config、Nix Flake から使う方法は、[英語版 README](README.md#using-mojo-8-in-your-project) にあります。

## 最小例

背景色と 440 Hz の音を 1 フレーム分だけ生成する C11 のプログラムです。

```c
#include <mojo8/mojo8.h>

#include <stdio.h>

static uint8_t frame[256 * 240]; /* Master palette indices; the host maps them to colors. */
static int16_t pcm[44100 / 60];  /* One 60 fps frame of mono audio. */

int main(void) {
    const mojo8_config_t config = {
        .video = {
            .width = 256, .height = 240,
            .tile_width = 8, .tile_height = 8,
            .attribute_cell_width = 16, .attribute_cell_height = 16,
            .palette_size = 64, .bg_palette_count = 4, .colors_per_palette = 4,
            .pattern_table_count = 1, .tiles_per_pattern_table = 256,
            .nametable_count = 1,
        },
        .audio = {
            .sample_rate = 44100, .clock_hz = 1789773,
            .output_channels = 1, .pulse_channels = 2,
        },
    };

    mojo8_context_t* ctx = NULL;
    if (mojo8_create(&config, &ctx) != MOJO8_OK) {
        return 1;
    }

    mojo8_video_set_backdrop_color(ctx, 33);
    mojo8_audio_set_pulse(ctx, 0, &(mojo8_pulse_params_t){
        .enabled = true,
        .timer_period = mojo8_audio_mhz_to_pulse_period(config.audio.clock_hz, 440000), /* 440 Hz */
        .duty = MOJO8_DUTY_50,
        .envelope = {.constant_volume = true, .volume_or_period = 15},
    });

    /* Once per frame: */
    mojo8_step_frame(ctx);
    mojo8_video_render(ctx, frame, 256);
    mojo8_audio_render(ctx, pcm, sizeof(pcm) / sizeof(pcm[0]));

    printf("MOJO-8 %s: pixel %d, sample %d\n", mojo8_version_string(), frame[0], pcm[50]);
    mojo8_destroy(ctx);
    return 0;
}
```

C++ では複合リテラルのアドレスを取得できないため、パルスのパラメータをローカル変数に入れてから、そのアドレスを渡してください。指示付き初期化子には C++20 が必要です。

## 次に読むもの

以下の文書は英語です。

* [入門ガイド](docs/getting-started.md)：タイル 1 枚、スプライト 1 枚、スクロール、映像と音声の同期を順に説明します。完全なコードは [`examples/getting_started/main.c`](examples/getting_started/main.c) です。
* [設計とロードマップ](docs/architecture.md)
* [映像の仕様](docs/video-spec.md)
* [音声の仕様](docs/audio-spec.md)
* [セーブステートの仕様](docs/state-spec.md)

## ライセンス

[zlib License](LICENSE) です。ただし、libretro-common 由来の [`examples/libretro_sandbox/libretro.h`](examples/libretro_sandbox/libretro.h) は MIT ライセンスで、全文はファイルの冒頭にあります。このファイルは、コアライブラリにも単一ヘッダにも含まれません。
