#include "io.hpp"

#include <cstring>
#include <fstream>

namespace ir {
namespace {

void bin_write_u32(std::ofstream& out, uint32_t v) { out.write(reinterpret_cast<const char*>(&v), sizeof(v)); }
void bin_write_u64(std::ofstream& out, uint64_t v) { out.write(reinterpret_cast<const char*>(&v), sizeof(v)); }
void bin_write_i64(std::ofstream& out, int64_t v)  { out.write(reinterpret_cast<const char*>(&v), sizeof(v)); }

bool bin_read_u32(std::ifstream& in, uint32_t& v) { return static_cast<bool>(in.read(reinterpret_cast<char*>(&v), sizeof(v))); }
bool bin_read_u64(std::ifstream& in, uint64_t& v) { return static_cast<bool>(in.read(reinterpret_cast<char*>(&v), sizeof(v))); }
bool bin_read_i64(std::ifstream& in, int64_t& v)  { return static_cast<bool>(in.read(reinterpret_cast<char*>(&v), sizeof(v))); }

void write_len_prefixed(std::ofstream& out, const std::string& s) {
    bin_write_u32(out, static_cast<uint32_t>(s.size()));
    if (!s.empty()) {
        out.write(s.data(), static_cast<std::streamsize>(s.size()));
    }
}

bool read_len_prefixed(std::ifstream& in, std::string& s) {
    uint32_t n = 0;
    if (!bin_read_u32(in, n)) {
        return false;
    }

    s.assign(static_cast<size_t>(n), '\0');
    if (n == 0) {
        return true;
    }

    return static_cast<bool>(in.read(&s[0], static_cast<std::streamsize>(n)));
}

} // namespace

bool save_index(const InvertedIndex& idx, const std::string& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        return false;
    }

    const char signature[8] = {'I','R','I','D','X','1',0,0};
    out.write(signature, sizeof(signature));
    bin_write_u32(out, 1);

    bin_write_u64(out, idx.stats_.tok.token_count);
    bin_write_u64(out, idx.stats_.tok.total_token_chars);
    bin_write_u64(out, idx.stats_.tok.input_bytes);
    bin_write_u64(out, idx.stats_.elapsed_us);

    const uint32_t docs_n = idx.doc_count();
    bin_write_u32(out, docs_n);
    for (uint32_t d = 0; d < docs_n; ++d) {
        const DocumentMeta& meta = idx.docs_[d];
        write_len_prefixed(out, meta.mongo_id);
        write_len_prefixed(out, meta.url);
        write_len_prefixed(out, meta.source_name);
        bin_write_i64(out, meta.crawl_date);
    }

    const uint32_t terms_n = idx.term_count();
    bin_write_u32(out, terms_n);
    for (uint32_t t = 0; t < terms_n; ++t) {
        write_len_prefixed(out, idx.id_to_term_[t]);
        bin_write_u64(out, idx.term_freq_[t]);

        const std::vector<uint32_t>& plist = idx.postings_[t];
        bin_write_u32(out, static_cast<uint32_t>(plist.size()));
        for (size_t k = 0; k < plist.size(); ++k) {
            bin_write_u32(out, plist[k]);
        }
    }

    return static_cast<bool>(out);
}

bool load_index(InvertedIndex& idx, const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }

    char signature[8] = {0};
    in.read(signature, sizeof(signature));
    if (std::memcmp(signature, "IRIDX1", 5) != 0) {
        return false;
    }

    uint32_t version = 0;
    if (!bin_read_u32(in, version) || version != 1) {
        return false;
    }

    if (!bin_read_u64(in, idx.stats_.tok.token_count)) return false;
    if (!bin_read_u64(in, idx.stats_.tok.total_token_chars)) return false;
    if (!bin_read_u64(in, idx.stats_.tok.input_bytes)) return false;
    if (!bin_read_u64(in, idx.stats_.elapsed_us)) return false;

    uint32_t docs_n = 0;
    if (!bin_read_u32(in, docs_n)) {
        return false;
    }

    idx.docs_.clear();
    idx.docs_.reserve(docs_n);
    for (uint32_t i = 0; i < docs_n; ++i) {
        DocumentMeta meta;
        if (!read_len_prefixed(in, meta.mongo_id)) return false;
        if (!read_len_prefixed(in, meta.url)) return false;
        if (!read_len_prefixed(in, meta.source_name)) return false;
        if (!bin_read_i64(in, meta.crawl_date)) return false;
        idx.docs_.push_back(std::move(meta));
    }

    uint32_t terms_n = 0;
    if (!bin_read_u32(in, terms_n)) {
        return false;
    }

    idx.term_to_id_ = HashMap<std::string, uint32_t>();
    idx.id_to_term_.clear();
    idx.postings_.clear();
    idx.term_freq_.clear();

    idx.id_to_term_.reserve(terms_n);
    idx.postings_.reserve(terms_n);
    idx.term_freq_.reserve(terms_n);

    for (uint32_t term_id = 0; term_id < terms_n; ++term_id) {
        std::string term;
        uint64_t freq = 0;
        if (!read_len_prefixed(in, term)) return false;
        if (!bin_read_u64(in, freq)) return false;

        idx.term_to_id_.put(term, term_id);
        idx.id_to_term_.push_back(term);
        idx.term_freq_.push_back(freq);

        uint32_t post_n = 0;
        if (!bin_read_u32(in, post_n)) return false;

        std::vector<uint32_t> post_list;
        post_list.resize(post_n);
        for (uint32_t j = 0; j < post_n; ++j) {
            if (!bin_read_u32(in, post_list[j])) {
                return false;
            }
        }
        idx.postings_.push_back(std::move(post_list));
    }

    idx.finalize();
    return true;
}

} // namespace ir
