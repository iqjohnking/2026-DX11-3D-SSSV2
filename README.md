# 2026-DX11-3D-SSSV2

DirectX 11 と C++20 を使用した独立した 3D アクションゲームプロジェクトです。メインの処理は `main → Application → Game` の順に進み、タイトル展示シーンからゲームを開始します。

## ビルド

1. ビルドには MSVC v143（x64）、Windows SDK、および「C++ によるデスクトップ開発」のコンポーネントが必要です。`.slnx` を IDE で開く場合は Visual Studio 2022 17.14 以降を使用してください。MSBuild で `.slnx` をビルドする場合は Visual Studio または Build Tools 17.13 以降を使用できます。
2. `2026-DX11-3D-SSSV2.slnx` を開き、NuGet パッケージを復元してから、x64 を選択してビルドします。
3. Debug は開発版で、F1／F2／F3 やシーン切り替えなどのツールを使用できます。Release はゲーム版で、エディターや ImGui のツールはコンパイルされません。

出力先は `bin/x64/Debug/` または `bin/x64/Release/` です。

## 素材と設定

Visual Studio でデバッグする際は、`SSS_ASSET_ROOT=$(ProjectDir)assets` でプロジェクト内の素材を読み込みます。指定がない場合は、実行ファイルの隣にある `assets` を読み込みます。ビルド時に素材は出力先にコピーされます。配布時は実行ファイル、DLL、`GameInputRawInputProxy.exe`、`shader/`、`assets/` をまとめて配置してください。

- `assets/stage/`：ステージ配置、Area、カメラと照明の設定。
- `assets/settings/`：キャラクター、アニメーション、描画、パーティクル、音声、UI などの共通設定。
- 実行ファイルの隣の `config/`：プレイヤー設定と Debug ツールの状態。

設定と機能の詳細は[機能説明書](docs/プログラム構成/機能説明書/README.md)、Lucian のアクションイベントの形式は[操作説明](docs/開発手順/lucian-action-events.txt)を参照してください。

## ドキュメントとコード規則

[ドキュメント一覧](docs/README.md)から機能、設計、問題の調査記録を参照できます。[描画と初期化の設計](docs/プログラム構成/rendering.md)には、描画順序と責務分担を記載しています。自作コードの規則は [V2 自製程式碼規範](AGENTS.md#v2-自製程式碼規範)を参照してください。ドキュメントの内容が古くなっている場合は、現在のコード、設定、AGENTS.md を優先してください。

API リファレンスは、プロジェクトのルートで `doxygen Doxyfile` を実行すると `build/doxygen/html/index.html` に出力されます。宣言の直前に `///` で日本語の説明を書き、必要に応じて引数の単位や座標系、戻り値、失敗時の扱いを補足します。Visual Studio の拡張機能は不要です。シェーダーのファイルページには処理の概要、エントリーポイント、元のソースを載せます。

サードパーティのコードとライセンスは `third_party/` に置き、GameInput は NuGet で管理しています。DirectXTK の `SimpleMath.cpp` には、プロジェクト既存の PCH include の変更を維持しています。ゲームの実行、画面、操作はビルド結果とは別に確認してください。
