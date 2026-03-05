#include "tokenizer.hpp"
#include "utf8.hpp"

namespace ir {

std::vector<std::string> tokenize(const std::string& utf8_text, TokenizationStats* stats) {
    if (stats != nullptr) {
        stats->input_bytes += static_cast<uint64_t>(utf8_text.size());
    }

    std::vector<std::string> out_tokens;
    out_tokens.reserve(256);

    const std::vector<char32_t> codepoints = utf8::decode(utf8_text);
    std::vector<char32_t> current_token;
    current_token.reserve(32);

    auto push_token_if_ready = [&]() {
        if (current_token.empty()) {
            return;
        }

        if (stats != nullptr) {
            stats->token_count += 1;
            stats->total_token_chars += static_cast<uint64_t>(current_token.size());
        }

        out_tokens.push_back(utf8::encode(current_token));
        current_token.clear();
    };

    for (size_t i = 0; i < codepoints.size(); ++i) {
        char32_t ch = utf8::to_lower(codepoints[i]);

        if (utf8::is_token_char(ch)) {
            current_token.push_back(ch);
        } else {
            push_token_if_ready();
        }
    }

    push_token_if_ready();
    return out_tokens;
}

} // namespace ir
