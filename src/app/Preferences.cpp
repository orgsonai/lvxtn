#include "Preferences.h"

#include "Enhancer.h"
#include "Languages.h"
#include "Midi.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

struct Option {
    QVariant value;
    QString label;
};

struct Item {
    const char *key;
    QString section; // 空なら、設定の画面には出さない（動かした所を覚えるだけ）
    QString label;
    QString help;
    QVariant initial;
    QList<Option> options;
    QString units = {}; // 数を打ち込むもの。使える単位（s = 秒、%、x = 倍）で、最初の字は単位が無い時のもの
};

// 揃える大きさ。小さい方から 1 dB ずつ
QList<Option> levels()
{
    QList<Option> list;
    for (int level = -28; level <= -4; ++level)
        list << Option{level, QStringLiteral("%1 dB").arg(level)};
    return list;
}

// 見つかった MIDI の音色。先頭は「おまかせ」
QList<Option> soundFonts()
{
    QList<Option> list{{QStringLiteral("auto"), Preferences::tr("おまかせ")}};
    for (const QString &file : Midi::fontFiles())
        list << Option{file, QFileInfo(file).fileName()};
    return list;
}

QList<Option> languages()
{
    QList<Option> list{{QStringLiteral("system"), Preferences::tr("OS に合わせる")}};
    for (const Languages::Language &language : Languages::all())
        list << Option{language.code, language.name};
    return list;
}

const QList<Item> &table()
{
    static const QList<Item> items{
        {"look.language", Preferences::tr("見た目"), Preferences::tr("言語"), Preferences::tr("次にアプリを開いた時から変わります。"), QStringLiteral("system"),
         languages()},
        {"look.theme", Preferences::tr("見た目"), Preferences::tr("テーマ"), "", QStringLiteral("dark"),
         {{QStringLiteral("dark"), Preferences::tr("ダーク")}, {QStringLiteral("light"), Preferences::tr("ライト")},
          {QStringLiteral("system"), Preferences::tr("OS に合わせる")}}},
        {"look.place", Preferences::tr("見た目"), Preferences::tr("一覧の置き方"), Preferences::tr("重ねると、画像と動画が窓いっぱいになります。マウスを止めると一覧と帯が消えます。"),
         QStringLiteral("beside"),
         {{QStringLiteral("beside"), Preferences::tr("横に置く")}, {QStringLiteral("over"), Preferences::tr("上に重ねる")}}},
        {"list.place", Preferences::tr("見た目"), Preferences::tr("一覧の場所"), Preferences::tr("一覧の見出しをマウスで引いても動かせます。端まで引くと、そこに付きます。"), QStringLiteral("left"),
         {{QStringLiteral("left"), Preferences::tr("左")}, {QStringLiteral("right"), Preferences::tr("右")}, {QStringLiteral("float"), Preferences::tr("浮かせる")}}},
        {"panel.place", Preferences::tr("見た目"), Preferences::tr("色・字幕・音・編集の欄の場所"), Preferences::tr("こちらも、見出しを引いて動かせます。"), QStringLiteral("right"),
         {{QStringLiteral("left"), Preferences::tr("左")}, {QStringLiteral("right"), Preferences::tr("右")}, {QStringLiteral("float"), Preferences::tr("浮かせる")}}},
        {"list.pictures", Preferences::tr("見た目"), Preferences::tr("一覧を絵だけにする"), Preferences::tr("フォルダの一覧で、画像と動画の名前を出さずに絵を大きく並べます。指すと名前が出ます。"), false, {}},
        {"list.sort", Preferences::tr("見た目"), Preferences::tr("一覧の並び順"), Preferences::tr("フォルダは、いつも先に並びます。前後のファイルへ移る時も、この順です。"), QStringLiteral("name"),
         {{QStringLiteral("name"), Preferences::tr("名前順")}, {QStringLiteral("nameDown"), Preferences::tr("名前の逆順")},
          {QStringLiteral("new"), Preferences::tr("新しい順")}, {QStringLiteral("old"), Preferences::tr("古い順")},
          {QStringLiteral("big"), Preferences::tr("大きい順")}, {QStringLiteral("small"), Preferences::tr("小さい順")},
          {QStringLiteral("kind"), Preferences::tr("種類ごと")}}},
        {"list.cut", Preferences::tr("見た目"), Preferences::tr("長い名前の省き方"), Preferences::tr("一覧・タブ・下の帯に入りきらない名前の、どこを「…」にするか。"), QStringLiteral("end"),
         {{QStringLiteral("end"), Preferences::tr("後ろを省く")}, {QStringLiteral("middle"), Preferences::tr("真ん中を省く")}}},
        {"look.scale", Preferences::tr("見た目"), Preferences::tr("文字と間隔"), "", 1.0,
         {{0.9, Preferences::tr("小さい")}, {1.0, Preferences::tr("ふつう")}, {1.15, Preferences::tr("大きい")}, {1.3, Preferences::tr("とても大きい")}}},
        {"look.seekBar", Preferences::tr("見た目"), Preferences::tr("全画面でのシークバーの場所"), Preferences::tr("一番下にすると、下の端へマウスを持って行ってボタンが出ても、シークバーが動きません。一覧を重ねている時にも効きます。"), QStringLiteral("top"),
         {{QStringLiteral("top"), Preferences::tr("ボタンの上")}, {QStringLiteral("bottom"), Preferences::tr("画面の一番下")}}},
        {"look.hideAfter", Preferences::tr("見た目"), Preferences::tr("一覧と帯が消えるまで"), Preferences::tr("一覧を重ねている時に効きます。全画面では、マウスの矢印が消えるまでの長さです。"), 2,
         {{1, Preferences::tr("1 秒")}, {2, Preferences::tr("2 秒")}, {4, Preferences::tr("4 秒")}, {8, Preferences::tr("8 秒")}}},
        {"color.next", Preferences::tr("見た目"), Preferences::tr("次のファイルの色"), Preferences::tr("色の調整を、ファイルが替わった時にどうするか。"), QStringLiteral("reset"),
         {{QStringLiteral("reset"), Preferences::tr("元に戻す")}, {QStringLiteral("keep"), Preferences::tr("同じ色を続ける")},
          {QStringLiteral("file"), Preferences::tr("ファイルごとに覚える")}}},

        {"image.enhance", Preferences::tr("画像"), Preferences::tr("小さい画像を大きく見る時に、輪郭を整える"), Preferences::tr("GPU で計算します。元の画像は変えません。"), true, {}},
        {"image.ai", Preferences::tr("画像"), Preferences::tr("小さい画像を、AI で細かく描き直す"),
         Preferences::tr("画面に出す大きさより小さい画像に効きます。できるまでは元の画像が出ます。文字や顔が、元と変わることがあります。"), false, {}},
        {"image.aiKind", Preferences::tr("画像"), Preferences::tr("AI で描き直す画像の種類"), "", QStringLiteral("photo"),
         {{QStringLiteral("photo"), Preferences::tr("写真")}, {QStringLiteral("drawing"), Preferences::tr("イラスト")}}},
        {"image.aiClean", Preferences::tr("画像"), Preferences::tr("AI で圧縮のざらつきを取る強さ"), Preferences::tr("強くすると、砂や葉のような細かい模様も一緒に消えます。"), QStringLiteral("normal"),
         {{QStringLiteral("keep"), Preferences::tr("残す")}, {QStringLiteral("normal"), Preferences::tr("ふつう")}, {QStringLiteral("strong"), Preferences::tr("強く")}}},
        {"image.aiKeep", Preferences::tr("画像"), Preferences::tr("AI で描き直した画像を、ディスクにも残す"), Preferences::tr("次に開いた時に、すぐ出ます。最大 2 GB で、長く見ていないものから消えます。切ると全部消します。"), false, {}},
        {"ai.battery", Preferences::tr("画像"), Preferences::tr("電池で動いている時は、AI を休む"), Preferences::tr("動画の AI にも効きます。"), true, {}},
        {"image.ahead", Preferences::tr("画像"), Preferences::tr("先に読んでおく枚数"), Preferences::tr("めくった時に、待たずに出ます。"), 5,
         {{0, Preferences::tr("先に読まない")}, {2, Preferences::tr("2 枚")}, {5, Preferences::tr("5 枚")}, {10, Preferences::tr("10 枚")}, {20, Preferences::tr("20 枚")}}},
        {"image.memory", Preferences::tr("画像"), Preferences::tr("先に読んでおくのに使うメモリ"), "", 0,
         {{0, Preferences::tr("おまかせ（空きの 4 分の 1）")}, {512, "512 MB"}, {1024, "1 GB"}, {2048, "2 GB"}, {4096, "4 GB"}, {8192, "8 GB"}}},
        {"image.aheadBy", Preferences::tr("画像"), Preferences::tr("先に読んでおく量の決め方"), "", QStringLiteral("both"),
         {{QStringLiteral("both"), Preferences::tr("枚数とメモリの、先に届いた方")}, {QStringLiteral("range"), Preferences::tr("枚数だけ")}, {QStringLiteral("memory"), Preferences::tr("メモリだけ")}}},
        {"image.spread", Preferences::tr("画像"), Preferences::tr("2 枚を並べて見る"), Preferences::tr("縦長の画像が続く時だけ並べます。横長の画像は 1 枚で出します。"), QStringLiteral("single"),
         {{QStringLiteral("single"), Preferences::tr("1 枚ずつ")}, {QStringLiteral("spread"), Preferences::tr("2 枚並べる")}, {QStringLiteral("cover"), Preferences::tr("2 枚並べる（1 枚目は表紙）")}}},
        {"image.pageWay", Preferences::tr("画像"), Preferences::tr("めくる向き"), Preferences::tr("「左へ」では、左の矢印キーが次になり、並べた 2 枚は右から読む順になります。"), QStringLiteral("right"),
         {{QStringLiteral("right"), Preferences::tr("右へ")}, {QStringLiteral("left"), Preferences::tr("左へ")}}},
        {"image.nextView", Preferences::tr("画像"), Preferences::tr("次の画像の拡大と向き"), Preferences::tr("同じタブで次の画像へめくった時に、拡大・位置・回転・反転をどうするか。"), QStringLiteral("reset"),
         {{QStringLiteral("reset"), Preferences::tr("元に戻す")}, {QStringLiteral("keep"), Preferences::tr("続ける")}}},
        {"slideshow.seconds", Preferences::tr("画像"), Preferences::tr("スライドショーの間隔"), "", 5,
         {{2, Preferences::tr("2 秒")}, {3, Preferences::tr("3 秒")}, {5, Preferences::tr("5 秒")}, {10, Preferences::tr("10 秒")}, {20, Preferences::tr("20 秒")}, {60, Preferences::tr("1 分")}}},
        {"slideshow.order", Preferences::tr("画像"), Preferences::tr("スライドショーの順番"), "", QStringLiteral("name"),
         {{QStringLiteral("name"), Preferences::tr("一覧の順")}, {QStringLiteral("shuffle"), Preferences::tr("ランダム")}}},
        {"slideshow.repeat", Preferences::tr("画像"), Preferences::tr("最後まで来たら、最初から繰り返す"), "", true, {}},

        {"net.ahead", Preferences::tr("ネットワーク"), Preferences::tr("先に読んで確保しておく量"), Preferences::tr("NAS やネット上のファイルで、今の位置から、全体のどれだけ先までを確保するか。"), 10,
         {{2, "2%"}, {5, "5%"}, {10, "10%"}, {20, "20%"}, {50, "50%"}, {100, Preferences::tr("終わりまで全部")}}},
        {"net.memory", Preferences::tr("ネットワーク"), Preferences::tr("それに使うメモリの上限"), Preferences::tr("割合の分が入りきらない時は、ここまでで止めます。「おまかせ」は、空いている分の 4 分の 1（最大 4 GB）です。"), 0,
         {{0, Preferences::tr("おまかせ")}, {512, "512 MB"}, {1024, "1 GB"}, {2048, "2 GB"}, {4096, "4 GB"}, {8192, "8 GB"}}},
        {"net.pictures", Preferences::tr("ネットワーク"), Preferences::tr("ネットワーク上の動画でも、一覧に小さな絵を出す"), Preferences::tr("1 つずつ作り、再生が読み込み待ちの間は休みます。一度作った絵は、次からすぐ出ます。"), true, {}},
        {"net.peek", Preferences::tr("ネットワーク"), Preferences::tr("ネットワーク上の動画でも、再生位置の線で指した所の絵を出す"), Preferences::tr("指すたびに動画を読むので、再生に使える通信が減ります。"), false, {}},

        {"video.afterEnd", Preferences::tr("動画"), Preferences::tr("動画が終わったら"), "", QStringLiteral("stop"),
         {{QStringLiteral("stop"), Preferences::tr("止まる")}, {QStringLiteral("next"), Preferences::tr("同じフォルダの次の動画へ")}}},
        {"play.repeat", Preferences::tr("動画"), Preferences::tr("リピート"), Preferences::tr("全体は、一覧で開いている側（フォルダかプレイリスト）の全部です。"), QStringLiteral("off"),
         {{QStringLiteral("off"), Preferences::tr("切")}, {QStringLiteral("all"), Preferences::tr("全体")}, {QStringLiteral("one"), Preferences::tr("この 1 つ")}}},
        {"video.resume", Preferences::tr("動画"), Preferences::tr("前に止めた所から始める"), Preferences::tr("どこまで見たかを、この PC の中に覚えます。切ると、覚えた分も消します。"), true, {}},
        {"video.keepInBackground", Preferences::tr("動画"), Preferences::tr("見ていないタブの動画も続ける"), Preferences::tr("切なら、タブを離れると止まり、戻ると続きから再生します。"),
         true, {}},
        {"video.nextView", Preferences::tr("動画"), Preferences::tr("次の動画の拡大と向き"), Preferences::tr("同じタブで次の動画を開いた時に、拡大・位置・回転・反転をどうするか。"), QStringLiteral("reset"),
         {{QStringLiteral("reset"), Preferences::tr("元に戻す")}, {QStringLiteral("keep"), Preferences::tr("続ける")}}},
        {"video.nextAspect", Preferences::tr("動画"), Preferences::tr("次の動画の縦横比"), "", QStringLiteral("reset"),
         {{QStringLiteral("reset"), Preferences::tr("元に戻す")}, {QStringLiteral("keep"), Preferences::tr("続ける")}}},
        {"video.speedStep", Preferences::tr("動画"), Preferences::tr("速さを変える時の 1 回の量"), Preferences::tr("「速くする」「遅くする」を 1 回押すごとに変わる倍率です。0.01 から 1 まで。等倍（1 倍）は必ず通ります。"), QStringLiteral("0.1x"), {}, "x"},
        {"video.nextSpeed", Preferences::tr("動画"), Preferences::tr("次の動画の速さ"), "", QStringLiteral("reset"),
         {{QStringLiteral("reset"), Preferences::tr("元に戻す")}, {QStringLiteral("keep"), Preferences::tr("続ける")}}},
        {"video.step", Preferences::tr("動画"), Preferences::tr("スキップ 1 の量"), Preferences::tr("最初の割り当ては Shift + ホイールと ← → です。秒は 1:30 の形でも入れられます。% は動画全体に対する割合です。"), QStringLiteral("5s"), {}, "s%"},
        {"video.jump", Preferences::tr("動画"), Preferences::tr("スキップ 2 の量"), Preferences::tr("最初の割り当てはホイールです。"), QStringLiteral("1%"), {}, "%s"},
        {"video.fine", Preferences::tr("動画"), Preferences::tr("スキップ 3 の量"), Preferences::tr("最初の割り当ては Alt + ホイールです。"), QStringLiteral("0.1%"), {}, "%s"},
        {"video.peek", Preferences::tr("動画"), Preferences::tr("再生位置の線で指した所の絵を出す"), Preferences::tr("指すたびに、動画の中のその場所を読みます。"), true, {}},
        {"video.keepPitch", Preferences::tr("動画"), Preferences::tr("速さを変えても、声の高さを変えない"), Preferences::tr("切なら、テープの早回しのように高さも変わります。"), true, {}},
        {"video.hardware", Preferences::tr("動画"), Preferences::tr("GPU で再生する"), Preferences::tr("軽くなります。絵が乱れる時は切ってください。"), true, {}},
        {"video.enhance", Preferences::tr("動画"), Preferences::tr("小さい動画を大きく見る時に、輪郭を整える"), Preferences::tr("GPU の仕事が増えます。動きが引っかかる時は切ってください。"), false, {}},
        {"video.ai", Preferences::tr("動画"), Preferences::tr("小さい動画を、AI で細かく描き直す"),
         Preferences::tr("画面に出す大きさより小さい動画に効きます。GPU が間に合わない時は、自動で軽い方へ替えます。"), false, {}},
        {"video.aiKind", Preferences::tr("動画"), Preferences::tr("AI で描き直す動画の種類"), "", QStringLiteral("film"),
         {{QStringLiteral("film"), Preferences::tr("実写")}, {QStringLiteral("anime"), Preferences::tr("アニメ")}}},
        {"video.deband", Preferences::tr("動画"), Preferences::tr("縞模様を目立たなくする"), Preferences::tr("空や暗い場面に出る、色の段をならします。GPU の仕事が増えます。"), QStringLiteral("off"),
         {{QStringLiteral("off"), Preferences::tr("しない")}, {QStringLiteral("soft"), Preferences::tr("弱く")}, {QStringLiteral("strong"), Preferences::tr("強く")}}},
        {"video.toneMapping", Preferences::tr("動画"), Preferences::tr("HDR の動画の明るい所"),
         Preferences::tr("HDR の動画を、ふつうの画面の明るさに直す方法です。「明るさを保つ」では、明るすぎる所が白くつぶれます。"), QStringLiteral("auto"),
         {{QStringLiteral("auto"), Preferences::tr("おまかせ")}, {QStringLiteral("hable"), Preferences::tr("細部を残す")},
          {QStringLiteral("mobius"), Preferences::tr("色合いを保つ")}, {QStringLiteral("clip"), Preferences::tr("明るさを保つ")}}},
        {"section.search", Preferences::tr("動画"), Preferences::tr("区切りの無い動画は、自動で探す"),
         Preferences::tr("動画を開いた時に、裏で全体を調べます。1 分より短い動画は調べません。切でも、区切りの欄から探せます。"), false, {}},
        {"subtitle.scale", Preferences::tr("動画"), Preferences::tr("字幕の大きさ"), "", 1.0,
         {{0.7, Preferences::tr("小さい")}, {0.85, Preferences::tr("少し小さい")}, {1.0, Preferences::tr("ふつう")}, {1.2, Preferences::tr("大きい")}, {1.5, Preferences::tr("特大")}}},
        {"subtitle.position", Preferences::tr("動画"), Preferences::tr("字幕の位置"), "", 100,
         {{100, Preferences::tr("下")}, {92, Preferences::tr("少し上")}, {80, Preferences::tr("もっと上")}, {10, Preferences::tr("画面の上")}}},

        {"music.playNext", Preferences::tr("音楽"), Preferences::tr("曲が終わったら次の曲へ"), "", true, {}},
        {"music.crossfade", Preferences::tr("音楽"), Preferences::tr("曲と曲を重ねてつなぐ"), Preferences::tr("前の曲を小さくしながら、次の曲を大きくします。1 つのファイルを分けた曲（CUE シート）は、重ねずにそのままつなぎます。"), 0,
         {{0, Preferences::tr("重ねない")}, {2, Preferences::tr("2 秒")}, {4, Preferences::tr("4 秒")}, {6, Preferences::tr("6 秒")}, {8, Preferences::tr("8 秒")}, {12, Preferences::tr("12 秒")}}},
        {"music.shuffle", Preferences::tr("音楽"), Preferences::tr("シャッフル"), Preferences::tr("一覧で開いている側（フォルダかプレイリスト）を混ぜて、全部を 1 度ずつ再生します。"), false, {}},
        {"music.resumeAfterVideo", Preferences::tr("音楽"), Preferences::tr("動画が終わったら音楽に戻る"), Preferences::tr("動画のために止まった曲だけが、続きから鳴ります。"), true, {}},
        {"effect.on", Preferences::tr("音楽"), Preferences::tr("音楽のタブに、エフェクトを流す"), Preferences::tr("曲に合わせて動く映像です。切なら、ジャケットと歌詞を出します。"), true, {}},
        {"effect.random", Preferences::tr("音楽"), Preferences::tr("エフェクトをランダムに切り替える"), Preferences::tr("音楽のタブの「エフェクト」で入にしたものの中から選びます。"), true, {}},
        {"effect.seconds", Preferences::tr("音楽"), Preferences::tr("エフェクトが切り替わるまで"), "", 30,
         {{10, Preferences::tr("10 秒")}, {20, Preferences::tr("20 秒")}, {30, Preferences::tr("30 秒")}, {60, Preferences::tr("1 分")}, {120, Preferences::tr("2 分")}, {300, Preferences::tr("5 分")}}},
        {"lyrics.early", Preferences::tr("音楽"), Preferences::tr("歌詞を早めに出す"), Preferences::tr("すべての曲の歌詞が、この分だけ早く流れます。カラオケの色も一緒に早く進みます。"), 0.0,
         {{0.0, Preferences::tr("ぴったり")}, {0.1, Preferences::tr("0.1 秒")}, {0.2, Preferences::tr("0.2 秒")}, {0.3, Preferences::tr("0.3 秒")}, {0.4, Preferences::tr("0.4 秒")}, {0.5, Preferences::tr("0.5 秒")}, {0.7, Preferences::tr("0.7 秒")}, {1.0, Preferences::tr("1 秒")}, {1.5, Preferences::tr("1.5 秒")}, {2.0, Preferences::tr("2 秒")}, {3.0, Preferences::tr("3 秒")}}},
        {"volume.step", Preferences::tr("音楽"), Preferences::tr("音量を 1 回で動かす量"), "", QStringLiteral("5%"), {}, "%"},

        {"open.inside", Preferences::tr("タブ"), Preferences::tr("ファイルを開く時"), Preferences::tr("ほかのアプリから開いた時も、一覧で選んだ時も同じです。上書きする時、曲は音楽のタブに入ります。音楽のタブで動画や画像を開くと、音楽を止めないように、新しいタブで開きます。一覧では、Ctrl を押しながらのクリックでもう片方になります。"), QStringLiteral("current"),
         {{QStringLiteral("current"), Preferences::tr("今のタブに上書き")}, {QStringLiteral("tab"), Preferences::tr("新しいタブ")}}},
        {"tabs.ask", Preferences::tr("タブ"), Preferences::tr("× で閉じる前に確かめる"), Preferences::tr("動画や曲が、再生中か一時停止中の時だけ聞きます。タブの × と、窓の × に効きます。"), false, {}},
        {"tabs.restore", Preferences::tr("タブ"), Preferences::tr("タブを覚えておき、次に開いた時に戻す"), Preferences::tr("動画は止まった状態で戻ります。切ると、覚えた分も消します。"), false, {}},

        {"encode.parallel", Preferences::tr("変換"), Preferences::tr("同時に変換する曲数"), Preferences::tr("少なくすると、変換している間もほかの作業が重くなりません。"), 0,
         {{0, Preferences::tr("CPU に合わせる")}, {1, Preferences::tr("1 曲")}, {2, Preferences::tr("2 曲")}, {4, Preferences::tr("4 曲")}}},

        {"lyrics.besideList", "", "", "", true, {}},   // プレイリストの横
        {"lyrics.besideImage", "", "", "", false, {}}, // 画像の横
        {"lyrics.onEffect", "", "", "", true, {}},     // 音楽のタブ
        {"effect.off", "", "", "", QString(), {}}, // 外したエフェクト。「,」で区切る
        {"effect.now", "", "", "", QString(), {}}, // 今のエフェクト
        {"subtitle.font", "", "", "", QString(), {}}, // 空なら、おまかせ
        {"list.spot", "", "", "", QString(), {}},  // 浮かせた時の場所と大きさ
        {"panel.spot", "", "", "", QString(), {}},
        {"list.width", "", "", "", 280.0, {}},     // 横に付けた時の幅
        {"list.shown", "", "", "", true, {}},
        {"volume", "", "", "", 100.0, {}},
        {"look.screenProfile", "", "", "", QString(), {}}, // モニターの色のファイルの場所。この PC だけのものなので書き出さない
        {"sound.level", Preferences::tr("音楽"), Preferences::tr("ファイルごとの音量の差をなくす"), Preferences::tr("動画にも効きます。ファイルごとに大きさを測り、下の大きさに揃えて鳴らします。元のファイルは変えません。初めてのファイルは、測り終わるまでの少しの間だけ音量が変わります。"), false, {}},
        {"sound.levelAt", Preferences::tr("音楽"), Preferences::tr("揃える大きさ"), Preferences::tr("0 に近いほど大きくなります。「音」の欄では、聴きながら動かせます。"), -16, levels()},
        {"sound.exclusive", Preferences::tr("音楽"), Preferences::tr("ほかのアプリの音と混ぜずに出す"), Preferences::tr("音の出口を、このアプリだけで使います。その間、ほかのアプリの音は鳴りません。曲を重ねる設定は休みます。PulseAudio では効きません。"), false, {}},
        {"music.soundfont", Preferences::tr("音楽"), Preferences::tr("MIDI の音色"),
         Preferences::tr("MIDI を鳴らす時の楽器の音（SoundFont）です。~/.local/share/soundfonts に置いた .sf2・.sf3 も選べます。選べるものは、アプリを開いた時に探します。"),
         QStringLiteral("auto"), soundFonts()},
        {"sound.device", "", "", "", QStringLiteral("auto"), {}}, // 音の出口。名前は libmpv のもの。この PC だけのものなので書き出さない
        {"eq.on", "", "", "", false, {}},
        {"eq.gains", "", "", "", QString(), {}}, // 帯ごとの量。中身は Equalizer が読む
    };
    return items;
}

const Item *find(const QString &key)
{
    for (const Item &item : table()) {
        if (key == QLatin1String(item.key))
            return &item;
    }
    return nullptr;
}

// 打ち込まれた量を「5s」「0.1%」の形にそろえる。使えなければ空
QVariant amount(const QString &typed, const QString &units)
{
    static const QRegularExpression plain(QStringLiteral("^(\\d*\\.?\\d+)(%|s|秒|x|×|倍)?$"));
    static const QRegularExpression clock(QStringLiteral("^(?:(\\d+):)?(\\d+):(\\d+(?:\\.\\d+)?)$"));
    static const QRegularExpression minutes(QStringLiteral("^(\\d*\\.?\\d+)分(?:(\\d*\\.?\\d+)秒?)?$"));
    // 全角の数字や ％ も、半角にして読む
    const QString text = typed.normalized(QString::NormalizationForm_KC).toLower().remove(QLatin1Char(' '));
    double number = 0;
    QChar unit = QLatin1Char('s');
    if (const auto m = plain.match(text); m.hasMatch()) {
        number = m.captured(1).toDouble();
        const QString given = m.captured(2);
        unit = given.isEmpty()                                                  ? units.front()
            : given == QLatin1String("%")                                       ? QLatin1Char('%')
            : given == QLatin1String("s") || given == QStringLiteral("秒") ? QLatin1Char('s')
                                                                                : QLatin1Char('x');
    } else if (const auto c = clock.match(text); c.hasMatch()) {
        number = c.captured(1).toDouble() * 3600 + c.captured(2).toDouble() * 60 + c.captured(3).toDouble();
    } else if (const auto n = minutes.match(text); n.hasMatch()) {
        number = n.captured(1).toDouble() * 60 + n.captured(2).toDouble();
    }
    number = std::round(number * 100) / 100;
    const double most = unit == QLatin1Char('%') ? 100 : unit == QLatin1Char('x') ? 1 : 86400;
    if (!units.contains(unit) || number < 0.01 || number > most)
        return {};
    return QString::number(number, 'g', 10) + unit;
}

// 設定ファイルや JSON からは、文字や小数で返ってくることがある。型をそろえ、使えなければ空を返す
QVariant accept(const Item &item, QVariant value)
{
    if (!value.isValid() || !value.convert(item.initial.metaType()))
        return {};
    if (!item.units.isEmpty())
        return amount(value.toString(), item.units);
    if (item.options.isEmpty())
        return value;
    const bool known = std::any_of(item.options.cbegin(), item.options.cend(),
                                   [&](const Option &option) { return option.value == value; });
    return known ? value : QVariant();
}

} // namespace

Preferences::Preferences(QObject *parent)
    : QObject(parent)
{
    const QSettings saved;
    for (const Item &item : table()) {
        const QString key = QString::fromLatin1(item.key);
        const QVariant value = accept(item, saved.value(key));
        m_values.insert(key, value.isValid() ? value : item.initial);
    }
    // 前の版では、動画が終わった後の選び方の 1 つだった
    if (!saved.contains(QStringLiteral("play.repeat")) && saved.value(QStringLiteral("video.afterEnd")).toString() == QLatin1String("repeat"))
        m_values.insert(QStringLiteral("play.repeat"), QStringLiteral("one"));
    // その次の版では、入か切だけだった
    if (saved.value(QStringLiteral("play.repeat")).toString() == QLatin1String("true"))
        m_values.insert(QStringLiteral("play.repeat"), QStringLiteral("all"));
    // 前の版では、続けるかどうかだけだった
    if (!saved.contains(QStringLiteral("color.next")) && saved.value(QStringLiteral("color.keep")).toBool())
        m_values.insert(QStringLiteral("color.next"), QStringLiteral("keep"));
}

QVariantList Preferences::items() const
{
    QVariantList list;
    const bool ai = Enhancer::shared().installed(); // 入っていなければ、選んでも何も起きない
    for (const Item &item : table()) {
        if (item.section.isEmpty() || (!ai && QLatin1String(item.key).startsWith(QLatin1String("image.ai"))))
            continue;
        QVariantList options;
        for (const Option &option : item.options) {
            options << QVariantMap{{QStringLiteral("value"), option.value},
                                   {QStringLiteral("label"), option.label}};
        }
        list << QVariantMap{{QStringLiteral("key"), QString::fromLatin1(item.key)},
                            {QStringLiteral("section"), item.section},
                            {QStringLiteral("label"), item.label},
                            {QStringLiteral("help"), item.help},
                            {QStringLiteral("options"), options},
                            {QStringLiteral("units"), item.units}};
    }
    return list;
}

bool Preferences::set(const QString &key, const QVariant &wanted)
{
    const Item *item = find(key);
    const QVariant value = item ? accept(*item, wanted) : QVariant();
    if (!value.isValid()) {
        qWarning("受け付けない設定: %s", qPrintable(key));
        return false;
    }
    if (m_values.value(key) == value)
        return true;
    m_values.insert(key, value);
    QSettings().setValue(key, value);
    emit valuesChanged();
    emit changed(key);
    return true;
}

bool Preferences::isDefault(const QString &key) const
{
    const Item *item = find(key);
    return item && m_values.value(key) == item->initial;
}

void Preferences::reset(const QString &key)
{
    if (const Item *item = find(key))
        set(key, item->initial);
}

void Preferences::resetAll()
{
    for (const Item &item : table()) {
        if (!item.section.isEmpty())
            set(QString::fromLatin1(item.key), item.initial);
    }
}

QVariantMap Preferences::bindings() const
{
    const QSettings saved;
    QVariantMap map = saved.value(QStringLiteral("bindings")).toMap();
    if (saved.contains(QStringLiteral("bindingsVersion")))
        return map;
    // 前の版で保存した、画像の拡大・縮小とスキップ 1 は、新しい最初の値にする。1 度だけなので、この後で外せばそのまま残る
    const QList<std::pair<QString, QStringList>> old{
        {QStringLiteral("image.zoomIn"), {QStringLiteral("+"), QStringLiteral("Ctrl+WheelUp")}},
        {QStringLiteral("image.zoomOut"), {QStringLiteral("-"), QStringLiteral("Ctrl+WheelDown")}},
        {QStringLiteral("video.back"), {QStringLiteral("Shift+WheelDown")}},
        {QStringLiteral("video.forward"), {QStringLiteral("Shift+WheelUp")}}};
    for (const auto &[id, before] : old) {
        QStringList inputs = map.value(id).toStringList();
        inputs.sort();
        if (inputs == before)
            map.remove(id);
    }
    return map;
}

void Preferences::setBindings(const QVariantMap &bindings)
{
    QSettings settings;
    settings.setValue(QStringLiteral("bindings"), bindings);
    settings.setValue(QStringLiteral("bindingsVersion"), 2);
}

QString Preferences::exportTo(const QUrl &url) const
{
    QVariantMap values;
    for (const Item &item : table()) {
        const QString key = QString::fromLatin1(item.key);
        if (!item.section.isEmpty())
            values.insert(key, m_values.value(key));
    }
    const QVariantMap all{{QStringLiteral("app"), QStringLiteral("lvxtn")},
                          {QStringLiteral("settings"), values},
                          {QStringLiteral("bindings"), bindings()}};
    QSaveFile out(url.toLocalFile());
    if (!out.open(QIODevice::WriteOnly)
        || out.write(QJsonDocument(QJsonObject::fromVariantMap(all)).toJson()) < 0 || !out.commit())
        return tr("書き出せませんでした: %1").arg(out.fileName());
    return {};
}

QString Preferences::importFrom(const QUrl &url)
{
    QFile in(url.toLocalFile());
    if (!in.open(QIODevice::ReadOnly))
        return tr("読めませんでした: %1").arg(in.fileName());
    const QVariantMap all = QJsonDocument::fromJson(in.readAll()).object().toVariantMap();
    if (all.value(QStringLiteral("app")).toString() != QLatin1String("lvxtn"))
        return tr("lvxtn の設定ファイルではありません: %1").arg(in.fileName());
    const QVariantMap values = all.value(QStringLiteral("settings")).toMap();
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        set(it.key(), it.value()); // 新しい版で増えた項目は、読み飛ばす
    setBindings(all.value(QStringLiteral("bindings")).toMap());
    emit bindingsImported();
    return {};
}
