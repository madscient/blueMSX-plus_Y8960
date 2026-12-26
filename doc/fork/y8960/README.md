# Y8960 エミュレーション実装 — 文書の役割

Y8960 カートリッジのエミュレーションを blueMSX+ に追加する作業のための文書。
Y8960 対応は upstream には存在しない、このフォーク固有の機能である。

作業時の規則は `doc/fork/ai/README.md`、フォーク全体の事実関係は
`doc/fork/README.md` にある。**ルートの `CLAUDE.md` は索引だけ**で、
規則の中身は置かない（追跡されてはいる。`.gitignore` が上流の除外を
打ち消している）。

## 文書一覧

| 文書 | 読者 | 役割 |
|---|---|---|
| `README.md` (本書) | 開発者・AI | 文書の役割の記録・索引 |
| `user-guide.md` | **エンドユーザー** | Y8960 対応の使い方。**経緯・内部の識別子・開発文書への参照を書かない** |
| `hardware-notes.md` | 開発者・AI | Y8960 ハードウェア仕様の調査結果。**madscient/openMSX_Y8960 からの写し**（情報リソース。blueMSX+ の成果物ではない） |
| `implementation-plan.md` | 開発者・AI | blueMSX+ 側の実装計画・決定事項・実行経緯 |

`implementation-plan.md` が**作業計画と経緯を記録する文書**である。
セッションをまたぐ引き継ぎ情報・見送った判断・訂正はすべてここに書く。
**引き継ぎの入口は同 §0。**

**`user-guide.md` を直すときは、書く主張を先にコードか実行で確かめる。**
エンドユーザー向けの文書には確度の印を付けられないので、
確かめられないものは本文に書かず、同文書の「動作の確認が済んでいない機能」に置く。

### テスト

| ファイル | 役割 |
|---|---|
| `tests/banktest.asm` + `make-banktest.py` | MSX 側で走る回帰テスト。バンクマッパー・窓・ミラー・タイマ・OPLLEX・OPL2EX・SSGS・OPM。128KB に展開 |
| `tests/sndtest.asm` + `make-sndtest.py` + `analyze-sndtest.py` + `run-sndtest.ps1` | SCC の音と定位、ミキサーの SCC 音量とマスター、OPM の音と音量と左右。録音した WAV を音程・レベル比・左右で判定する。16KB |
| `tests/adpcmtest.asm` + `make-adpcmtest.py` | OPL2EX の ADPCM がサンプルを時刻どおりに終えるか。`C0h`/`C1h` を叩くので、本体の MSX-AUDIO にも使える。16KB |
| `tests/v099test.asm` + `make-v099test.py` | ハードウェアの v0.9.5〜v0.9.9 で変わったポートの読み。System Controller、C1h、PCM_BSY、MSX-TIMER のレジスタと刻み、A2h での SSG2 と本体 PSG。特殊カートリッジに挿す。16KB |
| `tests/v0920test.asm` + `make-v099test.py` | ハードウェアの v0.9.20 で変わったポート。`7FFFh` の bit4 と OPL2 の `C2h`/`C3h`、窓の turboR PCM（`7FE0h`/`7FE1h`）の読み・刻み・比較器・RAM バンクでの引っ込みと、turboR の BIOS と同じ手順の再生・録音の間隔。PCM は v0.9.23 の RTL の動きを期待する。特殊カートリッジに挿す。16KB |
| `tests/timer100.asm` + `make-timer100.py` | MSX-TIMER の最長のカウント（終端値 255・分解能 7）で、約 100 秒後に割り込みが来るか。VDP のフレーム割り込みを切り、フレームは状態レジスタで数える。実時間で約 2 分かかるので、ほかの試験と分けてある。特殊カートリッジに挿す。16KB |
| `tests/run-screen.ps1` | 試験 ROM を `/hidden` で走らせ、決めた時刻に画面を撮る。構成が ROM を持つなら `-Rom` は要らない |
| `tests/check-irq-lines.py` | 割り込みの線（`boardSetInt` のビット）を立てるファイルを全ソースから並べ、フォークのファイルの線が上流のものと重なれば終了コード 1。名前は `Board.h` の表（`BOARD_INT_*`）から読み、表にあって `Board.c` の `BOARD_INT_EACH` に無い 1 ビットの名前も 1 で報告する（上流のビルド時の検査はその名前を見ない）。上流を取り込むたびに走らせる（`../README.md` の「上流との関係」）。別の枝の木にも `--src` で向けられる |
| `tests/run-dos.ps1` + `dsk-extract.py` + `wav-envelope.py` | MSX-DOS をフォルダから起動し、カード一式を挿してハードウェア側のサンプル曲（`y8960_fm_sample/`）を流して録る。DOS のシステムファイルは手元の起動ディスクから取り出す。録音は 1 秒ごとの大きさで読む |
| `level/make-tones-rom.py` | openMSX_Y8960 の音量測定の音列（`doc/fork/y8960/level/`）を、カード一式に載せる ROM にする。音源どうしの音量比を測るための道具で、回帰テストではない |
| `tests/opllex-bank-probe.c` | OPLLEX のコア単体試験（ヘッドレス）。バンクとパン |
| `tests/opl2ex-probe.cpp` + `opl2ex-host-stub.c` | OPL2EX のコア単体試験（ヘッドレス） |
| `tests/ssgs-probe.c` + `ssgs-host-stub.c` | SSGS のコア単体試験（ヘッドレス）。配置・音量・パン・GPIO・6 ビットの番号・A2h の読み |
| `tests/opllex-state-probe.c` | OPLLEX のステートの単体試験（ヘッドレス）。ラッパーのソースを取り込む |
| `tests/msx-timer-probe.c` + `opl2ex-host-stub.c` | MSX-TIMER の単体試験（ヘッドレス）。分解能を下げたときの終わり |
| `tests/opllex-eg-probe.c` | OPLLEX の EG の単体試験（ヘッドレス）。SL = 0 のスロットが DR によらず頂点に留まること（Y8960 の RTL、emu2413#24） |
| `tests/pcm-probe.c` + `pcm-host-stub.c` | turboR PCM と 1 ビット音の単体試験（ヘッドレス）。ダブルバッファと 1368 クロックの時計、ミュート、SEL、ABh のビット操作とモード設定、SSGS の 1ch との音量比、マスターだけが効くこと、ステート。読みと出る値は v0.9.23 の RTL をクロック単位で写したモデルに、読みは本体の `romMapperTurboRPcm.c` にも、1 ビット音の最短パルスは RTL を写したモデルに突き合わせる |
| `tests/pcmtest.asm` + `make-pcmtest.py` + `analyze-pcmtest.py` + `run-pcmtest.ps1` | turboR PCM と 1 ビット音を、エミュレータの中で SSG の 1ch と比べる。最終ミックスの録音を基本波の大きさで判定する。`A5h` のミュートが 5 つの音源と 1 ビット音を止めることも見る。本体のキーボードのチャンネルを設定で切って録る。16KB |
| `tests/MSX2+ - C-BIOS + Y8960 (whole cart)/` | Y8960 を**持たない** C-BIOS の MSX2+。`/rom1 <rom> /romtype1 Y8960` で、試験 ROM をカード一式に載せて挿す。Y8960 の試験はすべてこれで回す（ブロックごとの RomType は無い） |
| `tests/MSX2+ - C-BIOS + MSX-AUDIO/` | Y8960 を**持たず**、本体に MSX-AUDIO（ROM 無しの Y8950）を置いた構成。`adpcmtest.rom` を素の ROM として挿し、本体の MSX-AUDIO のバックエンドを試す |

コア単体試験のビルド手順は各ファイルの冒頭にある。

## 状態

**8 ブロックすべてに中身が入り、MSX 側から確かめられるものは確かめ終えた。**
DCSG と、OPLLEX / OPL2EX の 2 回路目は 2026-10-16 の仕様書で消え、外してある。OPM は 2026-10-20 の仕様書で増えた。
System Controller（識別だけ）は、ハードウェアの v0.9.9 に追随したときに足した（2026-11-04）。
ハードウェアの v0.9.19 の turboR PCM と 1 ビット音は、上流に入ったもの（#212）を 2026-12-20 に取り込んだ。
v0.9.20〜v0.9.23 への追随は、上流へ出す枝 `fix/y8960-v0.9.21` にだけある。
`pcm-probe`・`v0920test`・`pcmtest` の H と I・`banktest` の 24 は、その枝の木か、取り込んだ後の木で回す。
本体内蔵の `MSX2++` は別のハードウェアになるとの回答で、2026-10-17 に撤去した。
MSX-MIXER だけは実機側が未実装で、入口（値を憶える）までで止まっている。

**Y8960 は blueMSX+ に入り（#152）、2026-11-23 からこの枝のコードは上流と同じである**（`../README.md` の「上流との関係」）。
ミキサーは上流のもので、ブロックごとの RomType は無い。

**現在地・次の一手・確かめずに残してあることは `implementation-plan.md` §0。**
セッションをまたぐときはそこを最初に読む。残る未決は同 §9。

**カートリッジ内の音源ブロックは等価回路であって、本体のチップではない。**
フォークではそのため本体のコアを共有しなかった（同 §11 の 2026-09-12 (10)）。上流は SCC と OPM を共有のコアで動かす形にした。

**ハードウェア仕様は `hardware-notes.md` だけを見ないこと。**
写しより新しい情報が `implementation-plan.md` §3.3 にある。

## テストの回し方

構成フォルダをビルド出力の `Machines/` にコピーし、試験 ROM をカード一式に載せて挿す。

```sh
DEST=blueMSX/Make/msvc2022/x64/Release/Machines
cp -r "doc/fork/y8960/tests/MSX2+ - C-BIOS + Y8960 (whole cart)" "$DEST/"
py "doc/fork/y8960/tests/make-banktest.py" <pasmo.exe> <dir>/banktest.rom
powershell -File doc/fork/y8960/tests/run-screen.ps1 -Exe <ビルド出力>/blueMSX+.exe -Rom <dir>/banktest.rom -Shot <dir>/banktest.png -Seconds "16 60"
```

`banktest` の画面に出る行のうち、**`OK` / `NG` のものは機械判定**、
`(LISTEN)` のものは**人が聴いて判定する**。期待する聞こえ方は各行に書いてある。

```
1 ROM BANKS: OK        6 TIMER COUNTS: OK     12 SSGS (LISTEN)        17 SCC WINDOW BANK2: OK
2 RAM WRITE: OK        7 TIMER FLAG: OK       13 WINDOW, BANK 20: OK  18 NO SCC IN BANK3: OK
3 ROM PROTECT: OK      9 OPLL (LISTEN)        14 PAGE 0 NO WRITE: OK  19 TIMER INTERRUPT: OK
4 SCC WINDOW: OK      10 OPL2 READ BACK: OK   15 MIRROR AT 0000H: OK
5 TIMER ENABLER: OK   11 OPL2 (LISTEN)        16 MIRROR C000H,E000H: OK
```

8 番は DCSG だったので無い。番号は詰めていない。

画面がスクロールするので、1 から 12 は起動後 16 秒ほど、
残りは 60 秒ほどで撮る。

`sndtest` はカード一式に載せて挿して起動し、その間の音を WAV に書き出して判定する。
書き出しの開始と停止はウィンドウへの `WM_COMMAND`（`doc/fork/build/README.md` §5.2）。

`run-sndtest.ps1` が `/hidden` で起動して録音し、WAV を指定の場所に置く。ウィンドウも音も出ない。

```sh
py "doc/fork/y8960/tests/make-sndtest.py" <pasmo.exe> <dir>/sndtest.rom
powershell -File doc/fork/y8960/tests/run-sndtest.ps1 -Exe <ビルド出力>/blueMSX+.exe -Rom <dir>/sndtest.rom -Wav <dir>/sndtest.wav
py "doc/fork/y8960/tests/analyze-sndtest.py" <dir>/sndtest.wav
```

`adpcmtest` は 2 行を出す。どちらも機械判定で、`/hidden` で回せる。

```sh
py "doc/fork/y8960/tests/make-adpcmtest.py" <pasmo.exe> <dir>/adpcmtest.rom
powershell -File doc/fork/y8960/tests/run-screen.ps1 -Exe <ビルド出力>/blueMSX+.exe -Rom <dir>/adpcmtest.rom -Shot <dir>/adpcmtest.png
```

```
1 POLL: OK 04F5        2 WAIT: OK
```

1 の数字は EOS を待つループが回った回数で、サンプルの長さ 20.6ms は 04F8h 回に当たる。
時計が進まないコアでは 1 が `NG` になる（1 秒待っても EOS が立たない）。

`v099test` は 7 行を出す。どれも機械判定で、`/hidden` で回せる。System Controller を持つのは特殊カートリッジだけなので、
`(whole cart)` に `/romtype1 Y8960` で挿す（`run-screen.ps1` の既定）。

```sh
py "doc/fork/y8960/tests/make-v099test.py" <pasmo.exe> <dir>/v099test.rom
powershell -File doc/fork/y8960/tests/run-screen.ps1 -Exe <ビルド出力>/blueMSX+.exe -Rom <dir>/v099test.rom -Shot <dir>/v099test.png
```

```
1 SYSCTRL: OK          4 TIMER REG: OK        7 SSG1 READ: OK
2 OPL2 READ: OK        5 TIMER CLK: OK 41
3 PCM_BSY: OK          6 SSG2 READ: OK
```

5 の数字は MSX-TIMER が 6 フレームで数えた値で、60Hz の機種では 41h（65）になる（**確認済み**）。50Hz では 4Eh（78）前後の
はず（**未検証**: 計算値で、50Hz の機種では走らせていない）。
`NG` は、最初に外れた段の番号と読んだ値を出す。7 は SSGS が本体 PSG の読みを乱さないことを見る番人で、
v0.9.9 より前の版でも OK になる。

`v0920test` は 8 行を出す。どれも機械判定で、`/hidden` で回せる。`make-v099test.py` の 3 つ目の引数に渡して組む。
本体に MSX-AUDIO と PCM の無い機種で回す（閉じたポートが FFh と読めることを見るため）。

```sh
py "doc/fork/y8960/tests/make-v099test.py" <pasmo.exe> <dir>/v0920test.rom v0920test.asm
powershell -File doc/fork/y8960/tests/run-screen.ps1 -Exe <ビルド出力>/blueMSX+.exe -Rom <dir>/v0920test.rom -Shot <dir>/v0920test.png
```

```
1 ENABLER 2: OK        4 PCM COUNT: OK 0624       7 PCM PLAY: OK
2 OPL2 PORT: OK        5 PCM INPUT: OK            8 PCM REC: OK
3 PCM READ: OK         6 RAM BANK: OK
```

4 の数字は PCM の時計が 6 フレームで刻んだ回数で、60Hz の機種では 0624h 前後になる（1368 クロックごと。v0.9.22 までの RTL の 1364 クロックなら 0628h）。

`pcmtest` は、SSG の 1ch、PCM（シングルバッファ、ダブルバッファ）、1 ビット音（ABh、AAh）、PCM（マスター 40h、SSG の音量 40h）、
窓（`7FE0h`）から書いた PCM、約 3.9µs のパルスの列で作った 1 ビット音の 9 区間を、それぞれ約 1kHz の矩形波で鳴らす。
最初に、`A5h` に書く前の SSG が聞こえないこと（カードがミュートで始まること）も見る。聞こえれば区間が 1 つ増えて落ちる。
続く 5 区間は、SSG・OPLL・OPL2・OPM・SCC を 1 つずつ鳴らし、鳴らしたまま `A5h` でミュートする。音が約 0.5 秒で止まれば通る。
`run-pcmtest.ps1` は、本体のキーボードのチャンネルを切った設定ファイルを置いた
`/rootdir` で `run-sndtest.ps1` を呼ぶ（本体の PPI も同じ書き込みでキークリックを鳴らすため）。

```sh
py "doc/fork/y8960/tests/make-pcmtest.py" <pasmo.exe> <dir>/pcmtest.rom
powershell -File doc/fork/y8960/tests/run-pcmtest.ps1 -Exe <ビルド出力>/blueMSX+.exe -Rom <dir>/pcmtest.rom -Wav <dir>/pcmtest.wav
py "doc/fork/y8960/tests/analyze-pcmtest.py" <dir>/pcmtest.wav
```

パルスの列は、間隔が最短の保持（約 11.9µs）より短いので、一続きの High になって ABh の矩形波と同じ大きさで鳴る。
期待する大きさは RTL（v0.9.19 の `mixier.v`）のミキサーの単位から出す。SSG の 1ch（最大・中央）が 723 × 16、PCM のフルスケールが
255 × 64（+2.99dB）、1 ビット音が 2^14（+3.02dB）。

### ハードウェア側のサンプル曲

Y8960_Cartridge の `y8960_fm_sample/` にある `CANCAN.COM`（全音源、約 72 秒）と `BRAND3.COM`（OPM と OPL2、約 5 分）は
MSX-DOS 用で、C-BIOS では動かない。どちらも起動時に System Controller でカートリッジを探し、`4000h` に `AB` を持つスロットを
`7FFFh` の読み戻しで見つけ、OPL2 の状態が `06h` かを見る。**MSX-DOS の起動ディスクと実機の BIOS はリポジトリに置かない**ので、
手元のものを使う。
**上流へ出す枝 `fix/y8960-v0.9.21` では、v0.9.21 までのサンプル曲は turboR 以外の機種で無音になる。** カードがミュートで始まり、サンプル曲がそれを解かないため。
v0.9.22 からのものは `7FE1h` で解くので鳴る（**確認済み**: v0.9.23 の `CANCAN.COM` を `HB-F1XDJ` で録った。`implementation-plan.md` §11 の (88)(90)）。

```sh
py doc/fork/y8960/tests/dsk-extract.py <MSX-DOS 1 の起動ディスク.dsk> <dir>      # MSXDOS.SYS と COMMAND.COM
cp <Y8960_Cartridge>/y8960_fm_sample/CANCAN.COM <dir>/
printf 'CANCAN\r\n' > <dir>/AUTOEXEC.BAT
powershell -File doc/fork/y8960/tests/run-dos.ps1 -Exe <ビルド出力>/blueMSX+.exe -Machine "MSX2+ - Sony HB-F1XDJ" -Rom <AB を持つ ROM> -DiskDir <dir> -Out <dir>/cancan -Seconds 100 -Shots 97
py doc/fork/y8960/tests/wav-envelope.py <dir>/cancan.wav
```

ROM は `4000h` に `AB` があれば中身は要らない（試したときは `AB` の 2 バイトだけで残りが 0 の 16KB）。
ドラムは ADPCM で全編に入るので、**ある区間の音源が鳴ったことは、ほかを消して録って確かめる。**
`-Root` の `bluemsx.ini`（1 行目は `[config]`）に `sound.mix.y8960.slot1-0.opl2.enable=no` のような行を足すと、
カード一式のそのブロックが黙る（名前は `ssg` `scc` `opll` `opl2` `opm`。ADPCM は `opl2` に入る）。
CANCAN は、OPL2 を消すと 54-63 秒目（OPL2 のソロ）だけが無音になり、OPL2 だけを残すとほかのソロの区間にドラムだけが残る
（**確認済み** 2026-11-04、`HB-F1XDJ`、60Hz。秒数は起動に 16 秒かかったときのもの）。

**本体の MSX-AUDIO に掛けるときは、バックエンドを設定で選ぶ。** 既定は emu8950 なので、
openMSX バックエンドを試すなら `/rootdir` の先の `bluemsx.ini` に
`sound.chip.y8950BackendActive=2` を書く。**書き方を誤ると黙って既定値で走る**
（`doc/fork/build/README.md` §5.3）。

```sh
cp -r "doc/fork/y8960/tests/MSX2+ - C-BIOS + MSX-AUDIO" "$DEST/"
blueMSX+.exe /machine "MSX2+ - C-BIOS + MSX-AUDIO" /rom1 <dir>/adpcmtest.rom /rootdir <dir>
```

**起動するとウィンドウが出る。** 画面の読み取り方と注意は
`doc/fork/build/README.md` §5.1。**画面は `PrintWindow` で撮る**
（画面から写すと、手前に来た別のウィンドウの中身が写る）。

**`y8960bas.rom` はリポジトリに置かない**（再配布に許諾が要る。
`doc/fork/README.md` の「持ち込んではいけないもの」）。

**15-18 はカートリッジを拡張されていない基本スロットに置いたときだけ使える。**
カートリッジの init はページ1 だけが自分のスロットに切り替わった状態で走るので、
他のページは A8h を直接書いてカートリッジに向ける。拡張スロットでは `ENASLT` が要る。

**非回帰テストの注意**: 修正後に通ることは、修正前に落ちることを示すまで
証拠にならない。規則は `doc/fork/ai/README.md` の「判別力は、壊した版に掛けて示す」。

### 音源どうしの音量比を測る

5 ブロックの比（`romMapperY8960Mixer.c` の `blockLevel[]`）は、実機で測った比に合わせてある。ハードウェアの版が上がって
音量が変わったら測り直す。音列と解析の道具は openMSX_Y8960 の `doc/fork/y8960/level/` にあり、実機（MGA）・openMSX・blueMSX+ が
同じ音列を流す。解析は Python 3 と numpy が要る。

```sh
L=<openMSX_Y8960>/doc/fork/y8960/level
py doc/fork/y8960/level/make-tones-rom.py $L/tones.txt <dir>/tones.rom
powershell -File doc/fork/y8960/tests/run-sndtest.ps1 -Exe <ビルド出力>/blueMSX+.exe -Rom <dir>/tones.rom -Wav <dir>/tones-bluemsx.wav -Seconds 48
py $L/tone-levels.py --ref opm-center --names blueMSX,x <dir>/tones-bluemsx.wav
```

`--ref opm-center` の「区間どうしの差」が、各ブロックの OPM との差になる。目標は実機の録音（openMSX_Y8960 の `tones-mga.ps1`）か、
実機に合わせた後の openMSX の録音の同じ値。`blockLevel[]` の各値に「目標 − こちら」の dB を倍率にして掛ける（OPM は動かさない）。
ほかの音列（`rhythm.txt`、`opll-rhythm.txt`、`pan9.txt`、`adpcm-tones.py` が書き出す ADPCM の音列）も同じ形で組んで流し、
`tone-levels.py` の `--seq` に渡す（`pan9.txt` の判定は `pan9-levels.py`）。`only <対象>` の行は `--target`（既定は `Y8960`）が
一致するものだけを組む。ROM はバンク 0 の再生器と、バンク 1 からの書き込みの表でできていて、表は 15 バンク（120KB）まで入る。
同じ I/O ポートへの連続した書き込みは 1 つにまとめるので、ADPCM の音列（約 2.5 万回）は 4 バンクになる。待ちは空回しで作るので、
録音の長さは音列の `wait` の合計に起動の数秒を足す。

## 取り込み元

Y8960 の実装方針は madscient/openMSX_Y8960 から引いている。
一次仕様である hra1129/Y8960_Cartridge からは**何も取り込んでいない**。
`hardware-notes.md` は RTL と仕様書を読解した結果の記述であって、複製ではない。
理由は `doc/fork/README.md` の「ライセンスと帰属」。

OPLLEX の音色データは "Copyright free OPLL(x) ROM patches"（CC BY-SA）。
帰属表示は `blueMSX/ReleaseFiles/Machines/Shared Roms/LICENSE-y8960_opll_voices.txt` と `user-guide.md` にある。
