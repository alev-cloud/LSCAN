#ifndef LSCAN_GRAPH_H
#define LSCAN_GRAPH_H

#include "Utility.h"
using namespace std;

struct IndexEntry {
    uint32_t value; // DLS^de: neighbors; DLS^cn: common neighbors excluding endpoints.
    uint32_t mask;  // Local during construction; global in stored entries.
};

class Graph {
private:
    string graph_dir;
    string graph_name;

    ui n;
    ui max_label;
    vector<unordered_map<ui, int>> adj;

    vector<ui> parent;
    vector<int> similar_degree;
    vector<bool> is_core;
    vector<vector<int>> node_clusters;
    vector<int> closed_degree; // Query-active closed-neighborhood sizes.

    uint32_t to_local_mask(uint32_t global_mask, uint32_t partition_mask);
    uint32_t to_global_mask(uint32_t local_mask, uint32_t partition_mask);
    vector<IndexEntry> extract_minimal_entries(const vector<uint32_t>& values);
    uint32_t lookup_value(const vector<IndexEntry>& entries, uint32_t query_mask);
    void build_label_partitions(const vector<uint32_t>& masks, vector<uint32_t>& partition_masks,
                                vector<uint32_t>& mask_partition_ids);
    void query_degree_index(int label_set_mask, double& query_time);
    void query_common_neighbor_index(float eps, int label_set_mask, vector<pair<ui, ui>>& edges,
                                     double& query_time);

    ui find_set(ui i) {
        if (parent[i] == i)
            return i;
        return parent[i] = find_set(parent[i]);
    }

    void union_set(ui i, ui j) {
        ui root_i = find_set(i);
        ui root_j = find_set(j);
        if (root_i != root_j)
            parent[root_i] = root_j;
    }

    void reset_query_state() {
        if (parent.size() < n + 1)
            parent.resize(n + 1);
        if (similar_degree.size() < n + 1)
            similar_degree.resize(n + 1);
        if (is_core.size() < n + 1)
            is_core.resize(n + 1);
        if (node_clusters.size() < n + 1)
            node_clusters.resize(n + 1);
        if (closed_degree.size() < n + 1)
            closed_degree.resize(n + 1);

        for (ui i = 1; i <= n; ++i) {
            parent[i] = i;
            similar_degree[i] = 0;
            is_core[i] = false;
            node_clusters[i].clear();
            closed_degree[i] = 0;
        }
    }

public:
    Graph(const char* input_dir, const char* name);
    ~Graph();

    int encode_label_set(string label_set);
    void build_index();
    void build_degree_index();
    void build_common_neighbor_index();
    void query_clusters(float eps, int mu, int label_set_mask);
    void write_query_result(float eps, int mu, int label_set_mask, double time_cost);
};

#endif
