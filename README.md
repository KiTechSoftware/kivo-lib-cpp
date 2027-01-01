# Kivo for C++

Standalone C++17 implementation of Kivo 1.0. The parser, resolver, formatter,
serializer and schema validator compile as C++. The bundled yyjson C library
handles JSON requests. No Rust toolchain or runtime is required.

## Build

~~~sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
~~~

Link the CMake target kivo_cpp and include kivo/kivo.hpp.

~~~cpp
#include <kivo/kivo.hpp>
#include <iostream>

int main() {
    std::cout << kivo::read("server { port = 8080 }") << '\n';
    kivo::document doc("port = 8080");
    const auto *port = kivo_property_at(doc.root(), 0, nullptr);
    std::cout << kivo_value_type(port) << '\n';
}
~~~

read, canonical, format and execute return UTF-8 JSON strings. Processing
errors contain diagnostics. execute accepts JSON requests with operation,
source, optional mode, schemas, mapping, authority and resources. The document
class owns its values. Value views expire when the document is destroyed.
The typed read API denies external imports.

JSON Schema supports a subset of Draft 2020-12 and denies external JSON Schema
references. The bundled yyjson 0.12.0 is MIT licensed. Unicode identifier data
is covered by vendor/LICENSE-Unicode.txt. Kivo code is Apache 2.0.
