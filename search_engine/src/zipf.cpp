#include "zipf.hpp"

#include <algorithm>
#include <fstream>
#include <vector>

namespace ir {

struct ZipfPoint {
    uint32_t tid;
    uint64_t count;
};

bool write_zipf_csv(const InvertedIndex& idx, const std::string& path) {
    if (idx.term_count() == 0) {
        return false;
    }

    std::vector<ZipfPoint> freq_rows;
    freq_rows.reserve(idx.term_count());
    for (uint32_t term_id = 0; term_id < idx.term_count(); ++term_id) {
        ZipfPoint p{};
        p.tid = term_id;
        p.count = idx.term_freq(term_id);
        freq_rows.push_back(p);
    }

    std::sort(freq_rows.begin(), freq_rows.end(), [](const ZipfPoint& lhs, const ZipfPoint& rhs) {
        if (lhs.count != rhs.count) return lhs.count > rhs.count;
        return lhs.tid < rhs.tid;
    });

    const uint64_t first_freq = (freq_rows[0].count == 0) ? 1 : freq_rows[0].count;

    std::ofstream csv(path);
    if (!csv.is_open()) {
        return false;
    }

    csv << "rank,term,freq,zipf_pred\n";

    for (size_t i = 0; i < freq_rows.size(); ++i) {
        const uint64_t rank = static_cast<uint64_t>(i) + 1;
        const double predicted = static_cast<double>(first_freq) / static_cast<double>(rank);
        const std::string& term_text = idx.term_text(freq_rows[i].tid);

        csv << rank << ",\"";
        for (size_t k = 0; k < term_text.size(); ++k) {
            if (term_text[k] == '"') {
                csv << '"' << '"';
            } else {
                csv << term_text[k];
            }
        }
        csv << "\"," << freq_rows[i].count << "," << predicted << "\n";
    }

    return static_cast<bool>(csv);
}

} // namespace ir
