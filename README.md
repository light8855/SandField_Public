# SandField

砂を掘ったり盛ったりして地形を変え、逃げ回る猿を追いかけて捕まえる、個人制作の3Dアクションゲームです。プレイヤーの足元を **Q キーで掘り、E キーで盛り上げます**。地形の変化は猿の経路探索にも影響し、プレイヤーが猿に触れると捕獲が成立します。

**このリポジトリはソースコード閲覧専用です。** 実行に必要な素材、外部ライブラリ本体、プロジェクトファイルを含まないため、単体ではビルド・実行できません。

## 実装の見どころ

### 砂を動かすと、猿の経路がどう変わるか

砂の高さは描画と経路探索で共有しています。入力を受けてから猿が次の経路を選ぶまでを、次の順に追えます。

| 処理 | 実装内容 | ソースコード |
| --- | --- | --- |
| 1. 砂を掘る・盛る | キー入力を高さの増減に変換し、プレイヤーの位置を中心に円形のブラシで砂を動かします。 | [入力の割り当て](Src/Components/PlayerInput.cpp#L64) · [砂操作](Src/Components/PlayerActionSand.cpp#L49) · [高さの変更](Src/Rendering/SandField.cpp#L729) |
| 2. 変形を描画に反映する | 変更範囲の頂点と周囲の法線を更新します。変更した行を記録しておき、描画時にまとめて GPU に転送します。 | [頂点・法線の更新](Src/Rendering/SandField.cpp#L973) · [変更行の転送](Src/Rendering/SandField.cpp#L325) |
| 3. 地形を評価する | 変形した範囲の周辺で傾斜に応じた危険度を再計算します。移動できるかどうかは傾斜や段差から判定します。 | [危険度の部分更新](Src/Terrain/TerrainData.cpp#L373) · [通行判定](Src/Terrain/TerrainData.cpp#L158) |
| 4. 逃走経路を選ぶ | 猿が逃走先を選び、地形の危険度を移動コストに反映した A* で経路を探索します。危険度が高い場所や壁際ほど移動コストが高くなります。 | [逃走処理](Src/Components/EnemyNavigator.cpp#L209) · [経路探索](Src/Navigation/NavGrid.cpp#L67) · [コスト計算](Src/Navigation/NavGrid.cpp#L187) |

ゲーム全体の流れは [本編シーンの初期化](Src/Scenes/SceneInGame.cpp#L50) と [プレイヤーの捕獲判定](Src/GameObjects/Player.cpp#L532) から確認できます。

### 足跡と砂の質感

砂を掘る操作は地形の高さを変えます。一方、足跡は砂の表面に残る跡として描画し、歩行判定用の高さとは分けて管理しています。

| 処理 | 実装内容 | ソースコード |
| --- | --- | --- |
| 接地判定 | 足のボーン姿勢と砂面の高さから左右の足の接地を判定します。 | [足の追跡](Src/Rendering/SandFootprints.cpp#L745) · [足裏の向きと位置](Src/Rendering/SandFootprints.cpp#L54) |
| 足跡の記録 | Compute Shader で足跡の強さと記録時刻をテクスチャに書き込みます。経過時間や地形の編集に応じて跡を弱めます。 | [書き込み範囲の設定](Src/Rendering/SandDeformationMap.cpp#L167) · [マップの更新](Shader/sandDeformationCS.hlsl#L34) · [時間による減衰](Shader/sandDeformationField.hlsli#L2) |
| 砂面の描画 | 砂の色や法線に足跡と風紋を反映し、光の向きと視線に応じて反射を計算します。 | [マテリアルの設定](Src/Rendering/SandMaterial.cpp#L337) · [砂面の合成](Shader/sandMaterialPS.hlsl#L144) · [鏡面反射](Shader/sandMaterialPS.hlsl#L69) |

### 開発用ツール

Debug 構成では [ステージエディタ](Src/Utils/DebugSystem.cpp#L1482) で小物を配置し、[ステージの配置情報](Src/Utils/DebugSystem.cpp#L244) と [猿の巡回地点](Src/Utils/DebugSystem.cpp#L454) を JSON に保存できます。[危険度マップの表示](Src/Utils/DebugSystem.cpp#L693) で経路探索に使う値も確認できます。

## 開発環境

| 項目 | 内容 |
| --- | --- |
| 対象環境 | Windows x64 |
| 開発ツール | Visual Studio 2022、MSVC v143、Windows SDK |
| 言語 | C++20、HLSL（Shader Model 5.0） |
| 描画・音声 | Direct3D 11、XAudio2 |
| データ形式 | JSON |

## ディレクトリ構成

```text
.
├── Src/
│   ├── main.cpp           エントリーポイント
│   ├── main.h             共通定義
│   ├── Audio/             音声の読み込みと再生
│   ├── Components/        砂操作、入力の処理、敵の移動・検知
│   ├── Core/              ゲームオブジェクトとシーンの管理
│   ├── GameObjects/       プレイヤー、猿、カメラなど
│   │   └── UI/            チュートリアルと画面表示
│   ├── Input/             キーボード、マウス、ゲームパッド入力
│   ├── Navigation/        グリッド上の経路探索
│   ├── Physics/           衝突判定と物理処理
│   ├── Rendering/         描画、砂の変形、足跡、砂ぼこり
│   ├── Scenes/            タイトル、本編、ステージ編集などのシーン
│   ├── Terrain/           高さ、通行判定、危険度の管理
│   └── Utils/             開発支援、設定の保存・読み込み、アーカイブ処理
├── Shader/                シェーダーと共通処理
├── Asset/Config/          起動時の設定とチュートリアル
├── main.json              ステージ上の小物の配置
├── EnemyWaypoints.json    猿の巡回地点
└── README.md
```

## 公開範囲

C++ の実装とヘッダー、HLSL とその共通処理、次の4件の設定ファイルを掲載しています。

- [本編の描画・地形設定](Asset/Config/FormalStartup.json)
- [チュートリアルの文言・レイアウト](Asset/Config/Tutorial.json)
- [ステージの配置データ](main.json)
- [猿の巡回地点](EnemyWaypoints.json)

素材や外部ライブラリにはそれぞれ利用・再配布条件があるため、モデル、モーション、画像、音声、フォント、アセットパッケージ、外部ライブラリ本体は含めていません。実行ファイル、コンパイル済みシェーダー、Visual Studio のソリューションとプロジェクトも対象外です。

コードと設定に登場するパスは開発時の参照先です。例えば、[AssetArchive.cpp](Src/Utils/AssetArchive.cpp) と [AssetArchive.h](Src/Utils/AssetArchive.h) には読み込み処理を掲載していますが、`GameAssets.pak` は含まれていません。[起動時の必須ファイル一覧](Src/Rendering/CompiledShaderPath.h#L64) で、参照する素材やシェーダーを確認できます。

## 開発時の外部ライブラリ

次の表は開発環境での依存関係です。各ライブラリのソース一式、ヘッダー、リンク用ライブラリ、DLL は同梱していません。

| ライブラリ | 用途・利用箇所 | 上流のライセンス情報 |
| --- | --- | --- |
| Assimp 5.4.3 | [モデルとアニメーションの読み込み](Src/Rendering/SkinmeshModel.h#L11) | [BSD 3-Clause ほか](https://github.com/assimp/assimp/blob/v5.4.3/LICENSE) |
| DirectXTex | [テクスチャの読み込み](Src/Rendering/SandMaterial.cpp#L149) | [MIT](https://github.com/microsoft/DirectXTex/blob/main/LICENSE) |
| nlohmann/json 3.11.3 | [ステージデータの読み込み](Src/Utils/StageFile.cpp#L27) など | [MIT](https://github.com/nlohmann/json/blob/v3.11.3/LICENSE.MIT) |
| Dear ImGui | Debug 構成の [編集・デバッグ用 UI](Src/Utils/DebugSystem.cpp#L481) | [MIT](https://github.com/ocornut/imgui/blob/v1.92.0/LICENSE.txt) |
| stb_truetype | [文字描画](Src/Rendering/TextRenderer.cpp#L7) に Dear ImGui 同梱の改変版 `imstb_truetype.h` を使用。Debug と Release の両構成で実装を組み込みます。 | [MIT または Public Domain（ヘッダー末尾）](https://github.com/ocornut/imgui/blob/v1.92.0/imstb_truetype.h) |

## 第三者の著作物とライセンス

以下の通知は記載した第三者のコードに関するものです。SandField 全体にオープンソースライセンスは設定していません。

### Hash without Sine

David Hoskins 氏の [Hash without Sine（Shadertoy）](https://www.shadertoy.com/view/4djSRW) に類似する実装が次の2か所にあるため、参考情報として出典とライセンスを掲載します。

- [Shader/sandNoise.hlsli — HashSandCell](Shader/sandNoise.hlsli#L1)
- [Shader/groundDustPS.hlsl — DustHash](Shader/groundDustPS.hlsl#L8)

Shadertoy の作品ページには CC BY-NC-SA 4.0 の表示があります。ここでは、原作者が Common と Image のソースコード冒頭で明示している MIT ライセンスに基づき、当該コードの著作権表記と許諾文を掲載します。

```text
Copyright (c)2014 David Hoskins.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### lowbias32

[Shader/sandMaterialPS.hlsl — HashGlitterCell](Shader/sandMaterialPS.hlsl#L351) は、Chris Wellons 氏の [hash-prospector](https://github.com/skeeto/hash-prospector) に掲載された `lowbias32` と演算の順序および定数が一致します。公開元は [Unlicense](https://github.com/skeeto/hash-prospector/blob/master/UNLICENSE) を採用しています。

### Dear ImGui の Win32 連携

[Src/main.cpp の前方宣言](Src/main.cpp#L175) は、Dear ImGui の [Win32 バックエンドが利用側に記載するよう案内している宣言](https://github.com/ocornut/imgui/blob/v1.92.0/backends/imgui_impl_win32.h) と一致します。この宣言に関する著作権表記は次のとおりです。許諾文は上記の MIT ライセンス英文と同一です。

```text
Copyright (c) 2014-2025 Omar Cornut
```
