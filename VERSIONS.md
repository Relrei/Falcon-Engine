# Falcon Engine バージョン記録

各バージョンの公開内容(ソースコード、実行ファイル)と、変更点の記録です。
現在、ビルド済みの実行ファイルは配布していません。最新のソースは **v0.7.4** です。ビルドの手順は [docs/BUILD.md](docs/BUILD.md) を参照してください。

## 用語

| 用語 | 意味 |
|---|---|
| ソース公開 | タグにソースコードがある。使用するには、各自でビルドする必要がある |
| 公開ビルド | リリースページに、ダウンロードして起動できる実行ファイルがある |
| 開発ビルド | 作者の PC にのみある、未公開の実行ファイル |

実行ファイルを添付していないリリースは、「ビルド」ではなく「ソース更新」と表記します。

## バージョンの表記

次のバージョンから「**Falcon 6 Engine 0.8.0**」のように、2 つの番号を並べた表記に変わります。

| 部分 | 例 | 意味 |
|---|---|---|
| 開発バージョン | Falcon **6** | 開発の世代 |
| 公開バージョン | Engine **0.8.0** | 公開する Blender カスタムビルド全体の番号。0.7.4 の続き |

2 つの番号は独立していて、互換性はありません。バージョンの新旧は、公開バージョンで比較してください。

このほかに、開発中のニューラルエンジンには内部バージョン(現在 v0.0.0)があります。公開バージョンとは関係ありません。詳細は [ROADMAP.md](ROADMAP.md) を参照してください。

### 開発バージョンが上がる条件

| 変更の内容 | 開発バージョン |
|---|---|
| 実装済みの機能がなくなる、または置き換わる | 上がる |
| 基盤の作り直しなど、大規模な変更がある | 上がる |
| 新しい機能を追加する | 原則として上がらない(公開バージョンのみ上がる) |

たとえば 0.9.0 では、ニューラルネットワークを使ったシミュレーションを追加する予定です。機能の追加にあたるため、開発バージョンは Falcon 6 のまま(Falcon 6 Engine 0.9.0)の見込みです。
Falcon 7 になる時期は未定です。1.0.0 で Falcon 7 になるとは限りません。

### 表記についての補足

- v0.7.4 までの表記(Falcon Engine v0.7.4 など)は変更しません。
- タグ名には公開バージョンのみを使い、これまでと同じ `Falcon-Engine-v0.8.0` の形式にします。Falcon Launcher が、この形式で新しいバージョンを確認するためです。

## 一覧

| バージョン | 日付 | ベース | ソース公開 | 公開ビルド | コミット |
|---|---|---|---|---|---|
| [v0.7.4](https://github.com/Relrei/Falcon-Engine/releases/tag/Falcon-Engine-v0.7.4) | 2026-12-28 | Blender 5.3.0 | あり | なし | `4b5d2bb5` |
| [v0.7.3](https://github.com/Relrei/Falcon-Engine/releases/tag/Falcon-Engine-v0.7.3) | 2026-12-01 | Blender 5.3.0 | あり | なし | `fd578ded` |
| [v0.7.2](https://github.com/Relrei/Falcon-Engine/releases/tag/Falcon-Engine-v0.7.2) | 2026-11-21 | Blender 5.3.0 | あり | なし | `f13c02f8` |
| [v0.7.1](https://github.com/Relrei/Falcon-Engine/releases/tag/Falcon-Engine-v0.7.1) | 2026-11-18 | Blender 5.3.0 | あり | なし | `dd85093e` |
| [v0.7.0](https://github.com/Relrei/Falcon-Engine/releases/tag/Falcon-Engine-v0.7.0) | 2026-11-17 | Blender 5.3.0 | あり | なし | `c856e322` |
| [v0.6-demo](https://github.com/Relrei/Falcon-Engine/releases/tag/v0.6-demo) | 2026-09-30 | Blender 5.2.2 | あり | 配布終了 | `9e4ffbe9` |
| [v0.5-demo](https://github.com/Relrei/Falcon-Engine/releases/tag/v0.5-demo) | 2026-09-28 | Blender 5.2.2 | あり | 配布終了 | `25cef50c` |
| [v0.4.1-demo](https://github.com/Relrei/Falcon-Engine/releases/tag/v0.4.1-demo) | 2026-09-05 | Blender 5.2.1 LTS | 文書のみ | なし | `2cdbc1d4` |
| [v0.4-demo](https://github.com/Relrei/Falcon-Engine/releases/tag/v0.4-demo) | 2026-09-04 | Blender 5.2.1 LTS | 文書のみ | なし | `72973b97` |
| [v0.3-beta-demo](https://github.com/Relrei/Falcon-Engine/releases/tag/v0.3-beta-demo) | 2026-08-25 | Blender 5.2.0 LTS | 文書のみ | なし | `54919807` |
| [v0.2-demo](https://github.com/Relrei/Falcon-Engine/releases/tag/v0.2-demo) | 2026-08-12 | Blender 5.2.0 LTS | 文書のみ | なし | `9d8acfc3` |
| [v0.1-demo](https://github.com/Relrei/Falcon-Engine/releases/tag/v0.1-demo) | 2026-08-04 | Blender 5.2.0 LTS | 文書のみ | なし | `1c09492f` |

LTS は長期サポート版(Long-term Support)のことです。
v0.1〜v0.4.1 の日付は、タグの日付です。リリースページは、2026-11-19 にまとめて作成しました。

## 名前の対応

開発バージョンや以前の名称が、どの公開バージョンにあたるかの記録です。番号同士に決まった対応はありません。

| 名称 | 公開バージョンとの関係 |
|---|---|
| Falcon Render | v0.1〜v0.4.1 当時の名称 |
| Falcon v4 | v0.6-demo(v0.4 とは別のバージョン) |
| Falcon 5 | Blender 5.3 をもとにした開発ビルド。Cycles-expansion の部分を v0.7.3 に取り込んだ |
| Falcon 6 | 現在の開発バージョン。公開バージョン 0.8.0 として公開する予定 |

### ベースにした Blender 5.3 の変遷

Blender 5.3 の正式版は、2026-11-10 に公開されました。それより前の開発ビルドは、アルファ版またはベータ版をもとにしています。

| 時期 | 対象 | ベース |
|---|---|---|
| 2026-09-20 から | 開発ビルド(未公開) | Blender 5.3 アルファ版(2026-09-19 時点のソース) |
| 2026-10-17 時点 | 開発ビルド(未公開) | ソースコードの表記は Blender 5.3 ベータ版。ベータ版への移行がすべて終わっていたかは未確認 |
| 2026-11-17 から | v0.7.0 以降(公開) | Blender 5.3.0 正式版 |

公開したバージョンに、アルファ版やベータ版をもとにしたものはありません。

## 開発中: Falcon 6 Engine 0.8.0

ソースも実行ファイルもまだ公開していません。公開日は未定です。
現在の状況、試験中の機能、参考の計測結果は [FALCON6.md](FALCON6.md) にまとめています。

その次の 0.9.0 では、ニューラルネットワークを使ったシミュレーションを追加する予定です。

## v0.7 系(Blender 5.3.0 ベース)

### v0.7.4(2026-12-28)ソース更新

- 変更: ライセンスの記載を整理。NOTICE.md を追加し、Falcon Engine のために新しく書いたファイルを zlib License に変更(全体は GPL Version 3 のまま)
- 補足: このタグより後に、main でこれらのファイルを Apache License 2.0 に変更した。理由と訂正は [NOTICE.md](NOTICE.md) に記載
- 機能と描画の変更はなし(v0.7.3 と同じ)

### v0.7.3(2026-12-01)ソース更新

- 追加: 最終レンダーの途中経過の表示、動画のフレーム数の表示、クラスターによる形状の簡略化(試験的、初期設定はオフ)、ベイク機能の拡張(Python からの設定のみ)
- 変更: コースティクス(集光模様)の手法の選択を Method に統合(Bidirectional のチェック、Mode、Automatic は廃止)
- 修正: 同じコースティクスを二重に計算していた不具合、GPU でフォトンを並べ替える処理の不具合

### v0.7.2(2026-11-21)ソース更新

- 追加: Override、Fast Caustics と専用のノードグループ、SMS(Specular Manifold Sampling)、DLSS の Model の選択(F、E、D)、ビューポートでの双方向パストレーシング
- 変更: コースティクスの設定を 1 つのパネルに整理
- 修正: GPU のフォトンマッピングで、コースティクスがほとんど表示されない不具合。アニメーションで、DLSS の履歴がフレームごとに消える不具合

### v0.7.1(2026-11-18)ソース更新

- 修正: Automatic(双方向パストレーシングの自動選択)が、コースティクスのないシーンでも遅くなる不具合

### v0.7.0(2026-11-17)最初の正式なソース公開

- 追加: Cycles-expansion、Bidirectional、Neural Rendering モード、Light Mixer、Unlimited、DLSS の読み込み、Falcon Launcher との連携
- 削除: デモ版にあった動画編集機能(Video Sequencer)の拡張。改善したうえで再実装する予定

## デモ版(Blender 5.2 ベース、更新終了)

### v0.6-demo(2026-09-30)配布終了

- GPU が正常に動かない不具合があるため、実行ファイルの配布を終了した。ソースはタグに残している
- 主な変更: 動画編集機能の GPU プレビューの改善、カットのみの動画を書き出す処理(fast path)の音声と画質の修正、コースティクスのベイク中に強制終了する不具合 2 件の修正
- 2026-09-29 に行った不具合の修正(11 領域)を含む

### v0.5-demo(2026-09-28)配布終了

- 古く、既知の不具合が残っているため、実行ファイルの配布を終了した。ソースはタグに残している
- 主な変更: 動画編集機能の不具合の修正(書き出し、4 本重ねた動画の再生、テキストストリップ)、コースティクスの生成方法の整理、DLSS のウォームアップの不具合の修正

### v0.1〜v0.4.1

タグに含まれるのは文書のみです。一部の文書に、実行ファイルとソースコードの圧縮ファイル(`tar.xz`)の説明が残っていますが、このリポジトリでは配布していません。

- **v0.4.1-demo**: DLSS を使った連番アニメーションの修正、煙とボリュームデータ(VDB 形式)の高速化、Linux の表示方式 Wayland での起動の改善
- **v0.4-demo**: Blender 5.2.1 LTS へ更新、動画編集機能の高速化、カメラカリングの追加
- **v0.3-beta-demo**: GPU 用プログラムのヘッダー不足の修正、外部の `.blend` を読み込むときの検証の追加、リメッシュの目標面数の指定
- **v0.2-demo**: コースティクスの計算方式を蓄積グリッドに変更、DLSS の解像度制限を撤廃
- **v0.1-demo**: 最初のデモ版

## 未公開の機能と修正

| 内容 | 状態 |
|---|---|
| DLSS 使用時のガラスのノイズ対策(`FALCON_DLSS_GLASS_THROUGH`、`FALCON_DLSS_GLASS_ROUGH`) | ブランチ `claude/debug-and-report-glr3wg` にのみある(`c081a9c0`、`d4a9cfc4`、`dea6482e`)。デモ版のソースコードをもとにしていて、v0.7 系には未移植 |
| デモ版の動画編集機能の拡張 | v0.7.0 で削除。再実装の予定([#36](https://github.com/Relrei/Falcon-Engine/issues/36)) |
| Manifold Walks | 設定項目のみあり、未実装([#31](https://github.com/Relrei/Falcon-Engine/issues/31)) |

## 新しいバージョンの書き方

一覧の表に 1 行を追加し、次の形式で項目を追加します。

```md
### Falcon (開発バージョン) Engine X.Y.Z(YYYY-MM-DD)ソース更新 または 公開ビルドあり

- 追加:
- 変更:
- 修正:
- 動作確認した環境: GPU / ドライバー / OS
- 添付した実行ファイル: なし、またはファイル名とビルド元のコミット
```
