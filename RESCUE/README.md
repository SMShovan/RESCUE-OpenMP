# RESCUE: Routing under Evolving Stochastic Congestion and Uncertain Spread in Wildfire Emergencies

A dynamic, risk-aware evacuation routing framework that models the road network as a time-varying weighted graph. RESCUE integrates fire risk forecasting, traffic congestion modeling, and multi-objective shortest path computation to generate real-time, Pareto-optimal evacuation routes.

**Reference:** Tammali et al., "RESCUE: Routing under Evolving Stochastic Congestion and Uncertain Spread in Wildfire Emergencies," ICDCN 2026.

## Architecture

RESCUE uses **MOSPOpenMP** as its core multi-objective shortest path engine:

```
RESCUE
  ├── C++ Core (src/)
  │   ├── main.cpp           → Entry point: CSV → CSR → MOSP → Path Objectives
  │   ├── rescueGraph.cpp    → Bridge layer: CSV ↔ CSR format conversion
  │   └── rescuePipeline.cpp → Orchestrates MOSPOpenMP modules
  │
  ├── Python Scripts (scripts/)
  │   ├── run_pipeline.py         → Master orchestrator
  │   ├── simulate_evacuees.py    → Fire risk (EFRF) + traffic delay (BPR) simulation
  │   ├── evacuee.py              → Beta-CDF velocity model for evacuee movement
  │   ├── helpers.py              → Path file parsing utilities
  │   └── generate_evacuee_nodes.py → Starting node selection
  │
  └── MOSPOpenMP (../headers/, ../src/)
      ├── Dijkstra           → Single-objective shortest paths (per objective)
      ├── parallelSOSPUpdate → Incremental SSSP updates after graph changes
      └── parallelCombinedGraph → Multi-tree consensus shortest paths
```

## Quick Start

### Build

```bash
cd RESCUE
make
```

This compiles the `rescue` binary in `bin/` and links against MOSPOpenMP modules from the parent directory.

### Run (San Francisco)

```bash
cd data/San_Francisco
python3 ../../scripts/run_pipeline.py \
    --city San_Francisco \
    --graph road_network.csv \
    --zones fire_zones.csv \
    --traffic traffic_flow.csv \
    --source 0 \
    --evacuees 100 \
    --iterations 4
```

### Run C++ Only (No Simulation)

```bash
# Initial MOSP
bin/rescue -g "data/San_Francisco/road_network.csv" -s 0

# Incremental update
bin/rescue -g "data/San_Francisco/road_network.csv" -s 0 \
    --incremental --del del_edges.csv --ins ins_edges.csv
```

## Pipeline Overview

### Two-Stage Framework (from Paper)

**Stage 1: Preprocessing** — Integrates fire risk, traffic congestion, and spatial distance to build a weighted graph and compute initial Pareto-optimal evacuation paths.

**Stage 2: Real-Time Routing** — Iteratively updates paths using macro-level recomputation (environmental shifts) and micro-level adjustments (localized risk/traffic changes).

### Execution Flow

```
Step 1: Initial MOSP Computation
  ├── Parse road network CSV → CSR format
  ├── Dijkstra for each objective (distance, risk, delay)
  └── parallelCombinedGraph → multi-objective shortest paths

Step 2: Generate Evacuee Starting Nodes
  └── Sample from reachable destinations in path objectives

Iterations 1-4:
  ├── Evacuee Simulation (Python)
  │   ├── Fire risk estimation (EFRF, Eq. 4)
  │   ├── Evacuee movement (Beta-CDF velocity, Eq. 5)
  │   └── Traffic delay (BPR model, Eq. 3)
  │
  └── Incremental MOSP (C++, iterations 1-3)
      ├── Convert edge changes → insert/delete format
      ├── parallelSOSPUpdate per objective
      └── parallelCombinedGraph → updated paths
```

## Project Structure

```
RESCUE/
├── headers/                  # C++ headers
│   ├── rescueGraph.h        # CSV↔CSR bridge layer
│   └── rescuePipeline.h     # MOSP orchestration
├── src/                      # C++ source
│   ├── main.cpp             # Entry point (~150 lines)
│   ├── rescueGraph.cpp      # Format conversion + path objectives
│   └── rescuePipeline.cpp   # Dijkstra + SOSP Update + Combined Graph
├── scripts/                  # Python simulation
│   ├── run_pipeline.py      # Master orchestrator
│   ├── simulate_evacuees.py # RESCUE simulation core
│   ├── evacuee.py           # Movement model
│   ├── helpers.py           # Utilities
│   ├── generate_evacuee_nodes.py
│   └── requirements.txt
├── data/                     # Input data (per city)
│   └── San_Francisco/
│       ├── road_network.csv
│       ├── fire_zones.csv
│       └── traffic_flow.csv
├── output/                   # Runtime output
├── bin/                      # Compiled binary
├── build/                    # Build artifacts
├── Makefile
├── README.md
└── REFACTORING_PLAN.md      # Detailed refactoring documentation
```

## Key Parameters

| Parameter | Value | Source | Description |
|-----------|-------|--------|-------------|
| K (objectives) | 3 | Framework | distance, fire risk, delay |
| gamma | 0.1 | Eq. 4 | Fire probability growth rate |
| alpha (BPR) | 0.5 | Eq. 3 | Traffic congestion sensitivity |
| beta' (BPR) | 1.8 | Eq. 3 | Traffic congestion nonlinearity |
| alpha (Beta) | 5 | Eq. 5 | Velocity distribution shape |
| beta (Beta) | 2 | Eq. 5 | Velocity distribution shape |
| WEIGHT_SCALE | 10^3 | Bridge | Double to integer weight scaling |

## Dependencies

**C++:** g++-15 (or compatible), C++17, OpenMP

**Python:** pandas, scipy (see `scripts/requirements.txt`)

```bash
pip install -r scripts/requirements.txt
```

## Relationship to MOSPOpenMP

RESCUE reuses the following MOSPOpenMP modules directly (no duplication):

- `Dijkstra.cpp` — Single-objective shortest path computation
- `parallelSOSPUpdate.cpp` — Incremental SSSP tree update with OpenMP
- `parallelCombinedGraph.cpp` — Multi-tree consensus shortest paths
- `updateGraphCSR.cpp` — CSR graph update with edge insertions/deletions
- `read.cpp` — CSR/MTX graph I/O

All MOSP logic lives in the parent MOSPOpenMP project. RESCUE only adds the CSV-CSR format bridge, RESCUE-specific simulation (fire risk, traffic, evacuees), and pipeline orchestration.

## Note on Placement

RESCUE is designed to live alongside MOSPOpenMP (i.e., inside the same parent folder). The Makefile uses `MOSP_DIR := ..` to reference MOSPOpenMP's headers and sources from the parent directory. If you need to relocate RESCUE, override this at build time:

```bash
make MOSP_DIR=/path/to/MOSPOpenMP
```

## Legacy Code

The original monolithic implementation is preserved in `project_legacy/` for reference. It contained an 839-line `OpenMP_MOSP.cpp` with its own Dijkstra, Bellman-Ford, incremental update, and consensus graph — all in a single file. See `REFACTORING_PLAN.md` for full details on what was replaced and why.
