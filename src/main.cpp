#include "Graph.h"

void print_usage() {
    printf("Usage: lscan <graph-dir> <graph-file> <build:0|1> <query:0|1>\n");
}

int main(int argc, char* argv[]) {
    if (argc < 5) {
        print_usage();
        return 0;
    }
    Graph* graph = new Graph(argv[1], argv[2]);

    if (atoi(argv[3])) {
        printf("[DLS-Constr*] Building DLS-Index\n");
        struct timeval start, end;
        gettimeofday(&start, NULL);

        graph->build_index();

        gettimeofday(&end, NULL);
        long long seconds, microseconds;
        seconds = end.tv_sec - start.tv_sec;
        microseconds = end.tv_usec - start.tv_usec;
        double mtime_ms = (seconds * 1000.0) + (microseconds / 1000.0);
        printf("[DLS-Constr*] Total construction time: %.4f ms\n", mtime_ms);
        printf("[DLS-Constr*] Done.\n");
    }

    if (atoi(argv[4])) {
        float eps = 0.0;
        int mu = 0;
        string label_set;
        cout << "Please input eps mu labels (e.g. 1_2_3):";
        cin >> eps >> mu >> label_set;
        int query_mask = graph->encode_label_set(label_set);
        graph->query_clusters(eps, mu, query_mask);
    }
    return 0;
}
