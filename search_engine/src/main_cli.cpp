#include "args.hpp"
#include "boolean_query.hpp"
#include "io.hpp"

#include <iostream>
#include <sstream>

static std::vector<std::string> argv_to_list(int argc, char** argv) {
    std::vector<std::string> params;
    params.reserve(argc > 1 ? static_cast<size_t>(argc - 1) : 0);

    for (int i = 1; i < argc; ++i) {
        params.push_back(std::string(argv[i]));
    }

    return params;
}

int main(int argc, char** argv) {
    const std::vector<std::string> params = argv_to_list(argc, argv);
    const std::string index_file = ir::get_arg(params, "--index", "index.bin");
    const int64_t max_rows = ir::get_arg_i64(params, "--top", 50);

    ir::InvertedIndex engine_index;
    if (!ir::load_index(engine_index, index_file)) {
        std::cerr << "Cannot open index file: " << index_file << "\n";
        return 1;
    }

    std::ostringstream query_stream;
    query_stream << std::cin.rdbuf();
    const std::string query_text = query_stream.str();
    if (query_text.empty()) {
        return 0;
    }

    const ir::SearchResult answer = ir::boolean_search(engine_index, query_text);
    if (!answer.error.empty()) {
        std::cerr << "Query parse error: " << answer.error << "\n";
        return 2;
    }

    int64_t shown = 0;
    for (size_t i = 0; i < answer.doc_ids.size(); ++i) {
        const uint32_t doc_id = answer.doc_ids[i];
        const ir::DocumentMeta& meta = engine_index.doc(doc_id);
        std::cout << doc_id << '\t' << meta.url << '\n';

        shown += 1;
        if (max_rows > 0 && shown >= max_rows) {
            break;
        }
    }

    return 0;
}
