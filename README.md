# LSCAN

LSCAN performs label-constrained structural clustering on edge-labeled graphs.
The implementation builds DLS-Index and performs clustering queries.

## Build

Requirements: Linux, GNU Make, and a GCC compiler with C++17 support.

```bash
make -C src
```

## Input format

The graph is stored as a text file:

```text
n label_count
u v label
...
```

Vertices are numbered from `1` to `n`. Labels are numbered from `1` to
`label_count`. Each row represents an undirected edge with one label.
For an edge with multiple labels, provide one row per label. Repeated edge
pairs are merged by taking the union of their labels; self-loops are ignored.

## Build the index

```bash
./src/lscan /path/to/graph-directory graph.txt 1 0
```

The index is written to the graph directory:

- `NEI.bin`: degree sub-index ($\mathcal{DLS}^{\mathrm{de}}$).
- `CNO.bin`: common-neighbor-count sub-index ($\mathcal{DLS}^{\mathrm{cn}}$).
- `cno_offsets.bin`: offsets for source-vertex blocks in `CNO.bin`.

## Run a query

```bash
printf '0.65 3 1_3_4\n' | ./src/lscan /path/to/graph-directory graph.txt 0 1
```

The query input is `epsilon mu labels`. Separate label IDs with underscores.
The example uses `epsilon = 0.65`, `mu = 3`, and the label set `{1, 3, 4}`.
The final two command-line arguments enable index construction and querying,
respectively (`1` enables the operation; `0` disables it).

Query results are saved in the graph directory as `epsilon-mu-mask.txt`.
The mask encodes label `i` at bit `i - 1`. Each result includes the query
parameters, measured query time, cluster memberships, and core-vertex flags.

## Source files

- `src/Graph.cpp`, `src/Graph.h`: partition-based index construction and queries.
- `src/main.cpp`: command-line entry point.
- `src/Utility.cpp`, `src/Utility.h`: shared declarations and file opening.
