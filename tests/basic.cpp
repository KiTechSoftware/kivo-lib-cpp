#include <kivo/kivo.hpp>
#include <iostream>
#include <string>

int main() {
    kivo::document doc("port = 8080");
    const auto *port = kivo_property_at(doc.root(), 0, nullptr);
    if (kivo_value_type(port) != KIVO_NUMBER) return 1;
    const auto value = kivo::read("port = 8080");
    const auto canonical = kivo::canonical("port = 8080");
    const auto formatted = kivo::format("port = 8080", "compact");
    const auto invalid = kivo::read("port = [");
    const auto validation = kivo::execute(
        R"({"operation":"validate","source":"port = 8080","schemas":[{"format":"kivo","inline":"properties { port { type = \"string\" } }"}]})");
    if (value.find("\"native\"") == std::string::npos ||
        canonical.find("\"text\"") == std::string::npos ||
        formatted.find("\"text\"") == std::string::npos ||
        validation.find("KIVO_VALIDATION") == std::string::npos ||
        invalid.find("\"diagnostics\"") == std::string::npos ||
        kivo::quote("a\n\"") != "\"a\\u000a\\\"\"") {
        std::cerr << "Kivo C++ smoke test failed\n";
        return 1;
    }
}

