# EducationDLL (UWP 版 Minecraft Education 26.32 用 DLL ローダー)

`EducationDLL.exe` と同じディレクトリの `mods` フォルダに入っている `.dll` をすべて自動で読み込みつつ、UWP 版 Minecraft Education を起動するローダーです（管理者権限不要）。

## 使い方

1. **`option.exe`** を開いて Mod の導入・有効/無効の切り替え・各 Mod の設定を行います。
   - `+ Mod を追加` ボタン、または `.dll` ファイルをウィンドウにドラッグ＆ドロップして `mods\` へ導入できます。
   - 左のリストのチェックボックスで Mod の有効 / 無効（`.dll` ↔ `.dll.disabled`）を切り替えられます。
   - ModMenu API に対応した Mod を選択すると、右側に設定画面が表示されます。
   - `ランチャー設定` から UWP の AUMID (`config.ini`) を編集でき、`▶ Minecraft 起動` からそのまま起動できます。
2. **`EducationDLL.exe`** を実行すると、`mods\` フォルダ内の有効な `.dll` に UWP AppContainer 用のアクセス権限を自動付与し、UWP 版 Minecraft Education 起動直後に順次ロードします。
   - `4DSkin.dll` のように `InitializeHooks` をエクスポートする DLL は自動で初期化完了まで待機します。

## `4DSkin.dll` を入れて使う場合

- `mods\4DSkin.dll` を配置し、4D スキンパック（`skins.json`, `geometry.json`, `*.png` 等）を `mods\persona\` または `EducationDLL.exe` と同じ階層の `persona\` フォルダに配置してください。

## `ShaderLoader.dll` を入れて使う場合

- `mods\ShaderLoader.dll` を配置し、差し替えたいシェーダーファイル（`*.material.bin` 等）を `mods\shaders\` または `EducationDLL.exe` と同じ階層の `shaders\` フォルダに配置してください。
- `shaders\` に置いたファイルだけが差し替わり、置いていないファイルはゲーム本来のものがそのまま読み込まれます。

---

## Mod 開発者向け: EducationDLL ModMenu API (`include/edu_mod_api.h`)

Minecraft Java 版の **ModMenu + Cloth Config** のように、DLL 側からメタデータや設定画面を定義して `option.exe` 上に表示できます。

### 1. ヘッダーのインクルードと `DllMain` での安全対策

`EducationDLL/include/edu_mod_api.h` をインクルードし、`DllMain(DLL_PROCESS_ATTACH)` で `EduMod_IsOptionHost()` を確認してください。
`option.exe` から設定画面用にロードされた場合はゲーム用フックやワーカースレッドを起動しないようにします。

```cpp
#include "edu_mod_api.h"

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        // ... パス初期化など ...
        if (EduMod_IsOptionHost()) {
            return TRUE; // option.exe 上ではフックやスレッドを起動しない
        }
        // ゲーム内での初期化処理
    }
    return TRUE;
}
```

### 2. Mod メタデータと宣言的設定 UI（おすすめ・簡単）

以下の関数をエクスポートすると、`option.exe` がネイティブ UI を自動生成します（実例: `AppCustomizer/src/dllmain.cpp`）。

- `EDUMOD_EXPORT int WINAPI EduMod_GetInfo(EduModInfo* outInfo)` — Mod 名・バージョン・作者・説明・アイコンパス等を返す
- `EDUMOD_EXPORT int WINAPI EduMod_RegisterConfig(const EduModConfigHost* host, void* hostCtx)` — 設定項目を登録する
  - `edumod::ConfigBuilder` で `Category` / `Bool` / `Int` / `Float` / `String` / `Choice` / `FilePath` / `Button` を追加可能
- `EDUMOD_EXPORT int WINAPI EduMod_SaveConfig(const EduModConfigValues* values, wchar_t* outErrorMsg, int outErrorMsgCap)` — `edumod::ConfigReader` で値を受け取って保存する
- `EDUMOD_EXPORT int WINAPI EduMod_OnAction(const wchar_t* actionKey, HWND parentHwnd, wchar_t* outMessage, int outMessageCap)` — （任意）`Button` クリック時の処理
- `EDUMOD_EXPORT int WINAPI EduMod_ResetConfig(wchar_t* outErrorMsg, int outErrorMsgCap)` — （任意）「初期値に戻す」クリック時の処理

```cpp
EDUMOD_EXPORT int WINAPI EduMod_GetInfo(EduModInfo* outInfo) {
    if (!outInfo || outInfo->structSize < sizeof(EduModInfo)) return 0;
    edumod::CopyWide(outInfo->id, L"mymod");
    edumod::CopyWide(outInfo->name, L"My Sample Mod");
    edumod::CopyWide(outInfo->version, L"1.0.0");
    edumod::CopyWide(outInfo->author, L"AuthorName");
    edumod::CopyWide(outInfo->description, L"サンプル Mod の説明文です。");
    outInfo->flags = EDUMOD_FLAG_HAS_CONFIG;
    return 1;
}

EDUMOD_EXPORT int WINAPI EduMod_RegisterConfig(const EduModConfigHost* host, void* hostCtx) {
    edumod::ConfigBuilder b(host, hostCtx);
    b.Category(L"基本設定");
    b.Bool(L"enabled", L"機能を有効にする", L"オン/オフを切り替えます。", true);
    b.Int(L"scale", L"表示倍率 (%)", L"50〜200 の範囲で指定します。", 100, 50, 200, 5);
    b.Choice(L"mode", L"モード", L"動作モードを選択します。", 0, { L"標準", L"軽量", L"高品質" });
    return 1;
}

EDUMOD_EXPORT int WINAPI EduMod_SaveConfig(const EduModConfigValues* values, wchar_t* outErrorMsg, int outErrorMsgCap) {
    edumod::ConfigReader r(values);
    bool enabled = r.Bool(L"enabled", true);
    int scale = r.Int(L"scale", 100);
    int mode = r.Choice(L"mode", 0);
    // INI / JSON 等へ保存...
    return 1;
}
```

### 3. 独自の設定ウィンドウを開く場合（カスタム UI）

独自の Win32 ダイアログや UI を使いたい場合は `EduMod_OpenConfigWindow` をエクスポートします（宣言的 UI と併用も可能です）。

```cpp
EDUMOD_EXPORT int WINAPI EduMod_OpenConfigWindow(HWND parentHwnd, const wchar_t* modsDir) {
    // parentHwnd を親にして独自のモーダル設定ウィンドウを表示
    return 1;
}
```
