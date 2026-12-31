# Pythonの対応範囲

[トップ](../README.md) · [API](api.md) · [実習](lessons.md)

UnoPythonはPython 3に似た教育用サブセットです。PCのPythonやMicroPythonにある機能をすべて実装しているわけではありません。

## 書けるもの

| 分類 | 対応内容 |
|---|---|
| 基本 | int（符号付き32bit）、float、bool、None、str、bytes |
| 計算 | `+ - * / // % **`、比較、`and or not`、短絡評価、`in / not in` |
| 制御 | 変数、代入、`+= -= *= /= %=`、if/elif/else、while、for、break/continue/pass |
| 反復 | for ... in range(...)、list、dict（キー）、str、bytes、固定アドレス等 |
| 関数 | トップレベルdef、位置引数最大4個、return、ローカル変数 |
| コレクション | list、dict、添字参照・代入、入れ子、1つのfor節と任意のif節による内包表記 |
| スライス | list/str/bytesの読み取り、負の添字・step |
| クラス | トップレベルclass、`__init__`、インスタンス属性、メソッド、単一継承・オーバーライド |
| 例外 | try/except/else/finally、raise、一部の組込み例外名 |
| import | 内蔵モジュールを1つずつimport、from import、asによる別名 |

<!-- doc-test: {"name":"language-basics","output":"55\n[0, 4, 16]\n[4, 3, 2, 1]\n"} -->
```python
def square(n):
    return n * n

total = 0
for i in range(1, 6):
    total += square(i)

print(total)
print([i*i for i in range(6) if i%2==0])
print([1, 2, 3, 4][::-1])
```

<!-- doc-test: {"name":"dictionary","output":"1\n[2, 5]\n0\n"} -->
```python
d = {"led": 1, "count": 2}
print(d["led"])
a = [2]
a.append(5)
print(a)
print(d.get("missing", 0))
```

<!-- doc-test: {"name":"class-and-exception","output":"7\ncaught\ndone\n"} -->
```python
class Counter:
    def __init__(self, n):
        self.n = n
    def add(self, v):
        self.n += v
        return self.n

class Twice(Counter):
    def add(self, v):
        return Counter.add(self, 2*v)

c = Twice(1)
print(c.add(3))
try:
    print(1/0)
except ZeroDivisionError as e:
    print("caught")
finally:
    print("done")
```

関数とクラスの定義・利用は同じスクリプトにまとめてください。ユーザー定義関数・クラス・Web/IRQコールバックはREPLの次の1行に持ち越せません。例外の `as e` は例外オブジェクトではなくメッセージ文字列です。Ctrl+Cは通常のexceptでは捕捉しません。

## 主な未対応機能

- `input()`、`help()`、`dir()`、`open()`、`random`、`json`、ファイルシステム、任意の.pyモジュール
- キーワード引数、デフォルト引数、型注釈、f文字列、複数行の式、ビット演算子
- 一般のtuple、アンパック、set、generator、lambda、async/await、with、del、global/nonlocal
- 多重継承、super、クラス変数、デコレータ、ユーザー定義例外
- strのUnicode文字単位の処理。文字列のlen・スライスはバイト単位
- listのextend・insert・sort、dictのitems、任意の拡張モジュール

`range()` はforや内包表記の中で使う特別構文であり、単体の関数としては使えません。数値リテラルは10進数を使います（例：16進数アドレス0x3cは60と書く）。関数の呼出しは位置引数のみ。通常のtupleは未対応ですが、ソケットの `("host", port)` やAPIから返る固定長のタプル風値には対応します。`(255, 0, 0)` のように3個以上を並べたものは、listとして扱います。

## v0.12の上限

| 項目 | 上限 |
|---|---:|
| スクリプト（改行込み） | 2047バイト |
| 1行 | 191バイト |
| 有効行（空行とコメントを除く） | 96 |
| UnoOSに入れたときのスクリプト | 16,383バイト、有効行500 |
| グローバル変数 | 40 |
| 1関数のローカル変数（引数込み） | 8 |
| ユーザー関数・メソッド合計 / クラス | 16 / 3 |
| 関数の呼び出し深さ | 3 |
| 式の深さ / ブロックの深さ | 10 / 12 |
| 文字列・識別子の共有領域 | 2048バイト |
| list・dict・インスタンスの共有領域 | 12コンテナ、64セル |
| bytesの共有領域 / ハンドル | 1152バイト / 6個 |
| 1つのbytes | 512バイト |
| 同時ソケット（Wi-Fi有効版） | 4 |
| サーボ | 4 |
| Webルート | 6 |

リスト要素は1セル、辞書1組は2セル。`keys()` / `values()`のコピーや入れ子も同じ領域を使います。結果が大きくなるプログラムは、値を溜め込まず少しずつ処理しましょう。

`float` は倍精度が基本ですが、サイズ優先版ではsin/cos/tanと非整数べき乗を単精度で評価し、軽量な10進変換を用います。精度を優先するビルドは `--full-math`。整数範囲外の演算はエラーです。最小整数の直接リテラル `-2147483648` は字句制限により入力できません。

逐次評価型のため、実行されないブロックの構文エラーを事前に検出しない場合があります。エラー前に行われた出力・ピン変更が自動で取り消されるわけではありません。

## メモリを調べる

対話モードで `:mem` と入力すると、文字列・bytes・コレクションの現在の使用量とピークを確認できます。値が上限に近い場合は、長い文字列やリストの生成を減らしましょう。スタックとヒープの間隔は測定できた時点の最小値であり、未測定の場合もあります。正確な空きRAMの保証値ではありません。
