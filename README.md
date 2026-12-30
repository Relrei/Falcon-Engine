# Falcon Engine v0.7.4

これは半年前（2026年5月ごろ）に GTR（車）のシーンのレンダリングで40時間かかったことをきっかけに、レンダリングをどうにか速くできないかと個人的に開発を始めました。
本ビルドは今のところ Linux を優先して開発を進めており、順次 Windows にも対応する予定です。一部機能は NVIDIA 専用ですが、macOS も対応する予定はあるものの、当分先になると思います…。
もともと公開する予定はなかったのですが、DLSS RR が Blender に登場することをきっかけにオープンソースとして出すことを決めました。
（本当は売ってみたかったけど…なにせサポートしづらいのもあるし…自分は RTX 3080 を使っていて、このカスタムビルドは RTX 30 番台以降が性能を発揮しやすく、共有したかったからです。RTX 20 番台も技術面では対応していると思いますが、GTX は非対応で、Radeon もまだ非対応です）

## 簡単な説明

ビルド済みの実行ファイルは配布していません。各自の PC でビルドすると、そのまま起動して使えます。専用のランチャー（Falcon Launcher）も作っていますが、まだ開発中で、実用の段階ではありません。

## Falcon Engine の中に現在入っているもの

- DLSS RR デノイザーでレンダリングするための経路（ライセンスの都合で同梱できないため、別途ダウンロードする必要があります）
- demo 版から複数の機能を外していますが、今後改善して再実装する予定です（VSE など）
- Cycles をベースにフォトンマッピングを使えるようにした双方向パストレーシングの実装

前述の通り Linux で開発している都合上、どうしても Linux が優先になります。Windows・macOS も順次進めていく予定です（ストレージが足りずなかなか進められない状況です）。

## 参考画像

開発中のビルド（2026年11月）で、自作の場面をレンダリングしたものです。左右に分かれた画像は、左がパストレーシング、右が Cycles-expansion の双方向で、どちらも 60 秒です。

**ガラスの球とグラスの集光**

![ガラスの球とグラスの集光](docs/images/caustics-glass.jpg)

**水面の集光**

![水面の集光](docs/images/caustics-water.jpg)

**指輪の集光**

![指輪の集光](docs/images/caustics-ring.jpg)

**中央の光とガラスの形**

![中央の光とガラスの形](docs/images/caustics-center-light.jpg)

**窓辺の色つきの瓶**

![窓辺の色つきの瓶](docs/images/caustics-window.jpg)

**プリズムの分光**

![プリズムの分光](docs/images/dispersion-prism.jpg)

**Caustics の Override（Glow 1・半径 8。見た目を足した設定で、物理そのままではありません）**

![Caustics の Override（Glow 1・半径 8。見た目を足した設定で、物理そのままではありません）](docs/images/override-glow.jpg)

## 今後の追加予定

今後追加予定の機能は以下の通りです。全体の順番は [ROADMAP.md](ROADMAP.md) にあります。

- VSE
- 新しいレンダリングエンジンの複数追加
- GPU 計算によるシミュレーション
- 既存の構造の最適化
- スカルプト高速化
- 仮想ジオメトリによるクラスター

といった感じでまだまだありますが、大まかに確定している内容がこれらになります。
資金面の都合で開発が急に止まることなどもありますが、ご了承ください。

また、開発者が個人的に追加するアドオンなども、将来はランチャー経由で入れられるようにしたいと考えています。

- リアルカメラプレイ
- ランチャー経由によるレンダリング予約（開発中）
- Godot エンジンへのデータ出力サポート（未定）

## 公式 Blender との関係・不具合の報告

このカスタムビルドは独自に路線を逸脱するというより、公式を追いながら自身の線路も進んでいくという形になります。互換性の問題が出る可能性がありますが、その場合は [Issues](../../issues) へ不具合の報告をお願いします。公式 Blender には送らないようにしてください。個人によるカスタムビルドであり、公式とは関係ありません。
また、いくつかのデータはライセンスの都合により各自でダウンロードしてフォルダに入れていただく必要があります。その際はよろしくお願いいたします。

## ビルドと使い方

- ランチャー（Falcon Launcher・開発中）: https://github.com/Relrei/Falcon-Launcher
- ビルドの案内（必要なものと NVIDIA の入手先 URL）: [docs/BUILD.md](docs/BUILD.md)
- 機能と使い方: [docs/USAGE.md](docs/USAGE.md)
- 本家 Blender の README: [README.blender.md](README.blender.md)
- バージョンの記録: [VERSIONS.md](VERSIONS.md)
- 開発中の Falcon 6: [FALCON6.md](FALCON6.md)
- AI 向けの案内: [AGENTS.md](AGENTS.md)

ビルド済みのバイナリは配布していません。各自の PC でビルドしてください。
CUDA・OptiX・DLSS は NVIDIA の著作物であり、このリポジトリには含まれていません。各自が NVIDIA のサイトでライセンスに同意して入手してください。

NVIDIA・DLSS・OptiX・CUDA は NVIDIA Corporation の商標です。Blender は Blender Foundation の商標です。
このビルドは NVIDIA および Blender Foundation とは関係がなく、両者が推奨・支援しているものでもありません。

## ライセンス

Falcon Engine 全体のライセンスは、Blender と同じ [GNU GPL Version 3](doc/license/GPL3-license.txt) です。
Falcon Engine のために新しく書いたファイルは Apache License 2.0 です（一覧は [NOTICE.md](NOTICE.md)）。自由に使えますが、配布する時は著作権の表記とライセンス文を残し、変更したファイルには変更したことを書く必要があります。Blender や Cycles のファイルを変更した部分は、元のファイルのライセンスのままです。
そのほかのファイルにも、GPL と両立する別のライセンス（Cycles 由来の部分は主に Apache License 2.0）が付いている物があります。各ファイルの先頭の `SPDX-License-Identifier` を参照してください。
詳しくは [NOTICE.md](NOTICE.md) を参照してください。

お願い（ライセンスの条件ではありません）: コードを使う時や、AI などで元にして作る時は、「Falcon Engine（Relrei）」の名前とこのリポジトリへのリンクを載せていただけるとうれしいです。

## 更新履歴

各バージョンの詳細は [Releases](../../releases) を参照してください。

| バージョン | 公開日 | ベース | 主な変更点 |
|---|---|---|---|
| [v0.7.4](../../releases/tag/Falcon-Engine-v0.7.4) | 2026-12-28 | Blender 5.3.0 | ライセンスの修正。[NOTICE.md](NOTICE.md) を追加し、Falcon で新しく書いたファイルを zlib License に変更（全体は GPLv3 のまま）。機能の変更はありません |
| [v0.7.3](../../releases/tag/Falcon-Engine-v0.7.3) | 2026-12-01 | Blender 5.3.0 | Caustics の手法を Method 1 つに統合（Bidirectional のチェック・Mode・Automatic を廃止）、双方向と MNEE・SMS・Fast Caustics の二重計算の修正、Override の改善、焼き（Bake）の拡張（空間キャッシュ・光子の地図・ライトグループ）、最終レンダーの途中表示とフレーム数の表示、クラスター LOD（試験的・デフォルトオフ） |
| [v0.7.2](../../releases/tag/Falcon-Engine-v0.7.2) | 2026-11-21 | Blender 5.3.0 | Caustics パネルの整理（Device・Method・Mode）、Override（フォトンマッピングの見た目調整と RGB 分散）、Fast Caustics と専用マテリアルノード、SMS、GPU のフォトンマッピング修正、DLSS の Model 選択、アニメーション最終レンダーで DLSS の履歴を引き継ぐように修正 |
| [v0.7.1](../../releases/tag/Falcon-Engine-v0.7.1) | 2026-11-18 | Blender 5.3.0 | 双方向パストレーシングの Automatic で、コースティクスの無いシーンでも遅くなっていた不具合を修正 |
| [v0.7.0](../../releases/tag/Falcon-Engine-v0.7.0) | 2026-11-17 | Blender 5.3.0 | Blender 5.3.0 ベースで最初の正式ソース公開。Cycles-expansion・双方向パストレーシング・Neural Rendering・Light Mixer・Unlimited・Falcon Launcher 連携を搭載 |
| [v0.6-demo](../../releases/tag/v0.6-demo) | 2026-09-30 | Blender 5.2.2 | デモ版最終更新。VSE の GPU プレビュー改善と fast path 音声・画質修正、DLSS UI・アニメーション修正、集光フォトン焼きのクラッシュ修正 |
| [v0.5-demo](../../releases/tag/v0.5-demo) | 2026-09-28 | Blender 5.2.2 | VSE 書き出し・4 本重ね再生・テキストストリップの不具合修正、集光生成の整理、DLSS ウォームアップ時の再初期化不具合を修正 |
| [v0.4.1-demo](../../releases/tag/v0.4.1-demo) | 2026-09-05 | Blender 5.2.1 LTS | DLSS RR 連番アニメーションのカット検出と初期化回数を修正、煙・VDB の高速化、VSE 書き出し経路の表示追加、Wayland 環境での起動改善 |
| [v0.4-demo](../../releases/tag/v0.4-demo) | 2026-09-04 | Blender 5.2.1 LTS | ベースを Blender 5.2.1 LTS へ更新。VSE 高速化（fast path・先読みデコード・色補正最適化）、カメラカリングとビューポート GPU メモリ退避を追加 |
| [v0.3-beta-demo](../../releases/tag/v0.3-beta-demo) | 2026-08-25 | Blender 5.2.0 LTS | 配布ソースの GPU カーネルヘッダ不足を修正、外部 `.blend` 読み込み時の検証追加、ボクセルリメッシュ目標面数指定、コースティクス・ライトトレース修正 |
| [v0.2-demo](../../releases/tag/v0.2-demo) | 2026-08-12 | Blender 5.2.0 LTS | コースティクスの計算方式を蓄積グリッドへ移行、DLSS 連番レンダーのサンプル超過修正と解像度制限の撤廃 |
| [v0.1-demo](../../releases/tag/v0.1-demo) | 2026-08-04 | Blender 5.2.0 LTS | 初期デモ版（当時の名称: Falcon Render）。コースティクス・ライトトレース、ワールドフォトン、空間ハッシュ放射輝度キャッシュ、DLSS RR 実行時読み込み経路を実装 |

