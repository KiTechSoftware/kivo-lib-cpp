#ifndef KIVO_HPP
#define KIVO_HPP
#include <kivo.h>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace kivo {
inline std::string quote(std::string_view text) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 0x20) { out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15]; }
        else out += static_cast<char>(c);
    }
    return out + '"';
}
inline std::string take(char *p) {
    std::unique_ptr<char, decltype(&kivo_free)> result(p, &kivo_free);
    if (!result) throw std::runtime_error("Kivo execution failed");
    return std::string(result.get());
}
inline std::string execute(std::string_view request) { return take(kivo_execute(request.data(), request.size())); }
inline std::string read(std::string_view source) { return take(kivo_read(source.data(), source.size())); }
inline std::string canonical(std::string_view source) { return take(kivo_canonical(source.data(), source.size())); }
inline std::string format(std::string_view source, std::string_view mode = "standard") {
    const std::string m(mode);
    return take(kivo_format(source.data(), source.size(), m.c_str()));
}
class document {
    std::unique_ptr<kivo_document, decltype(&kivo_document_free)> doc_;
public:
    explicit document(std::string_view source) : doc_(nullptr, &kivo_document_free) {
        char *error = nullptr;
        doc_.reset(kivo_document_read(source.data(), source.size(), &error));
        if (!doc_) throw std::runtime_error(error ? take(error) : "Kivo allocation failed");
    }
    const kivo_value *root() const noexcept { return kivo_document_root(doc_.get()); }
};
}
#endif
