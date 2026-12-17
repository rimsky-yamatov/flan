# 内部構成

| ファイル | 役割 |
|---|---|
| `src/lexer.c` | 字句解析 |
| `src/parser.c` | 再帰下降の構文解析 |
| `src/types.c` | 型の解決と変換 |
| `src/class.c` | レイアウト、vtable、トレイト、クラステンプレート |
| `src/call.c` | オーバーロード解決、テンプレート、呼び出し |
| `src/expr.c` `src/stmt.c` | 式と文のコード生成 |
| `src/func.c` | 関数、クロージャ、ファイバー |
| `src/emit.c` | Raicho テキスト IR の出力 |
| `src/runtime.c` | ヒープと Flan で書いたランタイム |
| `src/main.c` | コマンドライン |

IR 上の値はすべて `i64` です。変数はスロットに置き、Raicho の `mem2reg` に SSA 化を任せます。
ファイバーは変数をヒープに置き、`yield` のたびに状態番号を保存する状態機械です。
そのためスタック切り替えのコードはどのターゲットにもありません。
