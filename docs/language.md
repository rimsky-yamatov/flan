# 言語機能

`tests/cases/article.flan` は紹介記事のサンプルコードをまとめたもので、テストで実行しています。

## 対応

- 入れ子コメント、セミコロン省略、`<-` 初期化と `=` 代入、`<=>`
- `int` `float` `bool` `string` `auto` `list<T>` `fiber` `funcN_obj<R>`
- `if` `while` `for ... in` (list / int) `switch` `break` `continue`
- 暗黙の return、デフォルト引数、引数名省略 (`$argN`)、`$args`、オーバーロード
- クラス、単一継承、仮想関数、`static`、`@init` `@new` `@del` `@typeinfo` `@unittest`
- 値型、`owner` `ref` `wref`、参照演算子 `:=` `:==` `:!=`
- クロージャ、ファイバー
- 関数テンプレート、クラステンプレート、推論、流用テンプレート (`<name>`)
- トレイト、トレイトテンプレート

## 記事にない拡張・独自の解釈

- `for i in 10` は 0 から 9 まで繰り返します。
- リストは `Append` `Count` `At` を持ちます。
- クロージャは数値などを値でコピーし、オブジェクトは同じ実体を参照します。
- `print` は文字列、整数、小数、真偽値を出力します。小数は6桁です。

