# ビルド環境

**ビルド手順の一次情報は `.github/workflows/ci.yml` である。**
CI が実際に通している唯一の構成なので、ローカルもそれに揃える。
本書はそこに書かれていない、**実際にビルドしたマシンの事情と、
そこで詰まった点の記録**である。

ビルド実績のあるマシンを OS の版で呼び分ける。**どの記述も
そのマシンで実際に踏んだことの記録**であって、一般則ではない。
新しいマシンで始めるときは §6 を見ること。

| 呼び名 | OS |
|---|---|
| **Win10 機** | Windows 10 Pro 19045 / x64 |
| **Win11 機** | Windows 11 Pro 26200 / x64 |

## 1. 環境（Win10 機、2026-09-12 時点）

すべて **確認済み**（その場で実行して確かめた）。

| 項目 | 値 | 確認方法 |
|---|---|---|
| Visual Studio | Community 2022 (17.x) と Community 2026 (18.x) が併存 | `vswhere -all -products * -property installationPath` |
| MSBuild (VS2022) | `...\2022\Community\MSBuild\Current\Bin\MSBuild.exe` | `vswhere -version "[17.0,18.0)" -find "MSBuild\**\Bin\MSBuild.exe"` |
| 利用可能な PlatformToolset (x64) | VS2022 が **v143** | `MSBuild\Microsoft\VC\v170\Platforms\x64\PlatformToolsets` を列挙 |
| MSVC ツールチェイン | 14.44.35207（ビルドログの CL.exe のパスによる） | ビルドログ |
| vcpkg のグローバル統合 | **あり**（`%LOCALAPPDATA%\vcpkg\vcpkg.user.props` が `C:\vcpkg` を読み込む） | 同ファイルを読んだ |
| vcpkg のインストール済みライブラリ | **無し**（`C:\vcpkg\installed` にトリプレットが無い） | 同ディレクトリを列挙 |

**ツールセットは v143 を選んだ。** 理由は CI（`windows-2022`）と同じになること。
落ちたときに「CI では通る」が基準として使える。

`blueMSX/Make/msvc2026/` の vcxproj は **v145** を指定しており、
VS18 の MSBuild で使える。Win11 機ではこちらで組んでいる（§7 の 2026-09-29）。

## 2. 手順

```sh
# MSBuild の場所はマシンごとに違うので決め打ちにしない。
# v143 が要るので VS2022 のものを名指しで取る（VS18 の MSBuild には v143 が無い）。
VSWHERE="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
MSBUILD=$("$VSWHERE" -products '*' -version '[17.0,18.0)' \
          -requires Microsoft.Component.MSBuild \
          -find 'MSBuild/**/Bin/MSBuild.exe' | head -1)

# スイッチはダッシュ形式で書く。Git Bash が `/nologo` をパスに変換する（§3.5）。
# ログは作業ツリーの外へ。`.gitignore` は `*.log` を無視しないので、
# 作業ツリーに落とすと未追跡ファイルとして残る。
LOG="$TMPDIR/bluemsx-build.log"
cd blueMSX/Make/msvc2022
"$MSBUILD" blueMSX.sln -nologo -m \
  '-t:blueMSX;TraceWindow;Trainer;SimpleDebugger;McpServer' \
  '-p:Configuration=Release;Platform=x64;BlueMsxPackUpx=false' \
  -p:VcpkgEnabled=false > "$LOG"
```

**`-p:PlatformToolset` は渡していない。** `msvc2022` の vcxproj が v143 を
指定しており、VS2022 にそれが在るため（§1）。無いマシンでの対処は §6。

**3rdparty のダウンロードは要らない。** 依存はリポジトリに同梱されている。

| 引数 | なぜ要るか |
|---|---|
| `/t:blueMSX;TraceWindow;Trainer;SimpleDebugger;McpServer` | CI と同じターゲット（`McpServer` は上流 `55ca0a3f` から。**確認済み(読解)**: `.github/workflows/ci.yml`）。ソリューションには `DeviceViewer` も在るが、**意図的に外してある**（`scripts/ci-package.ps1` の冒頭に明記） |
| `BlueMsxPackUpx=false` | UPX 圧縮を切る。CI も切っている |
| `VcpkgEnabled=false` | §3.1 |

Configuration は `Debug` / `Release` / `Final` の 3 つ、Platform は `x64` / `Win32`
（**確認済み(読解)**: `blueMSX.sln` の構成一覧）。openMSX のような
`Developer` 構成は無い。

**`msbuild ... | tail` のようにパイプで繋がないこと。** パイプラインの終了コードは
`tail` のものになるので、ビルドが失敗しても後続の `&&` が通ってしまう。
ログはファイルにリダイレクトして、終了コードを直接見る。

### Win32 のビルドは追跡ファイルを 2 本書き換える

`blueMSX/Src/BuildInfo/build_info.txt` と `build_number.h` は、**プラットフォームが `Win32` の
ビルドのたびに番号が上がり、`build_number.h` には日時が焼かれる**。どちらも追跡されており、
上流ではリリース時にしか動かない。

**`x64` のビルドでは書き換わらない。** 書き換えるのは `build_info.txt` に付いたカスタムビルドの
`buildnumber.exe` で、このステップは `|Win32` の 6 構成にしか定義されていない
（**確認済み(読解)**: `msvc2022` と `msvc2026` の `blueMSX.vcxproj`。**確認済み**: Release / x64 の
ビルド後に `git status` に出なかった。`msvc2022` は 2026-10-04、`msvc2026` は 2026-09-29。§7）。

**`Win32` でビルドしたら、コミットの前に戻す。** `x64` でも `git status` は見る。

```sh
git checkout -- blueMSX/Src/BuildInfo/build_info.txt blueMSX/Src/BuildInfo/build_number.h
```

放っておくと、上流と衝突する差分とローカルのビルド時刻が成果物に混ざる。
`git add -A` を使うなら特に効く。

### 出力先

| | |
|---|---|
| 実行ファイル | `blueMSX/Make/msvc2022/x64/Release/blueMSX+.exe` |
| プラグイン | 同 `Tools/*.dll` |
| MCP サーバ | 同 `Tools/bluemsx-mcp.exe` |
| 中間ファイル | 同じディレクトリ（`.obj` が同居する） |

`Win32` は `x64` が付かず `blueMSX/Make/msvc2022/Release/` になる
（**確認済み(読解)**: `scripts/ci-package.ps1` のパス組み立て）。

`.gitignore` が `x64/` と `[Rr]elease/` を無視するので、出力は追跡されない
（**確認済み**: `git check-ignore -v` で確認）。

## 3. 詰まりどころ

### 3.1 vcpkg のグローバル統合

`%LOCALAPPDATA%\vcpkg\vcpkg.user.props` が `C:\vcpkg` の props を読み込む。
これは**そのマシンの全 MSBuild C++ プロジェクトに無条件で割り込む**。

**このマシンでは実害が出ていない。** `C:\vcpkg\installed` にライブラリが
一つも入っていないので、足されるものが無い（**確認済み**）。

それでも `-p:VcpkgEnabled=false` を付けている。**付けない場合を試していない**ので、
「付けなくても通る」とは書けない。付けても害は無く、後で vcpkg に
ライブラリが入ったときの事故も防げる。

### 3.2 PowerShell の `>` では出力も終了コードも取れない

**`blueMSX+.exe` は Windows サブシステムのアプリなので、PowerShell から
素直に呼ぶと待たずに返る。** `$LASTEXITCODE` は空、リダイレクト先は 0 バイトになる
（**確認済み**: `& $exe /listromtypes > out.txt` を実行し、両方が空だった）。

`Start-Process` に `-Wait -PassThru -RedirectStandardOutput` を渡すと取れる
（**確認済み**: 同じコマンドが終了コード 0 と 97 行の出力を返した）。

```powershell
$p = Start-Process -FilePath "$dir\blueMSX+.exe" -ArgumentList "/listromtypes" `
     -WorkingDirectory $dir -RedirectStandardOutput $out `
     -NoNewWindow -Wait -PassThru
$p.ExitCode
```

### 3.3 初回起動の既定ドライバでは画面が出ないことがある

**症状**: blueMSX+ の枠は出るが、**MSX の画面が描かれず FPS が 0 のまま**になる。
マシン自体は生成されており、ステータスバーには機種名も VRAM 容量も出る。
エラーダイアログは出ない。

**原因**: 出力先に `bluemsx.ini` が無い状態で起動すると、
**`video.driver=d3d12`** が既定になる（**確認済み**: 初回起動後に生成された
`bluemsx.ini` を読んだ）。この環境ではこのドライバで描画が進まない。

**対処**: 生成された `bluemsx.ini` の該当行を書き換えてから起動する。

```sh
# 出力先の bluemsx.ini
video.driver=directx hw
```

**確認済み**: 同じビルド・同じ機種で、この 1 行を変えただけで
MSX の画面（MSX2+ の青い BASIC 画面）が出た。

**このフォークの変更とは無関係である**（**確認済み**: 変更前のコミットの
ソースでビルドし直しても同じ症状が出て、`video.driver` を変えると同じように直った）。
インストール済みの blueMSX+ が動くのは、そちらの `bluemsx.ini` が
`directx hw` を持っているため。

**エミュレータの挙動を確かめる前に、まずこの 1 行を見ること。**
描画されないだけで「動いていない」ように見えるので、
**無関係な変更を疑って時間を失う。** 実際に失った。

### 3.4 ファイルを書き戻しても再コンパイルされないことがある

**症状**: ソースを元に戻してビルドし直したのに、**壊したままの動作が続く**。
`git diff` は空で、ビルドも成功する。

**原因**: PowerShell の `Copy-Item` は**元ファイルの更新時刻を引き継ぐ**。
退避しておいたファイルを書き戻すと、ソースの時刻が退避した時点まで巻き戻り、
中間ファイル（`.obj`）より古くなる。msbuild は「更新不要」と判断して
**再コンパイルを飛ばす**。リンクは走るので、ビルド自体は成功する。

**確認のしかた**: ソースと `.obj` の更新時刻を見る。
`.obj` の方が新しければ、そのソースの変更は入っていない。

```sh
ls -la --time-style=full-iso blueMSX/Src/Memory/<file>.c
ls -la --time-style=full-iso blueMSX/Make/msvc2022/x64/Release/<file>.obj
```

**対処**: 書き戻したら更新時刻を現在にする。

```powershell
(Get-Item "blueMSX\Src\Memory\<file>.c").LastWriteTime = Get-Date
```

**判別力を確かめるために実装をわざと壊すときは、必ずこれを踏む。**
壊す・戻すのどちらも `Copy-Item` でやりがちなので、
**戻した後に「壊れたままの結果」が出たら、まず時刻を疑う。**

### 3.5 Bash ツールから msbuild を呼ぶと `/nologo` がパスに化ける

**症状**: `MSBUILD : error MSB1008: 1 つのプロジェクトのみを指定できます。`
と出て、続けて `スイッチ: <Git のインストール先>/nologo` が表示される。

**原因**: Git Bash (MSYS2) は `/` で始まる引数を Windows のパスだと見なして
変換する。`/nologo` が Git のインストール先の下のパスになり、
msbuild は 2 つ目のプロジェクト指定として受け取る。

**対処**: ダッシュ形式で渡す。msbuild はどちらも受ける。

```sh
"$MSBUILD" blueMSX.sln -nologo -m \
  '-t:blueMSX;TraceWindow;Trainer;SimpleDebugger;McpServer' \
  '-p:Configuration=Release;Platform=x64;BlueMsxPackUpx=false' \
  -p:VcpkgEnabled=false > build.log
```

**PowerShell から呼ぶときはこの変換が無い**ので `/nologo` のままでよい。
§2 のコマンドもダッシュ形式に直してある。

### 3.6 `strings` がこの環境に無い

`strings <exe> | grep -c <語>` は `command not found` を出したうえで
**grep が 0 を返す**。「語が無かった」と見分けがつかない。

**バイナリは `grep -a` で直接見る。**

```sh
grep -qa "y8960scc" x64/Release/blueMSX+.exe && echo FOUND
```

**ビルドが実際に効いているかの確認にこれを使う。** 実行ファイルの更新時刻だけでは
リンクが走ったことしか分からない。

### 3.7 深いディレクトリでは、チェックアウトも MSBuild も落ちる

**別の枝を建てるために作業ツリーを足すときは、浅い場所に置く。**
一時ディレクトリの奥（絶対パスで 170 文字ほど）に `git worktree add` したところ、2 つ起きた
（**確認済み** 2026-10-04）。

| | 起きること | 対処 |
|---|---|---|
| チェックアウト | `ReleaseFiles/Machines` の長い名前で `Filename too long` になり、作業ツリーが作られない | `git -c core.longpaths=true worktree add ...`。その作業ツリーでの `git` にも同じ指定が要る |
| MSBuild | コンパイルもリンクも通って実行ファイルが出来るのに、**終了コードが 1** になる。リンクのあとで `x64\Release\blueMSX.tlog` を数える後処理が `DirectoryNotFoundException` で落ちる（MSB6003） | 浅い場所で建て直す。`-p:TrackFileAccess=false` では直らなかった |

**後者は「ビルドが失敗した」と読めてしまう。** ログの `error C` と `error LNK` が 0 件で、
エラーが MSB6003 の 1 件だけなら、コードの問題ではない。

### 3.8 版を切り替えたら、中間ファイルを消してから組む

**同じ作業ツリーで別の版をチェックアウトして組み直すと、前の版のヘッダで作った `.obj` が残ることがある。**
上流の先頭を組んだあと、6 週間ほど前の版に切り替えて増分ビルドをしたところ、7 本の `.obj` が再コンパイルされず、
切り替え先には無いシンボルを参照したままリンクで落ちた（`LNK2001`。**確認済み** 2026-10-04）。
なぜ再コンパイルされなかったかは調べていない（**未確認**）。

**このときはリンクで落ちたので気づけた。落ちない取りこぼしは、古い挙動のまま黙って動く。**
版を比べるためのビルドでは、切り替えるたびに出力先（`x64/`）を消してから組む。全部を組み直しても、この機械では 2 分かからない。

## 4. 動かす

**ビルドしただけでは動かない。** `blueMSX/ReleaseFiles/` の中身
（`Machines` / `Databases` / `Themes` / `Keyboard Config` / `Properties` /
`Shortcut Profiles` / `Tools/Cheats`）が実行ファイルの隣に要る
（**確認済み(読解)**: `scripts/ci-package.ps1` が配布物をそう組み立てている）。

初回に一度だけコピーする。約 15MB。出力先は gitignore 済みなので作業ツリーは汚れない。

```sh
DEST=blueMSX/Make/msvc2022/x64/Release
for d in Databases "Keyboard Config" Machines Properties "Shortcut Profiles" Themes; do
    cp -r "blueMSX/ReleaseFiles/$d" "$DEST/"
done
cp -r blueMSX/ReleaseFiles/Tools/Cheats "$DEST/Tools/"
```

`Tools` だけは既にプラグインの DLL が入っているので、`Cheats` を中に足す。
名前は衝突しない（**確認済み**: `ReleaseFiles/Tools` の中身は `Cheats` だけ）。

### 実機の BIOS ROM

リポジトリの `ReleaseFiles/Machines` は**機種定義だけで、実機の BIOS ROM を
含まない**。この状態で使えるのは C-BIOS 系の 24 機種である（**確認済み**:
`/listmachines` が 24 行を返した）。

**ROM の置き場所はマシンごとに違うので、この文書には書かない。**
インストール済みの blueMSX+ があるなら、その `Machines` フォルダの中身を
出力先の `Machines` に重ねればよい。`Shared Roms` も一緒に入る。

```sh
DEST=blueMSX/Make/msvc2022/x64/Release
cp -r "<インストール済み blueMSX+ の Machines>"/* "$DEST/Machines/"
```

**上書きで重ねる。** リポジトリ側にしかない機種定義も残る。

出力先は gitignore 済みなので、**ROM を置いても追跡対象にならない**
（**確認済み**: コピー後に `git status` がクリーンだった）。
`ReleaseFiles/Machines` の側には置かないこと。そちらは追跡される。

**`/listmachines` に出る数は、ROM が揃っている機種の数である。**
`machineIsValid` が `checkRoms` でスロットの ROM ファイルの実在を確かめ、
欠けている機種を落とす（**確認済み(読解)**: `Src/Board/Machine.c:647-690`）。
このマシンでは 253 機種のうち **96 機種**が通った（**確認済み**）。
残りは ROM が揃っていない。

### Y8960 のファームウェア ROM

**Y8960 を駆動する拡張BASIC と BIOS が実在する。**
madscient/MsxSoundSuiteExtension の `y8960bas.rom`、128KB。
Y8960 SCC のマッパーが動けば、これを載せて起動できる
（`../y8960/implementation-plan.md` §8.3）。

**リポジトリに入れてはいけない。** 再配布には MSX ライセンシング
コーポレーションの許諾が要る（`../README.md` の「持ち込んではいけないもの」）。
実機の BIOS ROM と同じく、**gitignore 済みのビルド出力に置く**。

置き場所はマシンごとに違うのでこの文書には書かない。
カード一式（`ROM_Y8960`）に載せて挿す（**未検証** — この経路で起動したことはまだ無い。
ブロックごとの RomType は 2026-11-23 の取り込みで無くなった）。

```sh
blueMSX+.exe /rom1 "<y8960bas.rom のパス>" /romtype1 Y8960
```

`/romtype1` が受けるのは `romTypeToShortString` が返す短縮名である
（**確認済み(読解)**: `Src/Emulator/CommandLine.c` の `romTypeFromShortString`）。
値は `../y8960/implementation-plan.md` §6.1。

### マシン構成は作業ツリーを直接指せる。ただし ROM は付いてこない

`/machinedir` にパスを渡すと、コピーではなく**作業ツリーの
`blueMSX/ReleaseFiles/Machines` を読ませられる**（**確認済み**:
ROM を重ねる前は、コピー側と作業ツリー側で `/listmachines` が同じ 24 機種を返した）。

**ただし作業ツリーには実機 ROM が無い**ので、そちらを指すと C-BIOS 系だけに戻る。
実機機種と作業ツリーの構成を同時に使うことはできない。

| 何を指すか | 使える機種 | テスト構成の置き場所 |
|---|---|---|
| 出力先の `Machines`（既定） | ROM を重ねた分すべて | 出力先。追跡されない |
| `/machinedir` で作業ツリー | C-BIOS 系だけ | 作業ツリー。追跡される |

**Y8960 のテストは C-BIOS 機で足りる**（Y8960 はカートリッジであって、
本体の BIOS に依存しない）ので、どちらでも回せる。

### Y8960 のテスト用マシン構成をどこに置くか

**未決。** 置き場所で性質が変わる。

| 置き場所 | 性質 |
|---|---|
| 出力先の `Machines/` | 追跡されない。使い捨て。ビルド出力を消すと消える |
| `blueMSX/ReleaseFiles/Machines/` | 追跡される。**配布物に入る**（`ci-package.ps1` が `ReleaseFiles` を丸ごと詰める） |

Y8960 が WIP のうちは前者でよい。**配布に載せる段になったら後者へ移す**。
どちらに置いても `/machinedir` で読ませられる。

## 5. ヘッドレスで確かめられること

**blueMSX+ には、ウィンドウを作らずに終わる経路がある。**
`/listspecials` `/listromtypes` `/listmachines` `/listthemes` は、
一覧を標準出力に書いて `exit(0)` する。**エミュレータのウィンドウが
作られる前**である（**確認済み(読解)**: `Src/Win32/Win32.c` の
`commandLinePrintLists` と、それを呼ぶ 4892 行の `exit(0)`）。

実測でもウィンドウは出なかった（**確認済み**: 実行後に
`Get-Process "blueMSX+"` が空。終了コード 0）。

出力は標準出力に出る。リダイレクトされていればそこへ、されていなければ
親コンソールを借りる（**確認済み(読解)**: 同ファイル 4255-4300 行の
`consoleWrite`）。**openMSX と違い、コンソールに出力できる。**

| 手段 | 確かめられること |
|---|---|
| `/listromtypes` | **RomType が登録されたか。**表示名と短縮名もそのまま出る |
| `/listmachines` | **マシン構成が読めるか。** `config.ini` をパースし、スロットの ROM ファイルの実在まで見る（**確認済み(読解)**: `machineIsValid` が `machineCreate` を呼び、`checkRoms` で ROM の実在を確かめる） |
| `/listspecials` | 内蔵カートリッジの一覧 |
| `/listthemes` | テーマが読めるか |

### 確かめられないこと

**デバイスの生成は走らない。** `machineIsValid` は `config.ini` のパースと
ROM の実在までで、`machineInitialize()`（`romMapper*Create` を呼ぶところ）
には届かない。したがって次は**エミュレータを実際に起動しないと分からない**。

- I/O ポートの登録が通ったか（重なって黙って落ちていないか）
- 音が出るか
- レジスタの挙動

**起動するとウィンドウが出る。人間の並行作業と衝突しうるので、
走らせる前に一声かけること。自動で繰り返し起動しない。**

**MSX 側の操作は自動化できない。** `SendKeys` でキーを送っても MSX には
届かない（**確認済み**: BASIC の画面に文字が出ないことを写して見た）。
DirectInput 経由と見られる（**未確認**）。
BASIC からコマンドを打つ必要がある検証は、**人の手を借りるしかない**。

音声は `mixerStartLog()` が WAV に落とせる（**確認済み(読解)**:
`Src/SoundChips/AudioMixer.c:630`、UI からは `Src/Emulator/Actions.c:406`）。
**コマンドラインから開始する手段は見当たらない。**

### 5.1 画面に出た結果は自動で読める

**スクリーンショットのコマンドラインオプションは無い**（**確認済み(読解)**:
`Src/Emulator/CommandLine.c` の `cmdLineOptions`）。
PowerShell から、ウィンドウ自身に描かせて写す。

```powershell
$env:LIB = ""; $env:INCLUDE = ""   # §3.1。空でないと Add-Type が止まる
Add-Type -AssemblyName System.Drawing
$sig = @'
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);
[DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);
public struct RECT { public int Left, Top, Right, Bottom; }
'@
Add-Type -MemberDefinition $sig -Name Win -Namespace Cap | Out-Null

$p = Start-Process -FilePath "$dir\blueMSX+.exe" `
     -ArgumentList '/machine','"<機種名>"' -WorkingDirectory $dir -PassThru
while ($p.MainWindowHandle -eq 0) { Start-Sleep -Milliseconds 500; $p.Refresh() }
Start-Sleep -Seconds 14        # 起動が終わるまで。速度 50% ならもっと要る

$r = New-Object Cap.Win+RECT
[void][Cap.Win]::GetWindowRect($p.MainWindowHandle, [ref]$r)
$bmp = New-Object System.Drawing.Bitmap ($r.Right-$r.Left), ($r.Bottom-$r.Top)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$hdc = $g.GetHdc()
[void][Cap.Win]::PrintWindow($p.MainWindowHandle, $hdc, 2)   # 2 = PW_RENDERFULLCONTENT
$g.ReleaseHdc($hdc)
$bmp.Save($shot, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $bmp.Dispose(); Stop-Process -Id $p.Id -Force
```

**`Add-Type` は `$env:LIB` が実在しないディレクトリを指していると止まる。**
vcpkg のグローバル統合（§3.1）がそれを置いていく。空にしてから呼ぶ
（**確認済み**: 空にしない実行が「`LIB 環境変数` で指定された無効な検索パス」で
落ち、空にした実行が通った）。

**`-PassThru` は型の配列を返す。** `$w::GetWindowRect` は
`MethodNotFound` になる。`[Cap.Win]::` と型名で呼ぶこと。

**`CopyFromScreen` で画面から写さないこと。** 画面の画素を読むので、
エミュレータの手前にある別のウィンドウの中身がそのまま画像に入る。
利用者が見ている内容を撮ることになる。`PrintWindow` はウィンドウ自身に
描かせるので、手前に何があっても読まない（**確認済み**: この方法で MSX の画面が
読めた。**別のウィンドウが重なった状態で撮ったことはない** — 重なっても読めることは
API の仕組みからの見立てで、**未検証**）。

**これで自動で読めるのは「画面に出る結果」までである。**
音は §5.2、キー入力とウィンドウを出さない実行は §5.3。

### 5.2 音は WAV に書き出して読める

**WAV の書き出しはコマンドラインオプションには無いが、メニューコマンドにある**
（`Src/Win32/Win32Menu.c` の `ID_FILE_LOGWAV` = 40016。開始と停止のトグル）。
ウィンドウに `WM_COMMAND` を `PostMessage` すれば、前面に出さずに操作できる
（**確認済み** 2026-09-13: 送って WAV が書かれた）。

```powershell
$sig = '[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);'
Add-Type -MemberDefinition $sig -Name PM -Namespace SndCap | Out-Null
[void][SndCap.PM]::PostMessage($p.MainWindowHandle, 0x0111, [IntPtr]40016, [IntPtr]::Zero)  # 開始
Start-Sleep -Seconds 25
[void][SndCap.PM]::PostMessage($p.MainWindowHandle, 0x0111, [IntPtr]40016, [IntPtr]::Zero)  # 停止
```

| | |
|---|---|
| 書き出し先 | ビルド出力の `Audio Capture/`、名前は `<ROM 名>_NN.wav`。`x64/` の下なので gitignore の内側 |
| 前提 | `bluemsx.ini` の `capture.audioPromptFilename=no`（既定値）。`yes` だと保存ダイアログが出て止まる |
| 形式 | 16bit ステレオ、44.1kHz（**確認済み**: Python の `wave` で読んだ） |

**聴いて分かることの一部は、これで機械が判定できる。** 使い方の例は
`doc/fork/y8960/tests/sndtest.asm` と `analyze-sndtest.py`（音程の並びで判定する）。

### 5.3 ウィンドウを出さずに走らせ、キーを押す

`/hidden` を付けるとウィンドウを出さず、音も鳴らさない（WAV は録れる）。
キーは `WM_COPYDATA` でキーマトリクスに押す。形式と振る舞いは
`doc/fork/automation/plan.md` §3、PowerShell の道具は
`doc/fork/automation/tests/BlueMsxControl.ps1`。

**隠したウィンドウは `Process.MainWindowHandle` に出ない。** クラス名 `blueMSX` と
プロセス ID で探す（`BlueMsxControl.ps1` の `Find-BlueMsxWindow`）。

**PowerShell から Win32 の文字列引数に `$null` を渡すと空文字列になる。**
`FindWindowEx` の窓名に `$null` を渡すと何も見つからない（**確認済み**）。
`[NullString]::Value` を渡すか、C# 側で `null` を渡す。

**枝を切り替えたら、試す前にその枝でビルドし直す。** 出力先 `x64/Release` は枝で共有なので、
最後にビルドした枝の実行ファイルが残る。別の枝の実行ファイルでは、その枝にしか無い
ROM タイプを使う機種が `unknown machine` になる（**確認済み**）。

**`/rootdir` で設定と出力を人の使っている場所から分ける。** 新しい設定ファイルは
ビデオドライバが `d3d12` になる。表示ありで走らせると、この機械では
エミュレータの画面が白いままだった（**確認済み**。原因は調べていない）。`/hidden` なら描かないので影響しない。

**設定を渡すなら、`/rootdir` の先に `bluemsx.ini` を先に置く。1 行目に `[config]` が要る。**
見出しが無いと、書いたキーは黙って無視され、既定値で走る（**確認済み** 2026-10-04:
`sound.chip.y8950BackendActive=2` だけを書いた ini では emu8950 のまま走った）。

**渡した設定が効いたかは、終了後の ini で確かめる。** エミュレータは終了時に設定を書き戻す。
**同じキーが 2 回出ていたら、渡した値は読まれていない**（見出しの前に自分の行、後ろに既定値が並ぶ）。
1 行目だけを見ると自分の行が見えるので、キーの出現をすべて数える。

## 6. 別のマシンで再開するとき

§1 と §3 は**実際に踏んだことの記録**であって、どのマシンでも同じとは限らない。
別のマシンでは次を確かめ直すこと。

1. **v143 が使えるか**（§1）。VS ごとに
   `MSBuild/Microsoft/VC/*/Platforms/x64/PlatformToolsets` を列挙する。
   無ければ `msvc2026`（v145）を使うか、`-p:PlatformToolset` で上書きする
2. **vcpkg のグローバル統合の有無と、インストール済みライブラリ**（§3.1）
3. **`ReleaseFiles` のコピー**（§4）。ビルドしただけでは動かない
4. **実機の BIOS ROM の置き場所**（§4）。マシンごとに違うのでこの文書には
   書いていない。無くても C-BIOS 系 24 機種は動く

`x64/` 配下は全部生成物なので、clone して §2 と §4 を踏めば復元できる。

## 7. 実行経緯

### 2026-09-12（Win10 機の立ち上げ）

- `.github/workflows/ci.yml` がビルド手順の一次情報であることを確認。
  ターゲット・構成・`BlueMsxPackUpx=false` はここから採った
- 環境を調査。VS2022 と VS2026 が併存、v143 が使える、
  vcpkg のグローバル統合はあるがライブラリは空
- **Release / x64 のビルドが通ることを確認（確認済み）**
  - **0 エラー / 7 警告 / 2 分 2 秒**
  - 警告はすべて既存のもの（`GetVersionExA` の C4996 が 4 件ほか）。
    このフォークで足したコードは無いので、**すべて上流由来**である
  - `LNK4286` / `LNK2005` は 0 件。vcpkg による汚染は起きていない
  - 出力: `blueMSX+.exe` (6.3MB) と プラグイン 3 本
- `ReleaseFiles` を出力先にコピー（§4）
- **ヘッドレスで走る経路を発見した（確認済み）**。
  `/listromtypes` が終了コード 0 と 97 行の出力を返し、
  プロセスもウィンドウも残らなかった。
  `/listmachines` は 24 機種を返した（ROM が揃っている C-BIOS 系）
- **`/machinedir` で作業ツリーの `Machines` を直接読ませられることを確認（確認済み）**。
  コピー側と同じ 24 機種が返った
- PowerShell の `>` では GUI サブシステムのアプリの出力も終了コードも取れないことを
  実測（§3.2）。`Start-Process -Wait -PassThru -RedirectStandardOutput` に切り替えた
- **実機の BIOS ROM を出力先に重ねた**（§4）。`/listmachines` が 24 機種から
  **96 機種**に増えた（**確認済み**）。コピー後も `git status` はクリーンで、
  ROM は追跡されていない
- **`msvc2026`（v145）と `Win32` プラットフォーム、`Debug` / `Final` 構成は
  試していない**

### 2026-09-29（Win11 機の立ち上げ）

- **VS は 18（Community）だけで、x64 の PlatformToolset は `v145` と `ClangCL`**。
  v143 が無いので、§6 の 1 に従い **`msvc2026` を使った**。MSBuild は
  `vswhere -version "[18.0,19.0)"` で取る。§2 のコマンドの `cd` 先を `msvc2026` にする
- **Release / x64 のビルドが通ることを確認（確認済み）**。0 エラー / 7 警告 / 3 分 48 秒。
  警告は Win10 機と同じ系統（`GetVersionExA` の C4996 ほか）で、Y8960 のファイルには出ていない。
  出力は `blueMSX/Make/msvc2026/x64/Release/`（gitignore 済み。**確認済み**: `git check-ignore`）
- **このビルドの後、`build_info.txt` と `build_number.h` は書き換わっていなかった**
  （**確認済み**: `git status` がクリーン）。`msvc2026` の Release/x64 に限った観測で、
  `msvc2022` や他の構成では確かめていない。§2 の戻す手順は、コミットの前に `git status` を見て要るときだけ踏む
- **pasmo が無い。** 試験 ROM は z88dk の `z80asm` で組めた。`make-*.py` は
  `pasmo --bin <src> <out>` の形で呼ぶので、その形を `z80asm -b` に中継するバッチを
  作業ツリーの外に置いて渡した。z80asm はソースの隣に中間ファイルを書くので、
  中継はソースを写してから組む。`sndtest` `banktest` `ssgstest` `keytest` の 4 本が組め、
  どれも走った（`../y8960/implementation-plan.md` §11 の (31)）。pasmo の出力とバイト単位で
  一致するかは、この時点では確かめていない（Win10 機で確かめた。下の 2026-10-04）
- `ReleaseFiles` のコピー（§4）と、試験用の機種構成（`../y8960/tests/` の 4 構成）を
  出力先の `Machines` に置いた。実機の BIOS ROM は重ねていない（C-BIOS 系で足りる）

### 2026-10-04（Win10 機、上流 `83d8f0f1` の同期）

- **pasmo も z80asm も PATH に無い**（**確認済み**: `Get-Command`）。どちらもこのマシンには在るので、
  場所を名指しで渡す。場所はマシンごとに違うのでこの文書には書かない
- **z88dk の `z80asm`（中継越し）と pasmo は、試験 ROM 4 本でバイト単位で同じ出力になる**
  （**確認済み**: `banktest` `ssgstest` `sndtest` `keytest` を両方で組み、ハッシュを比べた。
  版の表示は pasmo が `0.5.4.beta2`、z80asm が `22110-51889e5300-20231220`）。Win11 機で残っていた
  「pasmo の出力と一致するか」は、この 2 つの版についてはこれで決着した。**どちらで組んでもよい**
- **z80asm は環境変数 `Z80ASM` を追加のコマンドラインオプションとして読む。** 中継にアセンブラの場所を
  この名前の変数で渡すと、z80asm が自分の実行ファイルをソースとして読み、`invalid character` で止まる
  （**確認済み**: 変数名だけを変えたら通った）。場所を渡す変数は別の名前にする
- **このビルドでも `build_info.txt` と `build_number.h` は書き換わらなかった**（**確認済み**: ビルド後の
  `git status` に出なかった）。x64 では書き換えるステップが走らないため（§2）

### 2026-10-27（Win11 機、`v3.1.1-y8960.5` の確認）

- **`z80asm` が終わらなかった。** PATH の上の z88dk の `z80asm -b` に、`org` と `db` の 2 行だけのソースを渡しても
  15 秒で戻らず、出力も中間ファイルも出なかった（**確認済み**: 標準入力をファイルから与えても同じ）。環境変数
  `Z80ASM` は無く、`Z88DK_HOME` と `ZCCCFG` だけがある。**原因は調べていない。** 試験 ROM は前に組んだものを使った
  （`../README.md` の「リリースの記録」）。次に組むときは、まずこの 2 行のソースで `z80asm` が戻るかを見る

### 2026-11-04（Win11 機、`v3.1.1-y8960.6` の確認）

- **`z80asm` はこの日も戻らなかった。** 同じ 2 行のソースで、PATH の上の `z80asm.exe` も、同じ `bin` の
  `z88dk-z80asm.exe` も 15-20 秒で戻らず、出力も中間ファイルも出なかった。次のどれでも変わらなかった
  （**確認済み**）: `Z88DK_HOME` と `ZCCCFG` を外す、標準入力を空にする、Bash ツールのサンドボックスを外す、
  PowerShell の `Start-Process` から起動する（子プロセスは無かった）。**`z88dk-z80asm.exe -h` も 10 秒のうちに何も出さなかった**（戻ったかどうかは見ていない）。
  **原因は調べていない。** このマシンには pasmo も無い。試験 ROM を組むのは、もう 1 台のマシンか、z88dk を入れ直してから

### 2026-11-05（Win11 機、音源どうしの音量比の追随）

- **試験 ROM は zmac で組めた。** このマシンには zmac があり、`zmac -o <out>.cim <src>` が素のバイナリを書く。`make-*.py` が呼ぶ
  `pasmo --bin <src> <out>` の形を zmac に中継するバッチを作業ツリーの外に置いて渡し、`sndtest` `banktest` `v099test` `adpcmtest` の
  4 本が組めた。中継の中で出力のパスの `/` を `\` に直さないと、cmd の `move` が失敗する。場所はマシンごとに違うので書かない
- **zmac の出力は pasmo とバイト単位で一致した**（**確認済み**: `324b78a1` の `banktest.asm` を zmac で組み、出力先にあった
  `banktest.rom`（2026-10-26 に pasmo で組んだもの）の先頭 3107 バイトと `cmp` で比べた。直前の版 `c42c0ba3` のソースでは一致しない
  ので、比べ方に判別力はある）。確かめたのはこの 1 本だけ
- 出力先の `Machines/MSX2+ - Sony HB-F1XDJ` には `config.ini` しか無く、`run-dos.ps1` は録音も画面も残さずに終わった（エラーは
  出ない）。展開してある blueMSX+ から ROM 7 本を一時的に写して回し、終わってから消した

### 2026-11-13（Win11 機、上流 `55ca0a3f` の同期）

- **上流が `McpServer` のプロジェクトを足し、CI のターゲットに入れた。** §2 のターゲットに足した。Release / x64 で 0 エラー / 0 警告
  （**確認済み**）。出力は `Tools/bluemsx-mcp.exe`
- 試験 ROM 5 本（`banktest` `sndtest` `v099test` `adpcmtest` `keytest`）を 2026-11-05 と同じ zmac の中継で組めた。中継では出力のパスを
  `%~f3` で受け、`move` が通った
- **出力先の `(banktest)` の構成は、構成の隣の `banktest.rom` を読む。** `check-test-machines.py` は `config.ini` だけを比べるので
  （**確認済み(読解)**: 同スクリプトの 20-27 行）、この ROM が古いままでも `same` と出る。10-26 の ROM が残っていて、今のソース（11-04）から
  組んだものと違った（`cmp`）。組み直した ROM を写して回した。**同スクリプトは、構成の隣にある ROM を「比べていない、組み直す」と
  出すようにした**（**確認済み**: 出力先で走らせ、`(banktest)` の下に 1 行出た）
- 比べるためのマージ前の実行ファイルは、`git worktree add` で `%TEMP%` の直下に取り出して組んだ（scratchpad の下は長すぎる。§3.7）。
  組んだ後は作業ツリーごと消した

### 2026-12-25（Win11 機、ハードウェア v0.9.23 への追随）

- PR の枝 `fix/y8960-v0.9.21` を、本体の作業ツリーの `x64/pr` に `git worktree add` で取り出して組んだ。`x64/` は `.gitignore` に在るので
  本体の `git status` に出ず、パスも短い（§3.7）。`msvc2026` の Release / x64 で 0 エラー / 6 警告 / 4 分 35 秒（**確認済み**）
- 上流 `2ad09340` に載せ直した後は、x64 が 3 分 20 秒、Win32 が 2 分 50 秒で、どちらも 0 エラー（**確認済み**）。`msvc2026` の Win32 も
  `BuildInfo/` の 2 本を書き換えた。§2 のとおり戻す
- 試験 ROM は 2026-11-05 と同じ zmac の中継で組めた
- **このマシンには `FS-A1ST` の BIOS の ROM が見つからない。** turboR を使う試験は通していない
