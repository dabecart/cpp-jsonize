# cpp-jsonize

*By @dabecart, 2025.*

`cpp-jsonize` is a tool to create `toJSON` functions for all structs and enums in your C and C++ headers. This allows you to easily output or print JSONs of your structs with its current values without having to code them yourself.

To use it, pass the headers you want to generate code for and the compiler arguments you use to compile your program normally (using the `-f` argument). `cpp-jsonize` will then create a temporary file that includes all your headers and then it compiles it using *Clang AST*. It walks over your code and when it finds a `typedef`, `struct` or `enum` it stores its information to later generate two files: `toJSON.gen.cpp` and `toJSON.gen.hpp`.

All `toJSON` calls will be found in this new header. To use them, pass the C++ variable and it will return a `nlohmann::ordered_json` with your struct names and values. You can then call `dump()` to convert it into a `std::string`.

## Dependencies

Tested with `Clang++` version 14.0.0 and `GCC` version 12, running in Ubuntu 22.04.

To compile you'll need to install the following:
```bash
sudo apt update && sudo apt install -y clang libclang-dev build-essential llvm libstdc++-12-dev
```

To debug, you may need:

```bash
sudo apt install lldb
```

In VSCode, install the [CodeLLDB extension](https://marketplace.visualstudio.com/items?itemName=vadimcn.vscode-lldb).

## Build

Use the [build.sh](build.sh) utility to compile. It fetches dependencies for you.

```bash
./build.sh
```

## Execute
See `cpp-jsonize` usage with:

```bash
./cpp-jsonize -h
```

## License
This project is licensed under MIT License. Read the [LICENSE](LICENSE) file for more information.