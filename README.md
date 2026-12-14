# ReviBeep Talk

昔のPCのビープ音で喋らせるソフトのように、1ビットPWMのビープ音で
日本語の音節を歌う音源プラグインです。フォルマント合成の声を
ビープ段（PWM＋小型スピーカーの帯域制限）に通して鳴らします。

- MIDIの低いキーで子音・母音を選び（ラッチ式）、ノート48以上の
  キーで音程を入力すると、その音節を歌います
- 子音15種（なし／k g s z t d n h b p m y r w）＋母音5種
  （a i u e o）＋ん／っ／息＋拗音修飾（きゃ・みゃ等）。
  し・ち・つ・ふ・じは自動で切り替わります
- 子音ありのノートは再発音、子音「なし」でノートを重ねると
  レガート（音程だけ滑る）。鳴動中の母音変更はモーフします
- Beep Amountでクリーンな声からフルビープまでブレンド。
  PWM RateとSpeakerでビープの粗さとスピーカー感を調整
- Formant／Breath／Consonant Level・Time／Vibrato／Glide
- Masterはプリセット／A・B比較の対象外（切り替えても音量は
  戻りません）。楽器なのでONチェックボックスはありません
- 工場プリセットはMasterを除く全パラメータを設定します。
  起動時のデフォルトは001: Clean Formantで、プリセット名には
  番号が付きます（ユーザープリセットは013から）
- プログラムチェンジ対応（0〜11＝工場プリセット001〜012、
  12以降＝ユーザープリセット表示順）。ピッチベンド±2半音、
  CC1＝ビブラート加算、CC11＝エクスプレッション、
  CC74＝Formant
- 12 factory presets, user preset save/delete
  ("User: <name>"), A/B comparison with A->B copy (persisted in the
  DAW project)

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.1.0 Mac build succeeded on GitHub Actions
(2026-12-14, Run #5, artifact ReviBeepTalk-macOS 12.5 MB with
VST3 + AU; vtool minos Intel 10.13 / Apple Silicon 11.0 for
VST3, AU and Standalone). DAW launch of v1.0.0 was confirmed
2026-12-14; v1.1.0 DAW check pending. See SPEC.md and
PROGRESS.md.
Repository: keiso2026/revibeep-talk-plugin

## 使い方（MIDIマッピング）

ノート番号で決めています（オクターブ表記はDAWでずれるため）。

| ノート | 役割 |
|---|---|
| 48以上 | 音程。押した瞬間に選択中の音節を発音 |
| 36〜47 | 子音2：36=y、37=r、38=w、39=拗音修飾、40=ん、41=っ、42=息 |
| 24〜35 | 子音1：白鍵が五十音の行（24=なし、26=k、28=s、29=t、31=n、33=h、35=m）、黒鍵が濁音側（25=g、27=z、30=d、32=b、34=p） |
| 12〜23 | 母音：12=a、14=i、16=u、17=e、19=o（白鍵） |

- 選択キーはラッチ式です。音程ノートの少し前に短く置いてください。
  例MIDIを4曲同梱しています（いずれも著作権切れの童謡・唱歌、
  曲はファイル上5小節目から、メロディと選択キーを別トラック・
  同一チャンネルに分け、選択キーを各音の直前の隙間に置いています）：
  - `revibeep-talk_example_furusato_80bpm_start-at-bar5.mid`
    （ふるさと1番、Cメジャー、3/4）
  - `revibeep-talk_example_nanatsunoko_100bpm_start-at-bar5.mid`
    （七つの子 全曲、Cメジャー）
  - `revibeep-talk_example_sakura-sakura_90bpm_start-at-bar5.mid`
    （さくらさくら、Aマイナー、元の歌詞「弥生の空は」）
  - `revibeep-talk_example_katatsumuri_100bpm_start-at-bar5.mid`
    （かたつむり1番＋つのだせ、Cメジャー）
- GUIのボタンでも同じ選択ができます。選択中の音節はローマ字で
  表示されます（例：ka、shi、kya、n、(tsu)、(a)=息）

## 手順

### 1. Actions でビルドを実行する

- ファイルをアップロード（main ブランチへの push）すると自動でビルドが始まります
- 手動実行は、リポジトリの **Actions** タブ →「Build macOS plugin」→「Run workflow」

### 2. 成果物をダウンロードする

1. Actions タブで完了した実行（run）を開きます
2. ページ下部の **Artifacts** から `ReviBeepTalk-macOS` をダウンロードします（要GitHubログイン）
3. zip を展開すると、中に次の2つが入っています
   - `ReviBeep Talk.vst3`
   - `ReviBeep Talk.component`

### 3. Mac にインストールする

| ファイル | コピー先 |
|---|---|
| `ReviBeep Talk.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `ReviBeep Talk.component` | `~/Library/Audio/Plug-Ins/Components/` |

すでに古い版が入っている場合は、先に古い版を削除してからコピーしてください。

### 4. 隔離属性を外す（未署名ビルドのため必要）

そのままコピー＆ペーストで使えます。

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ReviBeep Talk.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"ReviBeep Talk.component"
```


#### 毎回コマンドを入力しなくて済む方法（Automator のフォルダアクション）

一度設定しておくと、プラグインをコピー先フォルダへ入れた時点で隔離属性が自動で外れるので、上のコマンドを毎回入力しなくて済みます。

1. Automator を起動し、新規書類で「フォルダアクション」を選びます
2. 画面上部で、対象フォルダに `~/Library/Audio/Plug-Ins/VST3` を指定します
3. 左側のライブラリから「シェルスクリプトを実行」を右側へドラッグします
4. シェルは `/bin/bash`、**入力の引き渡し方法は「引数として」に変更**します（「stdinへ」のままだとファイル名が渡らず、動きません）
5. スクリプト欄に次を貼り付けます

```sh
for f in "$@"
do
    case "$f" in
        *.vst3|*.component)
            xattr -dr com.apple.quarantine "$f"
            ;;
    esac
done
```

6. 名前を付けて保存します（例：`VST3検疫解除`）
7. AU（`.component`）も使う場合は、対象フォルダを `~/Library/Audio/Plug-Ins/Components` にした同じフォルダアクションをもう1つ作ります

注意：このフォルダへ入れた `.vst3` / `.component` は、出所を問わず自動で隔離属性が外れます。自分でビルドしたものや、信頼できる入手先のものだけを入れてください。DAW で認識されないときは、上のコマンドを手動で実行してください。

### 5. DAW で確認する

1. Studio One などの DAW を起動します（起動時にスキャンされます）。すでに起動していた場合はプラグインの再スキャンを実行してください
2. インストゥルメント一覧に **ReviBeep Talk**（keiso 製）が表示されれば成功です
3. 例MIDI（ふるさと／七つの子／さくらさくら／かたつむり）を
   読み込み、メロディと選択キーの2トラックを
   ReviBeep Talkへ送って歌えるか確認します
4. 確認観点：子音・母音の聞き分け（特にk/t/p、s/h）、
   レガートと再発音の切り替わり、Beep Amountを上げたときの
   聞き取りやすさ、無音時にキャリア音が漏れないこと

## Changelog

### v1.1.0

- Factory presets now set all ten voice parameters (Master
  excluded); previously only the parameters listed per preset
  changed, which left e.g. Consonant Level untouched.
- 001: Clean Formant is first in the preset menu and the
  power-on default. Preset names are numbered to match program
  change + 1 (user presets continue from 013).
- Note: projects saved with v1.0.0 keep their parameter values,
  but the displayed preset name may differ because the factory
  preset order changed.

### v1.0.0

- First release. Formant voice + 1-bit PWM beeper stage,
  Japanese syllable selection by MIDI selector notes,
  12 factory presets, user presets, A/B comparison.

## Licence

AGPLv3. See LICENSE.
