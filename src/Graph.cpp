#include "Graph.h"

namespace {

void sort_index_entries(vector<IndexEntry>& entries) {
    sort(entries.begin(), entries.end(), [](const IndexEntry& a, const IndexEntry& b) {
        if (a.value != b.value)
            return a.value > b.value;
        const int a_bits = __builtin_popcount(a.mask);
        const int b_bits = __builtin_popcount(b.mask);
        if (a_bits != b_bits)
            return a_bits < b_bits;
        return a.mask < b.mask;
    });
}

template <typename Count>
vector<IndexEntry> collect_minimal_entries(uint32_t label_count, uint32_t capacity,
                                           Count evaluate_count, uint64_t& evaluated) {
    vector<IndexEntry> entries;
    if (label_count == 1) {
        const uint32_t value = evaluate_count(1);
        ++evaluated;
        if (value != 0)
            entries.push_back({value, 1});
        return entries;
    }

    const uint32_t table_size = uint32_t{1} << label_count;
    // At the next level, an unvisited immediate subset was pruned at saturation.
    vector<uint32_t> values(table_size, capacity);
    values[0] = 0;
    vector<uint32_t> level, next;
    for (uint32_t bit = 1; bit < table_size; bit <<= 1)
        level.push_back(bit);

    while (!level.empty()) {
        next.clear();
        for (uint32_t mask : level) {
            uint32_t subset_max = 0;
            for (uint32_t bits = mask; bits != 0; bits &= bits - 1u) {
                subset_max = max(subset_max, values[mask ^ (bits & (0u - bits))]);
                if (subset_max == capacity)
                    break;
            }
            if (subset_max == capacity)
                continue;

            const uint32_t value = evaluate_count(mask);
            ++evaluated;
            values[mask] = value;
            if (value > subset_max)
                entries.push_back({value, mask});

            if (value == capacity)
                continue;
            // Append only larger bits: every subset has one generating parent.
            // Nonminimal and zero-count subsets must still expand until saturation.
            const uint32_t highest = uint32_t{1} << (31 - __builtin_clz(mask));
            for (uint32_t bit = highest << 1; bit < table_size; bit <<= 1)
                next.push_back(mask | bit);
        }
        level.swap(next);
    }
    sort_index_entries(entries);
    return entries;
}

void finish_index_file(FILE* file, const char* name) {
    const bool failed = ferror(file) != 0;
    const int closed = fclose(file);
    if (failed || closed != 0)
        throw runtime_error(string("Cannot finish writing ") + name);
}

} // namespace

Graph::Graph(const char* input_dir, const char* name, const char* output_dir)
    : graph_dir(input_dir ? input_dir : ""), graph_name(name ? name : ""),
      index_dir(output_dir ? output_dir : graph_dir), n(0), max_label(0) {}

Graph::~Graph() {}

// Label IDs start at 1; label i occupies global bit i - 1.
int Graph::encode_label_set(string label_set) {
    if (label_set.empty())
        return 0;

    int id = 0;
    stringstream ss(label_set);
    string item;

    while (getline(ss, item, '_')) {
        if (!item.empty()) {
            int label = stoi(item);

            id |= (1 << (label - 1));
        }
    }
    return id;
}

// Compact a partition's global bits in increasing bit order.
uint32_t Graph::to_local_mask(uint32_t global_mask, uint32_t partition_mask) {
    uint32_t local = 0;
    uint32_t local_bit = 0;

    uint32_t bits = partition_mask;
    while (bits != 0) {
        const uint32_t bit = bits & (0u - bits);
        if (global_mask & bit)
            local |= uint32_t{1} << local_bit;

        bits &= bits - 1u;
        ++local_bit;
    }
    return local;
}

uint32_t Graph::to_global_mask(uint32_t local_mask, uint32_t partition_mask) {
    uint32_t global = 0;
    uint32_t local_bit = 0;
    uint32_t bits = partition_mask;
    while (bits != 0) {
        const uint32_t global_bit = bits & (0u - bits);
        if (local_mask & (uint32_t{1} << local_bit))
            global |= global_bit;
        bits &= bits - 1u;
        ++local_bit;
    }
    return global;
}

uint32_t Graph::lookup_value(const vector<IndexEntry>& entries, uint32_t query_mask) {
    if (query_mask == 0)
        return 0;

    for (const IndexEntry& entry : entries) {
        if ((entry.mask & ~query_mask) == 0)
            return entry.value;
    }
    return 0;
}

// Labels occurring together are joined into the same local partition.
void Graph::build_label_partitions(const vector<uint32_t>& masks, vector<uint32_t>& partition_masks,
                                   vector<uint32_t>& mask_partition_ids) {
    partition_masks.clear();
    mask_partition_ids.assign(masks.size(), 0);
    if (masks.empty())
        return;

    vector<uint32_t> parent(max_label);
    for (uint32_t i = 0; i < max_label; ++i)
        parent[i] = i;

    auto find = [&](uint32_t x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    };
    auto unite = [&](uint32_t a, uint32_t b) {
        a = find(a);
        b = find(b);
        if (a != b)
            parent[b] = a;
    };

    for (uint32_t mask : masks) {
        uint32_t bits = mask;
        if (bits == 0)
            continue;
        uint32_t first = 0;
        bool have_first = false;
        while (bits != 0) {
            const uint32_t bit = bits & (0u - bits);
            const uint32_t label = __builtin_ctz(bit);
            if (!have_first) {
                first = label;
                have_first = true;
            } else
                unite(first, label);
            bits &= bits - 1u;
        }
    }

    unordered_map<uint32_t, uint32_t> root_to_partition;
    for (size_t index = 0; index < masks.size(); ++index) {
        const uint32_t mask = masks[index];
        uint32_t bits = mask;
        uint32_t partition = 0;
        if (bits != 0) {
            const uint32_t label = __builtin_ctz(bits & (0u - bits));
            const uint32_t root = find(label);
            auto it = root_to_partition.find(root);
            if (it == root_to_partition.end()) {
                partition = static_cast<uint32_t>(partition_masks.size());
                root_to_partition.emplace(root, partition);
                partition_masks.push_back(0);
            } else
                partition = it->second;
            partition_masks[partition] |= mask;
        }
        mask_partition_ids[index] = partition;
    }
}

void Graph::build_index() {
    FILE* f = open_file((graph_dir + "/" + graph_name).c_str(), "rb");
    if (!f) {
        cerr << "Error: cannot open " << graph_name << endl;
        return;
    }
    ui u, v, label;
    if (fscanf(f, "%u %u", &n, &max_label) != 2 || max_label > 31) {
        fclose(f);
        throw runtime_error("Invalid graph header (expected n and at most 31 labels)");
    }
    printf("[Graph] vertices=%u labels=%u\n", n, max_label);

    adj.clear();
    adj.assign(n + 1, unordered_map<ui, int>());

    // Merge repeated undirected pairs by taking the union of their labels.
    int fields = 0;
    while ((fields = fscanf(f, "%u %u %u", &u, &v, &label)) == 3) {
        if (u == 0 || v == 0 || u > n || v > n || label == 0 || label > max_label) {
            fclose(f);
            throw runtime_error("Vertex or label ID is outside the graph header range");
        }
        if (u == v)
            continue;
        int bit = (1 << (label - 1));

        adj[u][v] |= bit;
        adj[v][u] |= bit;
    }
    if (fields != EOF || ferror(f)) {
        fclose(f);
        throw runtime_error("Incomplete or invalid graph edge record");
    }
    fclose(f);

    build_degree_index();
    build_common_neighbor_index();
}

void Graph::build_degree_index() {
    const auto build_start = chrono::steady_clock::now();
    FILE* f_nei = fopen((index_dir + "/NEI.bin").c_str(), "wb");
    if (!f_nei) {
        throw runtime_error("Cannot open NEI.bin for writing");
    }

    long long bytes = 0;
    uint64_t total_partitions = 0, total_entries = 0, total_subsets = 0;

    for (ui u = 1; u <= n; ++u) {
        unordered_map<uint32_t, uint32_t> freq;

        for (const auto& [v, edge_mask_signed] : adj[u]) {
            (void)v;
            const uint32_t edge_mask = static_cast<uint32_t>(edge_mask_signed);
            ++freq[edge_mask];
        }

        vector<uint32_t> masks;
        masks.reserve(freq.size());
        for (const auto& [edge_mask, count] : freq) {
            (void)count;
            masks.push_back(edge_mask);
        }
        vector<uint32_t> partition_masks, mask_partition_ids;
        build_label_partitions(masks, partition_masks, mask_partition_ids);

        const uint32_t partition_count = static_cast<uint32_t>(partition_masks.size());
        total_partitions += partition_count;
        fwrite(&partition_count, sizeof(uint32_t), 1, f_nei);
        bytes += sizeof(uint32_t);

        for (uint32_t c = 0; c < partition_count; ++c) {
            const uint32_t partition_mask = partition_masks[c];
            const uint32_t label_count = static_cast<uint32_t>(__builtin_popcount(partition_mask));
            vector<pair<uint32_t, uint32_t>> local_edges;
            uint32_t capacity = 0;
            for (size_t i = 0; i < masks.size(); ++i) {
                if (mask_partition_ids[i] == c) {
                    local_edges.emplace_back(to_local_mask(masks[i], partition_mask),
                                             freq[masks[i]]);
                    capacity += freq[masks[i]];
                }
            }
            auto evaluate_count = [&](uint32_t q) {
                uint32_t ordinary_degree = 0;
                for (const auto& [edge_local, count] : local_edges) {
                    if ((edge_local & q) != 0)
                        ordinary_degree += count;
                }
                return ordinary_degree;
            };
            vector<IndexEntry> entries =
                collect_minimal_entries(label_count, capacity, evaluate_count, total_subsets);
            total_entries += entries.size();
            for (IndexEntry& entry : entries)
                entry.mask = to_global_mask(entry.mask, partition_mask);
            fwrite(&partition_mask, sizeof(uint32_t), 1, f_nei);
            const uint32_t entry_count = static_cast<uint32_t>(entries.size());
            fwrite(&entry_count, sizeof(uint32_t), 1, f_nei);
            for (const IndexEntry& entry : entries) {
                fwrite(&entry.value, sizeof(uint32_t), 1, f_nei);
                fwrite(&entry.mask, sizeof(uint32_t), 1, f_nei);
            }
            bytes += 2LL * sizeof(uint32_t) +
                     static_cast<long long>(entries.size()) * 2LL * sizeof(uint32_t);
        }
    }

    finish_index_file(f_nei, "NEI.bin");

    const double build_ms =
        chrono::duration<double, milli>(chrono::steady_clock::now() - build_start).count();
    printf("===== Degree sub-index (DLS^de, NEI.bin) =====\n");
    printf("bytes: %lld (%.4f MB)\n\n", bytes, bytes / (1024.0 * 1024.0));
    printf("[DLS^de] partitions=%llu label_sets=%llu subsets=%llu time_ms=%.4f\n",
           static_cast<unsigned long long>(total_partitions),
           static_cast<unsigned long long>(total_entries),
           static_cast<unsigned long long>(total_subsets), build_ms);
}

void Graph::build_common_neighbor_index() {
    const auto build_start = chrono::steady_clock::now();
    struct EdgeData {
        ui u;
        ui v;
        uint32_t edge_mask;
        vector<uint64_t> patterns;
    };

    vector<EdgeData> edges;

    for (ui u = 1; u <= n; ++u) {
        for (const auto& [v, mask_signed] : adj[u]) {
            if (u >= v)
                continue;
            edges.push_back({u, v, static_cast<uint32_t>(mask_signed), {}});
        }
    }

    // Orient edges by degree and vertex ID to enumerate each triangle once.
    vector<vector<pair<ui, uint32_t>>> forward(n + 1);
    for (uint32_t id = 0; id < edges.size(); ++id) {
        const ui u = edges[id].u;
        const ui v = edges[id].v;
        const size_t du = adj[u].size();
        const size_t dv = adj[v].size();
        if ((du < dv) || (du == dv && u < v))
            forward[u].emplace_back(v, id);
        else
            forward[v].emplace_back(u, id);
    }

    auto add_pattern = [&](uint32_t id, uint32_t a, uint32_t b) {
        if (a > b)
            swap(a, b);
        edges[id].patterns.push_back((uint64_t(a) << 32) | uint64_t(b));
    };

    const uint32_t invalid_edge = numeric_limits<uint32_t>::max();
    vector<uint32_t> marked_edge(n + 1, invalid_edge);
    uint64_t triangle_count = 0;

    for (ui x = 1; x <= n; ++x) {
        for (const auto& [z, e_xz] : forward[x])
            marked_edge[z] = e_xz;

        for (const auto& [y, e_xy] : forward[x]) {
            for (const auto& [z, e_yz] : forward[y]) {
                const uint32_t e_xz = marked_edge[z];
                if (e_xz == invalid_edge)
                    continue;

                const uint32_t mask_xy = edges[e_xy].edge_mask;
                const uint32_t mask_xz = edges[e_xz].edge_mask;
                const uint32_t mask_yz = edges[e_yz].edge_mask;

                add_pattern(e_xy, mask_xz, mask_yz);
                add_pattern(e_xz, mask_xy, mask_yz);
                add_pattern(e_yz, mask_xy, mask_xz);
                ++triangle_count;
            }
        }

        for (const auto& [z, unused] : forward[x]) {
            (void)unused;
            marked_edge[z] = invalid_edge;
        }
    }

    FILE* f_cno = fopen((index_dir + "/CNO.bin").c_str(), "wb");
    if (!f_cno) {
        throw runtime_error("Cannot open CNO.bin for writing");
    }

    vector<long long> cno_offsets(n + 2, 0);
    long long current_pos = 0;
    long long bytes = 0;
    uint64_t total_partitions = 0, total_entries = 0, total_subsets = 0;

    // Edge records are already contiguous by source vertex.
    size_t edge_cursor = 0;
    for (ui u = 1; u <= n; ++u) {
        while (edge_cursor < edges.size() && edges[edge_cursor].u == u) {
            EdgeData& edge = edges[edge_cursor++];
            vector<uint32_t> pattern_masks;
            pattern_masks.reserve(edge.patterns.size());
            for (uint64_t packed : edge.patterns) {
                pattern_masks.push_back(static_cast<uint32_t>(packed >> 32) |
                                        static_cast<uint32_t>(packed));
            }
            vector<uint32_t> partition_masks, pattern_partition_ids;
            build_label_partitions(pattern_masks, partition_masks, pattern_partition_ids);
            const uint32_t partition_count = static_cast<uint32_t>(partition_masks.size());
            total_partitions += partition_count;
            vector<uint32_t> partition_entry_counts;
            partition_entry_counts.reserve(partition_count);

            fwrite(&edge.v, sizeof(uint32_t), 1, f_cno);
            fwrite(&edge.edge_mask, sizeof(uint32_t), 1, f_cno);
            fwrite(&partition_count, sizeof(uint32_t), 1, f_cno);
            for (uint32_t c = 0; c < partition_count; ++c) {
                const uint32_t partition_mask = partition_masks[c];
                const uint32_t label_count =
                    static_cast<uint32_t>(__builtin_popcount(partition_mask));
                vector<pair<uint32_t, uint32_t>> local_patterns;
                for (size_t i = 0; i < edge.patterns.size(); ++i) {
                    if (pattern_partition_ids[i] != c)
                        continue;
                    const uint64_t packed = edge.patterns[i];
                    const uint32_t a = static_cast<uint32_t>(packed >> 32);
                    const uint32_t b = static_cast<uint32_t>(packed);
                    local_patterns.emplace_back(to_local_mask(a, partition_mask),
                                                to_local_mask(b, partition_mask));
                }

                auto evaluate_count = [&](uint32_t q) {
                    uint32_t ordinary_common = 0;
                    for (const auto& [a_local, b_local] : local_patterns) {
                        if ((a_local & q) != 0 && (b_local & q) != 0)
                            ++ordinary_common;
                    }
                    return ordinary_common;
                };
                vector<IndexEntry> entries = collect_minimal_entries(
                    label_count, static_cast<uint32_t>(local_patterns.size()), evaluate_count,
                    total_subsets);
                total_entries += entries.size();
                for (IndexEntry& entry : entries)
                    entry.mask = to_global_mask(entry.mask, partition_mask);
                fwrite(&partition_mask, sizeof(uint32_t), 1, f_cno);
                const uint32_t entry_count = static_cast<uint32_t>(entries.size());
                partition_entry_counts.push_back(entry_count);
                fwrite(&entry_count, sizeof(uint32_t), 1, f_cno);
                for (const IndexEntry& entry : entries) {
                    fwrite(&entry.value, sizeof(uint32_t), 1, f_cno);
                    fwrite(&entry.mask, sizeof(uint32_t), 1, f_cno);
                }
                bytes += 2LL * sizeof(uint32_t) +
                         static_cast<long long>(entries.size()) * 2LL * sizeof(uint32_t);
            }

            current_pos += 3LL * sizeof(uint32_t);
            for (uint32_t entry_count : partition_entry_counts) {
                current_pos += 2LL * sizeof(uint32_t) +
                               static_cast<long long>(entry_count) * 2LL * sizeof(uint32_t);
            }
            bytes = current_pos;
        }
        cno_offsets[u + 1] = current_pos;
    }

    finish_index_file(f_cno, "CNO.bin");

    FILE* f_off = fopen((index_dir + "/cno_offsets.bin").c_str(), "wb");
    if (!f_off) {
        throw runtime_error("Cannot open cno_offsets.bin for writing");
    }
    fwrite(cno_offsets.data(), sizeof(long long), n + 2, f_off);
    finish_index_file(f_off, "cno_offsets.bin");

    const double build_ms =
        chrono::duration<double, milli>(chrono::steady_clock::now() - build_start).count();
    printf("===== Common-neighbor-count sub-index (DLS^cn, CNO.bin) =====\n");
    printf("undirected edges: %zu\n", edges.size());
    printf("triangles:        %llu\n", static_cast<unsigned long long>(triangle_count));
    printf("CNO.bin:          %lld bytes (%.4f MB)\n", bytes, bytes / (1024.0 * 1024.0));
    printf("offsets:          %lld bytes (%.4f MB)\n\n",
           static_cast<long long>(n + 2) * sizeof(long long),
           static_cast<double>((n + 2) * sizeof(long long)) / (1024.0 * 1024.0));
    printf("[DLS^cn] partitions=%llu label_sets=%llu subsets=%llu time_ms=%.4f\n",
           static_cast<unsigned long long>(total_partitions),
           static_cast<unsigned long long>(total_entries),
           static_cast<unsigned long long>(total_subsets), build_ms);
}

void Graph::query_degree_index(int label_set_mask, double& query_time) {
    FILE* f_nei = fopen((index_dir + "/NEI.bin").c_str(), "rb");
    if (!f_nei) {
        perror("NEI.bin open failed");
        return;
    }

    for (ui u = 1; u <= n; ++u) {
        uint32_t partition_count = 0;
        fread(&partition_count, sizeof(uint32_t), 1, f_nei);

        struct LabelPartition {
            uint32_t mask;
            vector<IndexEntry> entries;
        };

        vector<LabelPartition> partitions(partition_count);
        for (LabelPartition& partition : partitions) {
            uint32_t entry_count = 0;
            fread(&partition.mask, sizeof(uint32_t), 1, f_nei);
            fread(&entry_count, sizeof(uint32_t), 1, f_nei);
            partition.entries.resize(entry_count);
            for (IndexEntry& entry : partition.entries) {
                fread(&entry.value, sizeof(uint32_t), 1, f_nei);
                fread(&entry.mask, sizeof(uint32_t), 1, f_nei);
            }
        }

        auto t0 = chrono::high_resolution_clock::now();
        const uint32_t query_mask = static_cast<uint32_t>(label_set_mask);
        uint32_t ordinary_degree = 0;
        for (const LabelPartition& partition : partitions) {
            const uint32_t overlap = query_mask & partition.mask;
            if (overlap == 0 || partition.entries.empty())
                continue;
            if (overlap == partition.mask) {
                ordinary_degree += partition.entries.front().value;
            } else {
                ordinary_degree += lookup_value(partition.entries, query_mask);
            }
        }

        // Active vertices use closed-neighborhood counts; isolated ones stay zero.
        if (ordinary_degree != 0) {
            closed_degree[u] = static_cast<int>(ordinary_degree) + 1;
        }

        query_time +=
            chrono::duration<double, milli>(chrono::high_resolution_clock::now() - t0).count();
    }

    fclose(f_nei);
}

void Graph::query_common_neighbor_index(float eps, int label_set_mask, vector<pair<ui, ui>>& edges,
                                        double& query_time) {
    FILE* f_off = fopen((index_dir + "/cno_offsets.bin").c_str(), "rb");
    if (!f_off) {
        perror("cno_offsets.bin open failed");
        return;
    }
    vector<long long> cno_offsets(n + 2);
    fread(cno_offsets.data(), sizeof(long long), n + 2, f_off);
    fclose(f_off);

    FILE* f_cno = fopen((index_dir + "/CNO.bin").c_str(), "rb");
    if (!f_cno) {
        perror("CNO.bin open failed");
        return;
    }
    const uint32_t query_mask = static_cast<uint32_t>(label_set_mask);
    const double eps_sq = static_cast<double>(eps) * eps;

    for (ui u = 1; u <= n; ++u) {
        if (closed_degree[u] == 0)
            continue;
        const long long st = cno_offsets[u];
        const long long ed = cno_offsets[u + 1];
        if (st == ed)
            continue;
        fseek(f_cno, st, SEEK_SET);
        const size_t block_len = static_cast<size_t>(ed - st);
        vector<char> block(block_len);
        fread(block.data(), 1, block_len, f_cno);

        auto t0 = chrono::high_resolution_clock::now();
        const char* ptr = block.data();
        const char* end = ptr + block.size();
        while (ptr < end) {
            uint32_t v = 0;
            uint32_t edge_mask = 0;
            uint32_t partition_count = 0;

            memcpy(&v, ptr, sizeof(uint32_t));
            ptr += sizeof(uint32_t);
            memcpy(&edge_mask, ptr, sizeof(uint32_t));
            ptr += sizeof(uint32_t);
            memcpy(&partition_count, ptr, sizeof(uint32_t));
            ptr += sizeof(uint32_t);

            struct LabelPartition {
                uint32_t mask;
                const char* entry_ptr;
                uint32_t entry_count;
            };

            vector<LabelPartition> partitions;
            partitions.reserve(partition_count);
            for (uint32_t c = 0; c < partition_count; ++c) {
                LabelPartition partition{};
                memcpy(&partition.mask, ptr, sizeof(uint32_t));
                ptr += sizeof(uint32_t);
                memcpy(&partition.entry_count, ptr, sizeof(uint32_t));
                ptr += sizeof(uint32_t);
                partition.entry_ptr = ptr;
                ptr += static_cast<size_t>(partition.entry_count) * 2u * sizeof(uint32_t);
                partitions.push_back(partition);
            }

            bool similar = false;
            if ((edge_mask & query_mask) != 0 && closed_degree[v] != 0) {
                const double threshold = eps_sq * static_cast<double>(closed_degree[u]) *
                                         static_cast<double>(closed_degree[v]);

                // An active edge contributes both endpoints to the closed intersection.
                similar = (4.0 >= threshold - 1e-9);

                if (!similar) {
                    const uint32_t degree_upper =
                        static_cast<uint32_t>(min(closed_degree[u], closed_degree[v]));
                    if (static_cast<double>(degree_upper) * static_cast<double>(degree_upper) >=
                        threshold - 1e-9) {
                        uint32_t ordinary_common = 0;
                        for (const LabelPartition& partition : partitions) {
                            const uint32_t overlap = query_mask & partition.mask;
                            if (overlap == 0 || partition.entry_count == 0)
                                continue;
                            if (overlap == partition.mask) {
                                uint32_t value = 0;
                                memcpy(&value, partition.entry_ptr, sizeof(uint32_t));
                                ordinary_common += value;
                            } else {
                                const char* entry_ptr = partition.entry_ptr;
                                for (uint32_t i = 0; i < partition.entry_count; ++i) {
                                    uint32_t value = 0;
                                    memcpy(&value, entry_ptr, sizeof(uint32_t));
                                    entry_ptr += sizeof(uint32_t);
                                    uint32_t mask = 0;
                                    memcpy(&mask, entry_ptr, sizeof(uint32_t));
                                    entry_ptr += sizeof(uint32_t);
                                    if ((mask & ~query_mask) == 0) {
                                        ordinary_common += value;
                                        break;
                                    }
                                }
                            }
                        }
                        const uint32_t closed_common = ordinary_common + 2u;
                        similar = static_cast<double>(closed_common) *
                                      static_cast<double>(closed_common) >=
                                  threshold - 1e-9;
                    }
                }
            }

            if (similar) {
                edges.emplace_back(u, static_cast<ui>(v));
            }
        }

        query_time +=
            chrono::duration<double, milli>(chrono::high_resolution_clock::now() - t0).count();
    }

    fclose(f_cno);
}

void Graph::query_clusters(float eps, int mu, int label_set_mask) {
    FILE* f = open_file((graph_dir + "/" + graph_name).c_str(), "rb");
    if (!f) {
        cerr << "open error" << endl;
        return;
    }
    if (fscanf(f, "%u %u", &n, &max_label) != 2) {
        fclose(f);
        return;
    }
    fclose(f);

    // Query timing accumulates lookup, similarity evaluation, and clustering.
    reset_query_state();
    fill(closed_degree.begin(), closed_degree.end(), 0);
    double query_time = 0;

    query_degree_index(label_set_mask, query_time);

    vector<pair<ui, ui>> edges;
    query_common_neighbor_index(eps, label_set_mask, edges, query_time);

    auto cluster_start = chrono::high_resolution_clock::now();

    for (auto& edge : edges) {
        ui u = edge.first, v = edge.second;
        ++similar_degree[u];
        ++similar_degree[v];
    }

    for (ui u = 1; u <= n; ++u)
        if (similar_degree[u] >= mu - 1)
            is_core[u] = true;

    for (auto& e : edges)
        if (is_core[e.first] && is_core[e.second])
            union_set(e.first, e.second);

    for (ui u = 1; u <= n; ++u)
        if (is_core[u])
            node_clusters[u].push_back(find_set(u));

    for (auto& e : edges) {
        ui a = e.first, b = e.second;
        if (is_core[a] && !is_core[b])
            node_clusters[b].push_back(find_set(a));
        if (is_core[b] && !is_core[a])
            node_clusters[a].push_back(find_set(b));
    }

    for (ui u = 1; u <= n; ++u) {
        sort(node_clusters[u].begin(), node_clusters[u].end());
        auto last = unique(node_clusters[u].begin(), node_clusters[u].end());
        node_clusters[u].erase(last, node_clusters[u].end());
    }

    query_time +=
        chrono::duration<double, milli>(chrono::high_resolution_clock::now() - cluster_start)
            .count();

    cout << "[DLS-Query] Query time = " << query_time << " ms\n";
    write_query_result(eps, mu, label_set_mask, query_time);
}

void Graph::write_query_result(float eps, int mu, int label_set_mask, double time_cost) {
    std::string eps_str = std::to_string(eps);
    eps_str = eps_str.substr(0, eps_str.find('.') + 3);
    std::string out_filename = index_dir + "/" + eps_str + "-" + std::to_string(mu) + "-" +
                               std::to_string(label_set_mask) + ".txt";

    std::ofstream fout(out_filename);
    if (!fout.is_open())
        return;

    int core_cnt = 0;
    std::set<int> unique_clusters;
    for (ui u = 1; u <= n; ++u) {
        if (is_core[u]) {
            ++core_cnt;
            unique_clusters.insert(find_set(u));
        }
    }

    fout << "Parameters: eps=" << eps << ", mu=" << mu << ", labelset=" << label_set_mask << "\n";
    fout << "Time Cost: " << std::fixed << std::setprecision(4) << time_cost << "ms\n";
    fout << "Nodes: " << n << ", Cores: " << core_cnt << ", Clusters: " << unique_clusters.size()
         << "\n";
    fout << "----------------------------------------------\n";
    fout << "ClusterID\tNodeID\tIsCore\n";

    for (ui u = 1; u <= n; ++u) {
        if (node_clusters[u].empty())
            continue;

        for (int cid : node_clusters[u]) {
            fout << cid << "\t" << u << "\t" << (is_core[u] ? 1 : 0) << "\n";
        }
    }

    fout.close();
    printf("Result saved to: %s\n", out_filename.c_str());
}
