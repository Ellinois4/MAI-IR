#include "index.hpp"
#include "html_strip.hpp"
#include "stemmer.hpp"

#include <algorithm>

namespace ir {

static std::vector<uint32_t> kNoDocs;

const std::vector<uint32_t>& InvertedIndex::empty_postings() {
    return kNoDocs;
}

uint32_t InvertedIndex::get_or_add_term_id(const std::string& term) {
    if (const uint32_t* existing = term_to_id_.find_ptr(term)) {
        return *existing;
    }

    const uint32_t new_term_id = static_cast<uint32_t>(id_to_term_.size());
    term_to_id_.put(term, new_term_id);
    id_to_term_.push_back(term);

    postings_.push_back(std::vector<uint32_t>{});
    term_freq_.push_back(0);

    return new_term_id;
}

void InvertedIndex::add_document(const DocumentMeta& meta, const std::string& raw_html) {
    const uint32_t next_doc_id = static_cast<uint32_t>(docs_.size());
    docs_.push_back(meta);

    const std::string plain_text = html_to_text(raw_html);
    std::vector<std::string> words = tokenize(plain_text, &stats_.tok);

    std::vector<uint32_t> doc_terms;
    doc_terms.reserve(words.size());

    for (size_t i = 0; i < words.size(); ++i) {
        std::string norm = stem(words[i]);
        if (norm.empty()) {
            continue;
        }

        const uint32_t term_id = get_or_add_term_id(norm);
        term_freq_[term_id] += 1;
        doc_terms.push_back(term_id);
    }

    std::sort(doc_terms.begin(), doc_terms.end());

    size_t write_pos = 0;
    for (size_t read_pos = 0; read_pos < doc_terms.size(); ++read_pos) {
        if (write_pos == 0 || doc_terms[read_pos] != doc_terms[write_pos - 1]) {
            doc_terms[write_pos++] = doc_terms[read_pos];
        }
    }
    doc_terms.resize(write_pos);

    for (size_t i = 0; i < doc_terms.size(); ++i) {
        postings_[doc_terms[i]].push_back(next_doc_id);
    }
}

void InvertedIndex::finalize() {
    all_docs_.clear();
    all_docs_.reserve(docs_.size());

    for (uint32_t doc_id = 0; doc_id < docs_.size(); ++doc_id) {
        all_docs_.push_back(doc_id);
    }
}

bool InvertedIndex::has_term(const std::string& normalized_term) const {
    return term_to_id_.find_ptr(normalized_term) != nullptr;
}

const std::vector<uint32_t>& InvertedIndex::postings_for(const std::string& normalized_term) const {
    const uint32_t* p_term_id = term_to_id_.find_ptr(normalized_term);
    if (p_term_id == nullptr) {
        return empty_postings();
    }

    return postings_[*p_term_id];
}

} // namespace ir
