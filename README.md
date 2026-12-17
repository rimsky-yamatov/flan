# flan

プログラミング言語 **Flan** のネイティブコンパイラ `flanc` です。
言語仕様は [プログラミング言語を自作した話](https://flat-leon.hatenablog.com/entry/create_my_programming_language)
で紹介されているものをもとにした独自実装で、原作者とは関係ありません。
バックエンドには [Raicho](https://github.com/raicho-ir/raicho) を使います。

## ビルド

C11 コンパイラだけで動きます。

```sh
git submodule update --init
make                      # build/flanc
make test
```

CMake でもビルドできます (`cmake -B build && cmake --build build`)。

