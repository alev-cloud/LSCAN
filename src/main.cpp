#include "Graph.h"

void print_usage() {
    printf("Usage: lscan <graph-dir> <graph-file> <build:0|1> <query:0|1> [output-dir]\n");
}

int main(int argc, char* argv[]) {
    if (argc < 5 || argc > 6) {
        print_usage();
        return 2;
    }
    if ((string(argv[3]) != "0" && string(argv[3]) != "1") ||
        (string(argv[4]) != "0" && string(argv[4]) != "1")) {
        print_usage();
        return 2;
    }

    try {
        Graph graph(argv[1], argv[2], argc == 6 ? argv[5] : nullptr);
        if (atoi(argv[3])) {
            printf("[DLS-Constr*] Start construction\n");
            const auto start = chrono::steady_clock::now();
            graph.build_index();
            const double ms =
                chrono::duration<double, milli>(chrono::steady_clock::now() - start).count();
            printf("[DLS-Constr*] Total construction time: %.4f ms\n", ms);
            printf("[DLS-Constr*] Done.\n");
        }
        if (atoi(argv[4])) {
            float eps = 0.0;
            int mu = 0;
            string label_set;
            cout << "Please input eps mu labels (e.g. 1_2_3):";
            if (!(cin >> eps >> mu >> label_set))
                throw runtime_error("Expected epsilon, mu, and query labels");
            graph.query_clusters(eps, mu, graph.encode_label_set(label_set));
        }
    } catch (const exception& error) {
        cerr << "Error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
