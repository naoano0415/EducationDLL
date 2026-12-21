# EducationDLL 使い方ガイドブック

UWP 版 Minecraft Education 向け DLL ローダー **EducationDLL** と、Mod 管理・設定・ダウンロードツール **`option.exe`** の完全ガイドです。

---

## 目次

1. [はじめに・導入手順](#1-はじめに導入手順)
2. [`option.exe` の基本操作](#2-optionexe-の基本操作)
3. [Mod を探す・ダウンロード・更新する](#3-mod-を探すダウンロード更新する)
4. [各 Mod の設定と使い方](#4-各-mod-の設定と使い方)
5. [EducationDLL の自動アップデート](#5-educationdll-の自動アップデート)
6. [便利なショートカットキー](#6-便利なショートカットキー)
7. [Mod マニフェスト (`mods_manifest.json`)](#7-mod-マニフェスト-mods_manifestjson)
8. [Mod 開発者向け: ModMenu API v2](#8-mod-開発者向け-modmenu-api-v2)
9. [トラブルシューティング (FAQ)](#9-トラブルシューティング-faq)

---

## 1. はじめに・導入手順

### 必要な環境
- Windows 10 / 11 (x64)
- UWP 版 Minecraft Education
- 管理者権限は**不要**です

### セットアップ
1. [GitHub Releases](https://github.com/naoano0415/EducationDLL/releases/latest) から `EducationDLL-v*.zip` をダウンロードして展開します。
2. 展開したフォルダの中身が以下の構成になっていることを確認します。
   ```text
   EducationDLL/
   ├── EducationDLL.exe     # Minecraft Education 起動 & DLL ローダー
   ├── option.exe           # Mod Menu & カタログ・設定ツール
   ├── config.ini           # ランチャー / マニフェスト設定
   ├── mods_manifest.json   # Mod カタログ定義ファイル
   ├── include/
   │   └── edu_mod_api.h    # Mod 開発者向けヘッダー (v2)
   └── mods/                # 導入した .dll を配置するフォルダ
   ```
3. **`option.exe`** を起動して Mod の導入や設定を行います。
4. 右上の **`▶ Minecraft 起動`** ボタン（または `EducationDLL.exe` を直接実行）で Minecraft Education を起動します。

> **ポイント**: UWP 版 Minecraft Education がすでに起動している状態で `EducationDLL.exe` を実行すると、再起動確認ダイアログが表示されます。

---

## 2. `option.exe` の基本操作

`option.exe` は上部タブで以下の 2 つの画面を切り替えられます。

### 2.1 「インストール済み」タブ

`mods\` フォルダに入っている `.dll`（有効）および `.dll.disabled`（無効）を管理します。

- **Mod の有効 / 無効**: リスト左端のチェックボックスをクリックするだけで切り替えられます（内部的に `.dll` ↔ `.dll.disabled` をリネームします）。
- **検索・絞り込み**:
  - 検索欄に Mod 名・ID・ファイル名・作者名を入力してリアルタイム検索できます。
  - 右のドロップダウンで `すべて` / `有効のみ` / `無効のみ` / `API対応` / `更新あり` を切り替えられます。
- **右クリックメニュー**: リスト上の Mod を右クリックすると以下の操作ができます。
  - 有効 / 無効を切替
  - エクスプローラーで表示
  - `.ini` ファイルを開く（存在する場合）
  - 削除
- **Mod の追加**:
  - 上部の **`+ DLL追加`** ボタンから `.dll` を選択（複数選択可）。
  - `.dll` ファイルを `option.exe` のウィンドウにドラッグ＆ドロップしても追加できます。
- **Mod の設定編集**:
  - ModMenu API 対応 Mod を選択すると右側にネイティブ設定画面が表示されます。
  - 設定を変更すると下部に **`● 未保存の変更があります (Ctrl+S で保存)`** が表示され、保存ボタンがオレンジ色に強調されます。
  - 保存せずに別の Mod に切り替えたりウィンドウを閉じたりすると、破棄確認ダイアログが表示されます。

### 2.2 上部ツールバー

| ボタン | 説明 |
| --- | --- |
| `+ DLL追加` | ローカルの `.dll` ファイルを `mods\` へ追加 |
| `mods フォルダ` | `mods\` フォルダをエクスプローラーで開く |
| `再読み込み` | Mod 一覧と状態を最新に更新 (`F5`) |
| `更新確認` | EducationDLL 本体の最新リリースを確認・更新 |
| `設定` | UWP AUMID とリモートマニフェスト URL (`config.ini`) を編集 |
| `▶ Minecraft 起動` | `EducationDLL.exe` を実行してゲームを起動 |

---

## 3. Mod を探す・ダウンロード・更新する

**「Mod を探す / ダウンロード」** タブから、`mods_manifest.json` に登録されている Mod を直接ダウンロード・導入できます。

### カタログからの導入
1. 「Mod を探す / ダウンロード」タブを開きます。
2. 検索欄やカテゴリドロップダウンで導入したい Mod を探します。
3. Mod を選択し、**`ダウンロードして導入`**（更新がある場合は **`最新版に更新`**、導入済みの場合は **`再ダウンロード`**）をクリックします。
4. 右下のプログレスバーで進捗を確認できます（**`キャンセル`** で中断可能）。
5. 完了すると自動で `mods\` に配置され、「インストール済み」タブにも反映されます。

> **安全性チェック**: ダウンロードしたファイルは一時ファイルとして保存され、**Windows PE 形式 (`MZ`)** の検証と、マニフェストに `sha256` が設定されている場合は **SHA-256 チェックサム検証** を通過してから `mods\` に配置されます。HTML の 404 ページ等で既存 DLL が壊れることはありません。

### URL から直接ダウンロード
マニフェストに未登録の Mod でも、**`URLから直接DL...`** ボタンから HTTP / HTTPS の `.dll` URL を貼り付けて直接ダウンロードできます。ファイル名は URL から自動入力され、必要に応じて編集できます。

### リモートマニフェストを使う場合
上部の **`設定`** ボタンから「リモート Mod マニフェスト URL」にホスト済みの `mods_manifest.json` の URL を入力して保存すると、ローカルファイルの代わりに最新のカタログを自動取得できます（空欄に戻すとローカルの `mods_manifest.json` を使用します）。

---

## 4. 各 Mod の設定と使い方

現在カタログに登録されている 6 つの Mod はすべて **ModMenu API** に対応しており、`option.exe` 上で直接設定できます。

| Mod | 主な機能・設定 | 備考 |
| --- | --- | --- |
| **AppCustomizer** | ウィンドウタイトル・アイコン画像の変更、ホットリロード、ログ | `.ico` / `.png` / `.jpg` / `.bmp` 対応 |
| **4DSkin** | 外部 4D スキンパックの読み込み (`PersonaDir`, `TargetPack`, フォールバック) | `persona\` に `skins.json` / `geometry.json` / `*.png` を配置 |
| **ShaderLoader** | カスタムシェーダー (`*.material.bin`) のオーバーレイ差し替え | `shaders\` に置いたファイルだけ差し替え |
| **Offhand** | オフハンド機能拡張 Mod | ModMenu API v1 対応 |
| **AutoLoginStep** | 起動時ログインステップの自動補助（有効/無効、トリガー値、監視間隔スライダー） | `AutoLoginStep.ini` に保存 |
| **Horizon** | DX11/12 フック & ImGui HUD クライアント（テーマカラー、UI 倍率、角丸、Zoom/Sprint キー、CPS 制限、各モジュール ON/OFF） | ゲーム内 ClickGUI とも設定共有 (`LOCALAPPDATA\Horizon\config.ini`) |

---

## 5. EducationDLL の自動アップデート

`option.exe` は起動時にバックグラウンドで GitHub Releases の最新バージョンを確認します（オフラインや最新版の場合は通知しません）。

1. 新しいバージョンが公開されている場合、確認ダイアログが表示されます（上部ボタンも **`更新あり!`** に変わります）。
2. **`はい`** を選ぶと最新 ZIP を自動ダウンロード・検証します。
3. `option.exe` が一度終了し、バックグラウンドで展開・上書きした後に**自動で再起動**します。

> **保持されるデータ**: 自動アップデート時、ユーザーの **`config.ini`** と **`mods\` フォルダの中身**は上書きされずそのまま保持されます。

---

## 6. 便利なショートカットキー

| キー | 動作 |
| --- | --- |
| `Ctrl + S` | 現在の Mod の設定を保存（「インストール済み」タブ） |
| `Ctrl + F` | 検索欄にフォーカス |
| `F5` | 一覧またはマニフェストを再読み込み |
| `Esc` | キー割り当て入力モードをキャンセル |

---

## 7. Mod マニフェスト (`mods_manifest.json`)

`option.exe` と同じフォルダにある `mods_manifest.json` を編集することで、カタログに任意の Mod を追加できます。

```json
{
  "schemaVersion": 1,
  "name": "EducationDLL Mod Catalog",
  "updatedAt": "2026-12-21",
  "mods": [
    {
      "id": "mymod",
      "name": "MyMod",
      "version": "1.0.0",
      "author": "AuthorName",
      "description": "Mod の説明文",
      "category": "ユーティリティ",
      "fileName": "MyMod.dll",
      "downloadUrl": "https://example.com/MyMod.dll",
      "homepage": "https://example.com/",
      "sha256": "",
      "sizeBytes": 0,
      "tags": ["utility"]
    }
  ]
}
```

- `fileName`: 安全のためディレクトリ区切りを含まない `.dll` ファイル名のみ許可されます。
- `sha256`: 空欄なら PE ヘッダー検証のみ、指定すれば SHA-256 一致検証も行います。
- `sizeBytes`: 任意（`0` の場合はダウンロード時にサーバーから取得したサイズを表示）。

---

## 8. Mod 開発者向け: ModMenu API v2

`include/edu_mod_api.h` をインクルードするだけで、`option.exe` 上にネイティブ設定画面を表示できます。

### 安全対策（必須）
`option.exe` は設定画面表示のために DLL を自身のプロセスにロードします。`DllMain(DLL_PROCESS_ATTACH)` で必ず `EduMod_IsOptionHost()` を確認し、`1` の場合はゲーム用フックやワーカースレッドを起動しないでください。

```cpp
#include "edu_mod_api.h"

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        if (EduMod_IsOptionHost()) {
            return TRUE; // option.exe 上ではフック・スレッドを起動しない
        }
        // ゲーム内での初期化処理
    }
    return TRUE;
}
```

### 利用可能な UI コントロール (`edumod::ConfigBuilder`)

| バージョン | メソッド | UI |
| --- | --- | --- |
| v1 | `Category(title)` | カテゴリ見出し |
| v1 | `Bool(key, label, desc, val)` | チェックボックス |
| v1 | `Int(key, label, desc, val, min, max, step)` | 数値入力 + スピンボタン |
| v1 | `Float(key, label, desc, val, min, max, step)` | 小数入力欄 |
| v1 | `String(key, label, desc, val, maxLen)` | 1 行テキスト入力欄 |
| v1 | `Choice(key, label, desc, idx, options)` | ドロップダウン選択 |
| v1 | `FilePath(key, label, desc, val, filter, isFolder)` | ファイル / フォルダ参照 |
| v1 | `Button(actionKey, label, desc, btnText)` | アクションボタン |
| **v2** | `IntSlider(key, label, desc, val, min, max, step)` | 整数スライダー（値表示付き） |
| **v2** | `FloatSlider(key, label, desc, val, min, max, step)` | 小数スライダー（値表示付き） |
| **v2** | `Color(key, label, desc, color, includeAlpha)` | 色見本 + Hex 入力 + カラーピッカー |
| **v2** | `Keybind(key, label, desc, vkCode)` | キー入力キャプチャボタン + クリア |
| **v2** | `Multiline(key, label, desc, val, maxLen, lines)` | 複数行テキスト入力欄 |
| **v2** | `InfoText(title, text, style)` | 情報 / ヒント / 警告バナー |
| **v2** | `Separator()` | 水平区切り線 |

詳細は [README.md](README.md) と `include/edu_mod_api.h` を参照してください。

---

## 9. トラブルシューティング (FAQ)

### Mod の有効/無効・削除・ダウンロードが失敗する
UWP 版 Minecraft Education が起動中の場合、DLL ファイルがロックされて変更できません。ゲームを終了してから再度お試しください。

### ダウンロードが「有効な Windows DLL (PE 形式) ではありません」と表示される
指定した URL が直接の `.dll` ファイルではなく、HTML ページ（Web 画面や 404 ページ）を返している可能性があります。GitHub Releases のアセット直接 URL か確認してください。

### `4DSkin` や `ShaderLoader` が反映されない
- `option.exe` の各 Mod 設定画面上部のバナーで、`persona\` / `shaders\` フォルダが正しく検出されているか確認してください。
- `EnableLog` をオンにしてゲームを起動し、`mods\4DSkin.log` / `mods\ShaderLoader.log` を確認してください。

### 自動アップデート後に設定が消えませんか？
いいえ、`config.ini` と `mods\` フォルダは自動アップデート対象外のため保持されます。
