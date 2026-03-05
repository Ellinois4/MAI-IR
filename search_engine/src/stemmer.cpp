#include "stemmer.hpp"
#include "utf8.hpp"

namespace ir {

static bool has_ru_letters(const std::vector<char32_t>& letters) {
    for (size_t i = 0; i < letters.size(); ++i) {
        if (utf8::is_cyrillic_letter(letters[i])) {
            return true;
        }
    }
    return false;
}

static bool suffix_match(const std::vector<char32_t>& word, const std::u32string& suf) {
    if (word.size() < suf.size()) {
        return false;
    }

    const size_t shift = word.size() - suf.size();
    for (size_t i = 0; i < suf.size(); ++i) {
        if (word[shift + i] != suf[i]) {
            return false;
        }
    }

    return true;
}

static std::string rough_russian_stem(const std::string& src) {
    std::vector<char32_t> word = utf8::decode(src);
    if (word.size() < 4) {
        return src;
    }

    static const std::u32string endings[] = {
        U"иями", U"ями", U"ами", U"ией", U"ого", U"его", U"ыми", U"ими",
        U"ому", U"ему", U"ую", U"юю", U"ая", U"яя", U"ое", U"ее",
        U"ые", U"ие", U"ий", U"ый", U"ах", U"ях", U"ов", U"ев",
        U"ей", U"ам", U"ям", U"ом", U"ем", U"ою", U"ею", U"ой",
        U"а", U"я", U"у", U"ю", U"е", U"и", U"ы", U"о"
    };

    for (size_t i = 0; i < sizeof(endings) / sizeof(endings[0]); ++i) {
        if (word.size() <= 3) {
            break;
        }
        if (suffix_match(word, endings[i])) {
            word.resize(word.size() - endings[i].size());
            break;
        }
    }

    if (word.size() < 2) {
        return src;
    }

    return utf8::encode(word);
}

static std::string rough_english_stem(const std::string& src) {
    std::string w = src;
    if (w.size() < 4) {
        return w;
    }

    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] >= 'A' && w[i] <= 'Z') {
            w[i] = static_cast<char>(w[i] - 'A' + 'a');
        }
    }

    auto trim_suffix = [&](const char* suf) -> bool {
        const size_t len = std::char_traits<char>::length(suf);
        if (w.size() <= len + 2) {
            return false;
        }
        if (w.compare(w.size() - len, len, suf) != 0) {
            return false;
        }
        w.resize(w.size() - len);
        return true;
    };

    (void)(trim_suffix("ingly") || trim_suffix("edly") || trim_suffix("ing") || trim_suffix("ed"));
    (void)(trim_suffix("ments") || trim_suffix("ment") || trim_suffix("ations") || trim_suffix("ation"));
    (void)(trim_suffix("ness") || trim_suffix("less") || trim_suffix("ful") || trim_suffix("ly"));

    if (trim_suffix("ies")) {
        w.push_back('y');
    } else if (trim_suffix("es")) {
        // already cut
    } else {
        trim_suffix("s");
    }

    return w;
}

std::string stem(const std::string& token_utf8) {
    if (token_utf8.empty()) {
        return token_utf8;
    }

    const std::vector<char32_t> codepoints = utf8::decode(token_utf8);
    if (has_ru_letters(codepoints)) {
        return rough_russian_stem(token_utf8);
    }

    return rough_english_stem(token_utf8);
}

} // namespace ir
