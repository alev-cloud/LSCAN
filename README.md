# LSCAN

LSCAN performs label-constrained structural clustering on edge-labeled graphs.
It builds DLS-Index with **DLS-Constr\*** and answers clustering queries with
**DLS-Query**.

DLS-Constr\* partitions local labels, processes label subsets in increasing
cardinality, and prunes strict supersets once a subset reaches its partition's
maximum count. The index stores minimal label sets and their counts in the
degree and common-neighbor-count sub-indexes.

## Build

Requirements: Linux, GNU Make, and a GCC compiler with C++17 support.

```bash
make -C src
```

## Input format

```text
n label_count
u v label
...
```

Vertices are numbered from `1` to `n`; labels are numbered from `1` to
`label_count`. Each row represents an undirected edge with one label. For a multi-label edge, provide one row per label.
Repeated vertex pairs are merged by taking the union of their labels;
self-loops are ignored.

## Construct the index

```bash
./src/lscan /path/to/graph-directory graph.txt 1 0
```

The index is written to the graph directory:

- `NEI.bin`: degree sub-index ($\mathcal{DLS}^{\mathrm{de}}$).
- `CNO.bin`: common-neighbor-count sub-index ($\mathcal{DLS}^{\mathrm{cn}}$).
- `cno_offsets.bin`: offsets for source-vertex blocks in `CNO.bin`.

To use a separate index directory, create it and pass it as the final argument:

```bash
mkdir -p /path/to/index-directory
./src/lscan /path/to/graph-directory graph.txt 1 0 /path/to/index-directory
```

## Run a query

```bash
printf '0.65 3 1_3_4\n' | ./src/lscan /path/to/graph-directory graph.txt 0 1
```

The query input is `epsilon mu labels`. Separate label IDs with underscores.
The example uses `epsilon = 0.65`, `mu = 3`, and the label set `{1, 3, 4}`.
The two `0`/`1` arguments enable index construction and querying, respectively.
If the index is stored separately, append the same index directory:

```bash
printf '0.65 3 1_3_4\n' | ./src/lscan /path/to/graph-directory graph.txt 0 1 /path/to/index-directory
```

Results are saved beside the index as `epsilon-mu-mask.txt`. Label `i` occupies
bit `i - 1` in the mask. Each result contains the query parameters, measured
query time, cluster memberships, and core-vertex flags.

## Source files

- `src/Graph.cpp`, `src/Graph.h`: partition-based index construction and queries.
- `src/main.cpp`: command-line entry point.
- `src/Utility.cpp`, `src/Utility.h`: shared declarations and file opening.

## Datasets

The six graph datasets are available in the [LSCAN Datasets release](https://github.com/alev-cloud/LSCAN/releases/tag/datasets).

| Dataset | Download |
| --- | --- |
| DBLP | [L12_dblp.txt.gz](https://github.com/alev-cloud/LSCAN/releases/download/datasets/L12_dblp.txt.gz) |
| ML | [L11_ML.txt.gz](https://github.com/alev-cloud/LSCAN/releases/download/datasets/L11_ML.txt.gz) |
| YouTube | [L12_youtube.txt.gz](https://github.com/alev-cloud/LSCAN/releases/download/datasets/L12_youtube.txt.gz) |
| S2 | [L12_S2.txt.gz](https://github.com/alev-cloud/LSCAN/releases/download/datasets/L12_S2.txt.gz) |
| Twitter | [L12_twitter.txt.gz](https://github.com/alev-cloud/LSCAN/releases/download/datasets/L12_twitter.txt.gz) |
| Orkut | [L12_orkut.txt.gz](https://github.com/alev-cloud/LSCAN/releases/download/datasets/L12_orkut.txt.gz) |

Download [SHA256SUMS](https://github.com/alev-cloud/LSCAN/releases/download/datasets/SHA256SUMS)
to verify the archives. For example:

```bash
sha256sum --ignore-missing -c SHA256SUMS
gzip -dk L12_dblp.txt.gz
```
