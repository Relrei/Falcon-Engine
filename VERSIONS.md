# Falcon Engine バージョン記録

各バージョンで何を公開したか(ソース・ビルド)と、何が変わったかの記録です。
現在、ビルド済みの実行ファイルは配布していません。最新のソースは **v0.7.4** です。ビルドの手順は [docs/BUILD.md](docs/BUILD.md) を参照してください。

## 言葉の決まり

| 言葉 | 意味 |
|---|---|
| ソース公開 | タグにソースコードがある。使うには各自でビルドする |
| 公開ビルド | リリースのページに、ダウンロードして起動できる実行ファイルがある |
| 開発ビルド | 作者の PC の中だけにある実行ファイル。公開していない |

実行ファイルを添付していないリリースは「ビルド」と呼ばず、「ソース更新」と書きます。

## バージョンの表記

次のバージョンから「**Falcon 6 Engine 0.8.0**」のように、2 つの番号を並べた表記に変わります。

| 部分 | 例 | 意味 |
|---|---|---|
| 開発バージョン | Falcon **6** | 開発の中で使う番号 |
| 公開バージョン | Engine **0.8.0** | 公開する Blender カスタムビルド全体の番号。0.7.4 の続き |

2 つは別々に数える番号で、互換性はありません。片方の番号から、もう片方の番号は決まりません。新しいかどうかは、公開バージョンで比べてください。

このほかに、開発中のニューラルエンジンには内部だけの番号(現在 v0.0.0)があります。公開バージョンとは関係ありません([ROADMAP.md](ROADMAP.md))。

### 開発バージョンが上がる条件

| 変更の内容 | 開発バージョン |
|---|---|
| 実装済みの物が無くなる、または置き換わる | 上がる |
| 土台の作り直しなど、規模の大きい変更がある | 上がる |
| 新しい機能を足す | 基本は上がらない(公開バージョンだけが上がる) |

例: 0.9.0 では NN(ニューラルネットワーク)を使ったシミュレーションを足す予定ですが、機能の追加なので Falcon 6 のままの見込みです(Falcon 6 Engine 0.9.0)。
Falcon 7 になる時期は決まっていません。1.0.0 で Falcon 7 になるとは限りません。

### そのほかの決まり

- v0.7.4 までの表記(Falcon Engine v0.7.4 など)は変えません。
- タグの名前には公開バージョンだけを使い、これまでと同じ `Falcon-Engine-v0.8.0` の形にします(Falcon Launcher がこの形で新しいバージョンを探すため)。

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

v0.1〜v0.4.1 の日付は、タグの日付です。リリースのページは 2026-11-19 にまとめて作りました。

## 名前の対応

開発バージョンや昔の呼び名が、公開バージョンのどれに当たるかの記録です。番号どうしに決まった対応はありません。

| 呼び名 | 公開しているバージョンとの関係 |
|---|---|
| Falcon Render | v0.1〜v0.4.1 の頃の名前 |
| Falcon v4 | v0.6-demo(「v0.4」とは別の物) |
| Falcon 5 | 開発ビルド。土台は Blender 5.3 のアルファ版から始めた。Cycles-expansion の部分を v0.7.3 に取り込んだ |
| Falcon 6 | 今の開発バージョン。公開バージョン 0.8.0 として出す予定 |

### Blender 5.3 の土台の移り変わり

Blender 5.3 の正式版は 2026-11-10 に出たので、それより前の開発ビルドはアルファ版かベータ版が土台です。

| 時期 | 対象 | 土台 |
|---|---|---|
| 2026-09-20 から | 開発ビルド(未公開) | Blender 5.3 アルファ版(2026-09-19 時点のソース) |
| 2026-10-17 まで | 開発ビルド(未公開) | Blender 5.3 ベータ版(2026-10-08 に始まったベータ)へ移行 |
| 2026-11-17 から | v0.7.0 以降(公開) | Blender 5.3.0 正式版 |

公開したバージョンに、アルファ版やベータ版を土台にした物はありません。

## 開発中: Falcon 6 Engine 0.8.0

ソースも実行ファイルもまだ公開していません。公開日は未定です。
今の状況、試験中の機能、参考の計測は [FALCON6.md](FALCON6.md) にまとめています。

その次の 0.9.0 では、NN を使ったシミュレーションを実装する予定です。

## v0.7 系(Blender 5.3.0 ベース)

### v0.7.4(2026-12-28)ソース更新

- ライセンスの記載を整えた。NOTICE.md を追加し、Falcon で新しく書いたファイルを zlib License に変更(全体は GPLv3 のまま)
- このタグより後に、main でこれらのファイルを Apache License 2.0 に変更した。理由と訂正は [NOTICE.md](NOTICE.md) に記載
- 機能と描画の変更はなし(v0.7.3 と同じ)

### v0.7.3(2026-12-01)ソース更新

- 追加: 最終レンダーの途中表示、動画のフレーム数の表示、クラスター LOD(試験的・最初はオフ)、焼き(Bake)の拡張(Python の設定のみ)
- 変更: Caustics の手法を Method 1 つに統合(Bidirectional のチェック・Mode・Automatic は廃止)
- 修正: 同じ集光を 2 回数えていた不具合、GPU のフォトンの並べ替えの不具合

### v0.7.2(2026-11-21)ソース更新

- 追加: Override、Fast Caustics と専用のノードグループ、SMS、DLSS の Model 選択(F・E・D)、ビューポートでの双方向
- 変更: Caustics のパネルを 1 つに整理
- 修正: GPU でフォトンマッピングのコースティクスがほとんど出ない不具合、アニメーションで DLSS の履歴が毎フレーム空から始まる不具合

### v0.7.1(2026-11-18)ソース更新

- 修正: Automatic(双方向の自動)が、コースティクスの無いシーンでも遅い不具合

### v0.7.0(2026-11-17)最初の正式なソース公開

- 追加: Cycles-expansion、Bidirectional、Neural Rendering モード、Light Mixer、Unlimited、DLSS の読み込み、Falcon Launcher との連携
- 外した物: demo 版の VSE の機能(改善してから入れ直す予定)

## demo 版(Blender 5.2 ベース・更新終了)

### v0.6-demo(2026-09-30)配布終了

- GPU が正常に動かない不具合があるため、実行ファイルの配布を終了した。ソースはタグに残している
- 主な変更: VSE の GPU プレビューの改善、fast path の音と画質の修正、集光の焼きで落ちる 2 件の修正
- 2026-09-29 の不具合修正(11 領域)を含む

### v0.5-demo(2026-09-28)配布終了

- 古く、既知の不具合が残っているため、実行ファイルの配布を終了した。ソースはタグに残している
- 主な変更: VSE の書き出し・4 本重ねの再生・テキストストリップの不具合修正、集光の生成の整理、DLSS のウォームアップの不具合修正

### v0.1〜v0.4.1

タグに入っているのは文書だけです。文書の中に、実行ファイルとソースの `tar.xz` の説明が残っている版がありますが、このリポジトリでは配布していません。

- **v0.4.1-demo**: DLSS の連番アニメーションの修正、煙・VDB の高速化、Wayland での起動の改善
- **v0.4-demo**: Blender 5.2.1 LTS へ更新、VSE の高速化、カメラカリング
- **v0.3-beta-demo**: GPU カーネルのヘッダ不足の修正、外部の `.blend` を読む時の検証、リメッシュの目標面数
- **v0.2-demo**: コースティクスを蓄積グリッドへ変更、DLSS の解像度の制限を撤廃
- **v0.1-demo**: 最初のデモ版

## まだどのバージョンにも入っていない物

| 内容 | 状態 |
|---|---|
| DLSS のガラスのノイズ対策(`FALCON_DLSS_GLASS_THROUGH`・`FALCON_DLSS_GLASS_ROUGH`) | ブランチ `claude/debug-and-report-glr3wg` にあるだけ(`c081a9c0`・`d4a9cfc4`・`dea6482e`)。demo 版のソースが元で、v0.7 系には未移植 |
| VSE の機能 | v0.7.0 で外した。再実装の予定([#36](https://github.com/Relrei/Falcon-Engine/issues/36)) |
| Manifold Walks | 項目だけあり、未実装([#31](https://github.com/Relrei/Falcon-Engine/issues/31)) |

## 新しいバージョンの書き方

一覧の表に 1 行足し、下の形で項目を足します。

```md
### Falcon (開発バージョン) Engine X.Y.Z(YYYY-MM-DD)ソース更新 または 公開ビルドあり

- 追加:
- 変更:
- 修正:
- 確かめた環境: GPU / ドライバー / OS
- 添付した実行ファイル: なし、またはファイル名とビルド元のコミット
```
