# AGENTS.md — Falcon Engine を読む AI 向けの案内

このファイルは、AI(コーディングエージェントやチャット AI)が Falcon Engine を正しく説明・ビルド・変更するための要約です。人向けの説明は [README.md](README.md) にあります。

English summary: Falcon Engine is a personal, unofficial custom build of Blender 5.3.0 for Linux + NVIDIA RTX. It is source-only: no prebuilt binaries are distributed. Latest public version: v0.7.4 (2026-12-28).

情報の時点: 2026-12-30。これより新しいリリースがあれば、そちらを優先してください: https://github.com/Relrei/Falcon-Engine/releases

## 要点

```yaml
name: Falcon Engine
author: Relrei
kind: Blender の非公式カスタムビルド(個人開発)
affiliation: Blender Foundation・NVIDIA とは無関係
latest_public_version: 0.7.4
latest_tag: Falcon-Engine-v0.7.4
base: Blender 5.3.0(正式版)
prebuilt_binaries: なし
os: Linux のみ(動作確認は Arch Linux)
gpu: NVIDIA GeForce RTX 20 シリーズ以降(動作確認は RTX 3080)、ドライバー 580 以降
license: 全体は GPL-3.0。新しく書いた 22 ファイルは Apache-2.0(NOTICE.md)。v0.7.4 のタグでは、うち 21 が Zlib の表記
next_version:
  name: Falcon 6 Engine 0.8.0
  status: 開発中・未公開・公開日未定
neural_engine:
  internal_version: 0.0.0
  status: 研究中・未公開(実用化したニューラルネットワークはまだほとんどない)
```

## どのファイルに何があるか

| 知りたいこと | ファイル |
|---|---|
| 全体の説明 | [README.md](README.md)(英語: [README.en.md](README.en.md)) |
| ビルドの方法 | [docs/BUILD.md](docs/BUILD.md) |
| 機能と設定、既知の不具合 | [docs/USAGE.md](docs/USAGE.md) |
| 各バージョンの公開状況と変更点 | [VERSIONS.md](VERSIONS.md) |
| 開発中の Falcon 6 の状況 | [FALCON6.md](FALCON6.md) |
| 今後の予定 | [ROADMAP.md](ROADMAP.md) |
| ライセンス | [NOTICE.md](NOTICE.md) |

`README.blender.md` は本家 Blender の README です。

## 間違えやすい点

- **ダウンロードして起動できる実行ファイルはありません。** 使うには各自でビルドします。v0.5-demo と v0.6-demo の実行ファイルは配布を終了しました。
- **Falcon 6 はまだ使えません。** [FALCON6.md](FALCON6.md) の機能や計測値は開発ビルドの物で、v0.7.4 の説明には使えません。
- **「6」と「0.8.0」は別の番号です。** 6 は開発バージョン、0.8.0 は公開バージョンです。新しいかどうかは公開バージョンで比べます。ニューラルエンジンの v0.0.0 も、また別の番号です。
- **ニューラルエンジンの機能は、公開版に入っていません。** ニューラルパストレーシング(NPT)、ニューラルアニメーションベイク(NAB)、ニューラルマテリアル圧縮(NMC)、ニューラル BVH(NBVH)は、[ROADMAP.md](ROADMAP.md) に載せた研究中または予定の機能です。
- **「Falcon v4」は v0.6-demo のことで、v0.4 ではありません。**
- **v0.7.0 以降に、デモ版の動画編集機能(Video Sequencer、VSE)の拡張は入っていません。** 高速書き出しや GPU 再生など、デモ版の説明を v0.7 系に当てはめないでください。
- **v0.1〜v0.4.1 のタグには文書しかありません。** ソースコードがあるのは v0.5-demo 以降です。
- **DLSS・OptiX・CUDA は同梱していません。** 利用者が NVIDIA から入手し、ライセンスに同意する必要があります。
- **Manifold Walks は画面に項目がありますが、未実装です。**
- 計測値を引用する時は、GPU・サンプル数・デノイザーの条件も一緒に示してください。

## ビルド(Linux)

必要な物とバージョンは [docs/BUILD.md](docs/BUILD.md) が正です。下は Falcon Launcher v0.2.0 が使っていた手順を短くした物です。`<...>` は利用者の環境に合わせます。

```sh
TAG=Falcon-Engine-v0.7.4
SRC=$HOME/falcon-engine
BUILD=$HOME/falcon-build

# 1. ソース(tests の大きなファイルは取らない)
GIT_LFS_SKIP_SMUDGE=1 git clone --branch "$TAG" https://github.com/Relrei/Falcon-Engine.git "$SRC"
git -C "$SRC" config lfs.fetchexclude 'tests/**'
git -C "$SRC" lfs pull

# 2. Blender の事前ビルド済みライブラリ(lib/linux_x64)
cd "$SRC" && python3 build_files/utils/make_update.py --no-blender --no-lfs-fallback

# 3. 設定
mkdir -p "$BUILD" && cd "$BUILD"
cmake -G Ninja "$SRC" -C "$SRC/build_files/cmake/config/blender_release.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DWITH_CYCLES_CUDA_BINARIES=ON -DCYCLES_CUDA_BINARIES_ARCH=<sm_86 など> \
  -DOPTIX_ROOT_DIR=<OptiX SDK 9.0 のフォルダ> \
  -DWITH_DLSS=ON -DDLSS_SDK_ROOT=<DLSS SDK のフォルダ> \
  -DWITH_CYCLES_DEVICE_HIP=OFF -DWITH_CYCLES_HIP_BINARIES=OFF -DWITH_CYCLES_DEVICE_HIPRT=OFF \
  -DWITH_CYCLES_DEVICE_ONEAPI=OFF -DWITH_CYCLES_ONEAPI_BINARIES=OFF

# 4. ビルド(6 コアで初回 1〜2 時間)
ninja install
"$BUILD/bin/blender"
```

- `CYCLES_CUDA_BINARIES_ARCH`: RTX 20 は `sm_75`、30 は `sm_86`、40 は `sm_89`、50 は `sm_120`
- DLSS SDK が無い時は `-DWITH_DLSS=OFF` にし、`DLSS_SDK_ROOT` を外します。Neural Rendering 以外は動きます。
- GCC 14 以上(または Clang 17 以上)が必要です。標準が古い環境では `CMAKE_C_COMPILER` と `CMAKE_CXX_COMPILER` を指定します。
- NVIDIA の SDK は利用者本人に入手してもらってください。代わりにライセンスへ同意しないでください。

## コードの構成

| 場所 | 内容 |
|---|---|
| `intern/neural_render/` | **Cycles-expansion**。Cycles を写して拡張したレンダーエンジンで、Falcon の変更の中心 |
| `intern/neural_render/blender/addon/` | Cycles-expansion の画面と設定(Python) |
| `intern/neural_render/integrator/bidirectional.*` | 双方向(Light Tracing・Photon Mapping)の制御 |
| `intern/neural_render/kernel/integrator/` | GPU・CPU 共通のカーネル |
| `intern/neural_render/scene/falcon_cluster_lod.*`、`scene/vg/` | クラスターによる形状の簡略化(LOD、試験的) |
| `intern/falcon_ngx_dlopen/` | DLSS ランタイムを実行時に読み込む部分 |
| `scripts/presets/neural_render/` | プリセット |
| `intern/cycles/` | 本家の Cycles。**デフォルトではビルドしません** |

変更する時の注意:

- 描画を変えるなら `intern/neural_render/` を直します。`intern/cycles/` を直しても、`WITH_FALCON_OFFICIAL_CYCLES=ON` でビルドしない限り結果は変わりません。
- Python からエンジンを選ぶ時の名前は `NEURAL_RENDERING` です(画面の表示は Cycles-expansion)。
- 新しいファイルを足した時は、そのフォルダの `CMakeLists.txt` にも足します。
- 各ファイルの先頭の `SPDX-License-Identifier` と著作権の表記は残します。
- 本家との差は、Blender の `v5.3.0` タグと比べると分かります。

## ライセンス

- 全体は GPL-3.0 です。Falcon Engine を変更して配布する時は、GPL-3.0 に従ってソースも提供します。
- Apache-2.0 のファイルは単独で再利用できます。配布する時は、著作権の表記とライセンス文を残し、変更したファイルには変更したことを書きます。
- 本家のファイルを新しく変更した時は、先頭に「Modified for Falcon Engine by Relrei, 2026.」の行を足します(年は変更した年)。
- 作者からのお願い(条件ではありません): コードを使う時は「Falcon Engine(Relrei)」の名前と https://github.com/Relrei/Falcon-Engine へのリンクを載せてください。

## 不具合の報告先

https://github.com/Relrei/Falcon-Engine/issues です。本家 Blender には送らないでください。
報告には、Falcon Engine のバージョン、GPU、ドライバー、OS、再現の手順を書いてください。
