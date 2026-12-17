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

## 使い方

```sh
build/flanc examples/hello.flan -o hello
build/flanc --target x86_64-windows examples/fizzbuzz.flan -o fizzbuzz.exe
```

| オプション | 内容 |
|---|---|
| `--target NAME` | 出力先。下記の6種類 |
| `-O0` / `-O` | 最適化なし / あり (既定) |
| `--emit-ir` | Raicho のテキスト IR を出力 |
| `--unittest` | 起動時に全 `@unittest` を実行 |

ターゲット: `x86_64-linux` `aarch64-linux` `riscv64-linux` `x86_64-windows`
`x86_64-macos` `aarch64-macos`

生成する実行ファイルに外部のアセンブラ、リンカ、libc は不要です。

## コンパイラ自体のクロスビルド

```sh
pip install ziglang
sh scripts/dist.sh        # dist/<triple>/flanc
```

## ドキュメント

- [対応している言語機能と制限](docs/language.md)
- [内部構成](docs/internals.md)
