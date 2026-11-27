# 2026-DX11-3D-SSSV2

DirectX 11 と C++20 を使用した独立した 3D アクションゲームプロジェクトです。メインの処理は `main → Application → Game` の順に進み、タイトル展示シーンからゲームを開始します。

## ビルド

1. Visual Studio 2022 17.14 または Visual Studio 2026 を推奨します。「C++ によるデスクトップ開発」、v143 ツールセット、Windows SDK をインストールします。Visual Studio 2022 17.13 でも MSBuild による `.slnx` のビルドはサポートされています。
2. `2026-DX11-3D-SSSV2.slnx` を開き、NuGet パッケージを復元してから、x64 を選択してビルドします。
3. Debug は開発版で、F1／F2／F3 やシーン切り替えなどのツールを使用できます。Release はゲーム版で、エディターや ImGui のツールはコンパイルされません。

出力先は `bin/x64/Debug/` または `bin/x64/Release/` です。このプロジェクトの作業では、Visual Studio のツールを実行する前に Visual Studio 2026 のインストールを確認します。詳しくは [AGENTS.md](AGENTS.md) のプロジェクト作業ルールに従ってください。

## 素材と設定

Visual Studio でデバッグする際は、`SSS_ASSET_ROOT=$(ProjectDir)assets` でプロジェクト内の素材を読み込みます。指定がない場合は、実行ファイルの隣にある `assets` を読み込みます。ビルド時に素材は出力先にコピーされます。配布時は実行ファイル、DLL、`GameInputRawInputProxy.exe`、`shader/`、`assets/` をまとめて配置してください。

- `assets/stage/`：ステージ配置、Area、カメラと照明の設定。
- `assets/settings/`：キャラクター、アニメーション、描画、パーティクル、音声、UI などの共通設定。
- 実行ファイルの隣の `config/`：プレイヤー設定と Debug ツールの状態。

設定と機能の詳細は[機能説明書](docs/プログラム構成/機能説明書/README.md)、Lucian のアクションイベントの形式は[操作説明](docs/開発手順/lucian-action-events.txt)を参照してください。

## ドキュメントとコード規則

[ドキュメント一覧](docs/README.md)から機能、設計、問題の調査記録を参照できます。[描画と初期化の設計](docs/プログラム構成/rendering.md)には、描画順序と責務分担を記載しています。ドキュメントの内容が古くなっている場合は、現在のコード、設定、[AGENTS.md](AGENTS.md) を優先してください。

サードパーティのコードとライセンスは `third_party/` に置き、GameInput は NuGet で管理しています。DirectXTK の `SimpleMath.cpp` には、プロジェクト既存の PCH include の変更を維持しています。ゲームの実行、画面、操作はビルド結果とは別に確認してください。
