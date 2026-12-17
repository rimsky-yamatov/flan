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

