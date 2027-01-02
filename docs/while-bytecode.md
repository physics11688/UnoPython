# while 条件の試験実装

標準は無効。実験版は最初の条件を従来のパーサで評価し、真なら
「現在のスコープの変数、比較演算子、非負の10進整数リテラル」
という条件だけを1命令に変換する。命令は比較の種類、変数のスロット番号、
32ビットの即値で構成する。ループ本体や他の文は引き続き直接解釈する。

次の反復からはスロットの最新値を読む。型が整数互換でなくなった場合は
その回から通常評価に戻す。関数内から参照するグローバル変数は、後から
ローカル変数で隠れる可能性があるため対象外。割り込み確認と文字列の
整理は毎回行う。命令はループの実行中だけスタックに保持する。

## PCでの比較

GCC 14.2、Linux、サイズ優先の -Os、無線併用・軽量数学版。
各ケースで5回のCPU時間の中央値を取り、両方式を交互に測定した
3組の中央値を示す。実機の速度やファームウェアの容量は未測定。

| 10万回のループ | 標準 | 実験版 |
|---|---:|---:|
| i < 100000 | 33.53 ms | 17.90 ms |
| i >= 1 | 34.49 ms | 18.16 ms |
| i < n（通常評価） | 36.59 ms | 34.57 ms |

ホストの sizeof(UnoVM) はどちらも5,960バイト。GNU size のベンチマーク
実行ファイルの text は123,836から125,069バイトに増加。data と bss は同じ。
-fstack-usage では statement 単体は両方400バイトで、実験版の
compileWhile は128バイト、evalWhile は48バイト。これらは各関数の値であり、
呼び出し全体の最大値は未測定。-O2 では statement が432から448バイトに増加。
対象外の処理では高速化を期待しない。例として -O2 の辞書検索は
22.04から23.36 msとなった。

以下で両方式を1組測定できる。

```sh
for mode in 0 1; do
  opts="-std=c++17 -Os -DUNOPYTHON_RADIO=2 -DUNOPYTHON_SMALL_MATH=1 -DUNOPYTHON_WHILE_BYTECODE=$mode"
  g++ $opts UnoPython/*.cpp tests/test_vm.cpp -o test-$mode && ./test-$mode || exit 1
  g++ $opts UnoPython/*.cpp tests/bench_vm.cpp -o bench-$mode || exit 1
  size bench-$mode
  ./bench-$mode || exit 1
done
```

## UNO R4 WiFi 用の比較ビルド

```sh
python3 tools/build.py --output build/base
python3 tools/build.py --while-bytecode --output build/experiment
```

標準化の判断には、同一ツールチェーンでのフラッシュ・静的RAM使用量、
実機での実行時間と入れ子の深い処理のスタック余裕を確認する必要がある。
