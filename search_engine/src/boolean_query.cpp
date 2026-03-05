#include "boolean_query.hpp"
#include "stemmer.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <cctype>

namespace ir {

namespace {

enum class QueryLexemeType {
    Word,
    OpAnd,
    OpOr,
    OpNot,
    BrOpen,
    BrClose
};

struct QueryLexeme {
    QueryLexemeType type;
    std::string payload;
};

int op_priority(QueryLexemeType type) {
    if (type == QueryLexemeType::OpNot) return 3;
    if (type == QueryLexemeType::OpAnd) return 2;
    if (type == QueryLexemeType::OpOr)  return 1;
    return 0;
}

bool is_operator(QueryLexemeType type) {
    return type == QueryLexemeType::OpAnd || type == QueryLexemeType::OpOr || type == QueryLexemeType::OpNot;
}

std::string lower_utf8(const std::string& src) {
    std::vector<char32_t> cps = utf8::decode(src);
    for (size_t i = 0; i < cps.size(); ++i) {
        cps[i] = utf8::to_lower(cps[i]);
    }
    return utf8::encode(cps);
}

std::vector<QueryLexeme> split_query(const std::string& query) {
    std::vector<QueryLexeme> lexemes;
    std::string buf;

    auto emit_word = [&]() {
        if (buf.empty()) return;

        std::string token = lower_utf8(buf);
        if (token == "and" || token == "&&") {
            lexemes.push_back({QueryLexemeType::OpAnd, {}});
        } else if (token == "or" || token == "||") {
            lexemes.push_back({QueryLexemeType::OpOr, {}});
        } else if (token == "not") {
            lexemes.push_back({QueryLexemeType::OpNot, {}});
        } else {
            lexemes.push_back({QueryLexemeType::Word, stem(token)});
        }
        buf.clear();
    };

    for (size_t i = 0; i < query.size(); ++i) {
        const char c = query[i];

        if (c == '(') {
            emit_word();
            lexemes.push_back({QueryLexemeType::BrOpen, {}});
        } else if (c == ')') {
            emit_word();
            lexemes.push_back({QueryLexemeType::BrClose, {}});
        } else if (c == '!') {
            emit_word();
            lexemes.push_back({QueryLexemeType::OpNot, {}});
        } else if (std::isspace(static_cast<unsigned char>(c))) {
            emit_word();
        } else {
            buf.push_back(c);
        }
    }
    emit_word();

    std::vector<QueryLexeme> filtered;
    filtered.reserve(lexemes.size());
    for (size_t i = 0; i < lexemes.size(); ++i) {
        if (lexemes[i].type == QueryLexemeType::Word && lexemes[i].payload.empty()) {
            continue;
        }
        filtered.push_back(std::move(lexemes[i]));
    }

    return filtered;
}

std::vector<QueryLexeme> add_hidden_and(std::vector<QueryLexeme> in) {
    auto can_end_expr = [](QueryLexemeType t) {
        return t == QueryLexemeType::Word || t == QueryLexemeType::BrClose;
    };
    auto can_start_expr = [](QueryLexemeType t) {
        return t == QueryLexemeType::Word || t == QueryLexemeType::BrOpen || t == QueryLexemeType::OpNot;
    };

    std::vector<QueryLexeme> out;
    out.reserve(in.size() * 2 + 1);

    for (size_t i = 0; i < in.size(); ++i) {
        out.push_back(in[i]);
        if (i + 1 < in.size() && can_end_expr(in[i].type) && can_start_expr(in[i + 1].type)) {
            out.push_back({QueryLexemeType::OpAnd, {}});
        }
    }

    return out;
}

std::vector<QueryLexeme> to_rpn(const std::vector<QueryLexeme>& tokens, std::string& error) {
    std::vector<QueryLexeme> output;
    std::vector<QueryLexeme> stack;

    for (size_t i = 0; i < tokens.size(); ++i) {
        const QueryLexeme& cur = tokens[i];

        if (cur.type == QueryLexemeType::Word) {
            output.push_back(cur);
            continue;
        }

        if (cur.type == QueryLexemeType::BrOpen) {
            stack.push_back(cur);
            continue;
        }

        if (cur.type == QueryLexemeType::BrClose) {
            bool ok = false;
            while (!stack.empty()) {
                QueryLexeme top = stack.back();
                stack.pop_back();
                if (top.type == QueryLexemeType::BrOpen) {
                    ok = true;
                    break;
                }
                output.push_back(top);
            }
            if (!ok) {
                error = "Mismatched parentheses";
                return {};
            }
            continue;
        }

        while (!stack.empty() && is_operator(stack.back().type)) {
            const bool stronger = op_priority(stack.back().type) > op_priority(cur.type);
            const bool same_left_assoc = (op_priority(stack.back().type) == op_priority(cur.type) && cur.type != QueryLexemeType::OpNot);
            if (!stronger && !same_left_assoc) {
                break;
            }
            output.push_back(stack.back());
            stack.pop_back();
        }
        stack.push_back(cur);
    }

    while (!stack.empty()) {
        if (stack.back().type == QueryLexemeType::BrOpen) {
            error = "Mismatched parentheses";
            return {};
        }
        output.push_back(stack.back());
        stack.pop_back();
    }

    return output;
}

SearchResult eval_rpn_internal(const InvertedIndex& idx, const std::vector<QueryLexeme>& rpn) {
    SearchResult result;
    std::vector<std::vector<uint32_t>> values;

    for (size_t i = 0; i < rpn.size(); ++i) {
        const QueryLexeme& item = rpn[i];

        if (item.type == QueryLexemeType::Word) {
            values.push_back(idx.postings_for(item.payload));
            continue;
        }

        if (item.type == QueryLexemeType::OpNot) {
            if (values.empty()) {
                result.error = "NOT expects an operand";
                return result;
            }
            std::vector<uint32_t> rhs = std::move(values.back());
            values.pop_back();
            values.push_back(diff_merge(idx.all_docs(), rhs));
            continue;
        }

        if (values.size() < 2) {
            result.error = "Operator expects two operands";
            return result;
        }

        std::vector<uint32_t> rhs = std::move(values.back()); values.pop_back();
        std::vector<uint32_t> lhs = std::move(values.back()); values.pop_back();

        if (item.type == QueryLexemeType::OpAnd) {
            values.push_back(and_merge(lhs, rhs));
        } else if (item.type == QueryLexemeType::OpOr) {
            values.push_back(or_merge(lhs, rhs));
        } else {
            result.error = "Invalid operator";
            return result;
        }
    }

    if (values.size() != 1) {
        result.error = "Invalid query";
        return result;
    }

    result.doc_ids = std::move(values.back());
    return result;
}

} // namespace

std::vector<uint32_t> and_merge(const std::vector<uint32_t>& left, const std::vector<uint32_t>& right) {
    std::vector<uint32_t> merged;
    merged.reserve(std::min(left.size(), right.size()));

    size_t i = 0;
    size_t j = 0;
    while (i < left.size() && j < right.size()) {
        if (left[i] == right[j]) {
            merged.push_back(left[i]);
            ++i; ++j;
        } else if (left[i] < right[j]) {
            ++i;
        } else {
            ++j;
        }
    }

    return merged;
}

std::vector<uint32_t> or_merge(const std::vector<uint32_t>& left, const std::vector<uint32_t>& right) {
    std::vector<uint32_t> merged;
    merged.reserve(left.size() + right.size());

    size_t i = 0;
    size_t j = 0;
    while (i < left.size() || j < right.size()) {
        if (j >= right.size() || (i < left.size() && left[i] < right[j])) {
            merged.push_back(left[i++]);
        } else if (i >= left.size() || right[j] < left[i]) {
            merged.push_back(right[j++]);
        } else {
            merged.push_back(left[i]);
            ++i;
            ++j;
        }
    }

    return merged;
}

std::vector<uint32_t> diff_merge(const std::vector<uint32_t>& universe, const std::vector<uint32_t>& remove_set) {
    std::vector<uint32_t> out;
    out.reserve(universe.size());

    size_t i = 0;
    size_t j = 0;
    while (i < universe.size()) {
        if (j >= remove_set.size()) {
            out.push_back(universe[i++]);
            continue;
        }

        if (universe[i] == remove_set[j]) {
            ++i;
            ++j;
        } else if (universe[i] < remove_set[j]) {
            out.push_back(universe[i++]);
        } else {
            ++j;
        }
    }

    return out;
}

SearchResult boolean_search(const InvertedIndex& idx, const std::string& query_utf8) {
    std::vector<QueryLexeme> tokens = split_query(query_utf8);
    tokens = add_hidden_and(std::move(tokens));

    std::string parse_error;
    std::vector<QueryLexeme> rpn = to_rpn(tokens, parse_error);
    if (!parse_error.empty()) {
        SearchResult bad;
        bad.error = parse_error;
        return bad;
    }

    return eval_rpn_internal(idx, rpn);
}

} // namespace ir
