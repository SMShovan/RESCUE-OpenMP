"""
simulate_evacuees.py - Evacuee simulation with fire risk and traffic delay estimation.

This is the core RESCUE simulation script. For each iteration it:
  1. Estimates updated fire risk (EFRF) using Rate of Spread model
  2. Loads/creates evacuees and simulates their movement
  3. Estimates traffic delay using the BPR (Bureau of Public Roads) model
  4. Outputs edge changes (ins_edges.csv, del_edges.csv) for MOSP re-computation

Reference: RESCUE paper, Section 2 (System Model and Problem Formulation).

Usage:
    python simulate_evacuees.py \
        -z fire_zones.csv \
        -w road_network.csv \
        -f traffic_flow.csv \
        -p path_objectives.txt \
        -e 100 -i 1 \
        -o output/iterations/1
"""

import argparse
import os
import copy
import pickle
import csv
from collections import defaultdict

import pandas as pd

from evacuee import Evacuee
from helpers import parse_path_file, get_evacuee_start_nodes

# Reproducible results
import random
random.seed(123)


def parse_arguments():
    """Parse command line arguments."""
    parser = argparse.ArgumentParser(
        description="RESCUE evacuee simulation with fire risk and traffic delay estimation."
    )
    parser.add_argument("-z", "--zone-file", required=True,
                        help="Fire probability zone CSV file")
    parser.add_argument("-w", "--edge-weight-file", required=True,
                        help="Edge weights CSV file (road network)")
    parser.add_argument("-f", "--traffic-flow-file", required=True,
                        help="Traffic flow CSV file")
    parser.add_argument("-p", "--path-file", required=True,
                        help="Path objectives file from MOSP")
    parser.add_argument("-e", "--evacuees-number", type=int, required=True,
                        help="Total number of evacuees")
    parser.add_argument("-i", "--iteration-number", type=int, required=True,
                        help="Current iteration number (1-indexed)")
    parser.add_argument("-o", "--output-dir", required=True,
                        help="Output directory for edge changes and results")
    return parser.parse_args()


def estimate_fire_risk(edge_df, node_df, current_time, checkpoint_time=0):
    """
    Estimate updated fire risk for each edge using EFRF model.

    Uses the stochastic fire probability update from RESCUE Equation 4:
        P_l(e) = 1 - (1 - P_checkpoint(e))^(gamma * delta_t)

    Args:
        edge_df: DataFrame with edge weights (modified in place).
        node_df: DataFrame with node fire probabilities and zones.
        current_time: Current simulation time (minutes).
        checkpoint_time: Time of last macro update (default 0).

    Returns:
        Set of changed edge tuples (from_id, to_id).
    """
    gamma = 0.1  # fire probability growth rate (tunable)
    delta_t = current_time - checkpoint_time

    threshold = node_df["fire_prob"].median()
    node_prob_map = dict(zip(node_df["node_id"], node_df["fire_prob"]))

    # Update node probabilities over time
    updated_probs = {
        node: 1 - (1 - prob) ** (gamma * delta_t)
        for node, prob in node_prob_map.items()
    }

    changed_edges = set()
    for idx, row in edge_df.iterrows():
        u, v = row["From_Node_ID"], row["To_Node_ID"]
        w1 = row["w1"]

        p1 = updated_probs.get(u, 0.0)
        p2 = updated_probs.get(v, 0.0)
        p_edge = (p1 + p2) / 2
        w2_updated = p_edge * w1

        if p_edge > threshold:
            edge_df.loc[idx, "w2"] = w2_updated
            changed_edges.add((u, v))

    return changed_edges


def simulate_traffic(evacuees, active_evacuees, edges_with_traffic,
                     traffic_df, edge_df, changed_edges):
    """
    Estimate traffic delay using the BPR (Bureau of Public Roads) model.

    BPR function (RESCUE Equation 3):
        tau(f_e) = t_ff * (1 + lambda * (f_e / c_e)^beta')

    Args:
        evacuees: All evacuees (active + finished).
        active_evacuees: Currently moving evacuees.
        edges_with_traffic: Set of edges with evacuee traffic.
        traffic_df: DataFrame with baseline traffic flow data.
        edge_df: DataFrame with edge weights (modified in place).
        changed_edges: Set of changed edges (updated in place).
    """
    alpha_bpr, beta_bpr = 0.5, 1.8  # BPR parameters from RESCUE paper

    # Count evacuees per edge
    edge_traffic = defaultdict(int)
    for evac in active_evacuees:
        edge = evac.current_edge()
        if edge:
            edge_traffic[edge] += 1
            edges_with_traffic.add(edge)
            changed_edges.add(edge)

    # Apply BPR delay model
    for (u, v) in edges_with_traffic:
        subset = traffic_df[
            (traffic_df["From_Node_ID"] == u) & (traffic_df["To_Node_ID"] == v)
        ]
        if subset.empty:
            continue
        t_ff = float(subset["Tff"].iloc[0])
        flow = float(subset["Flow"].iloc[0]) + edge_traffic[(u, v)]
        capacity = float(subset["Capacity"].iloc[0])
        if capacity <= 0:
            capacity = 1.0

        w3_updated = t_ff * (1 + alpha_bpr * (flow / capacity) ** beta_bpr)
        edge_df.loc[
            (edge_df["From_Node_ID"] == u) & (edge_df["To_Node_ID"] == v), "w3"
        ] = w3_updated


def main():
    args = parse_arguments()

    # Create output directory
    os.makedirs(args.output_dir, exist_ok=True)

    # Simulation parameters
    evacuees_num = args.evacuees_number
    itr = args.iteration_number
    itr_span = 2  # minutes per iteration
    current_time = itr * itr_span
    print(f"Running iteration {itr} (time = {current_time} min)")

    # Read input files
    node_df = pd.read_csv(args.zone_file)
    edge_df = pd.read_csv(args.edge_weight_file)
    traffic_df = pd.read_csv(args.traffic_flow_file)
    path_map, cum_map = parse_path_file(args.path_file)

    # Deep copy edge weights for comparison
    edge_df_updated = copy.deepcopy(edge_df)

    # Phase 1: Estimate fire risk (EFRF)
    changed_edges = estimate_fire_risk(edge_df_updated, node_df, current_time)

    # Phase 2: Load evacuees from previous iteration
    evacuees = []
    if itr > 1:
        prev_dir = args.output_dir.replace(f"iteration{itr}", f"iteration{itr - 1}")
        prev_file = os.path.join(prev_dir, "evacuees_list.pkl")
        if os.path.exists(prev_file):
            with open(prev_file, "rb") as f:
                evacuees = pickle.load(f)

    # Add new evacuees for this iteration
    car_counter = len(evacuees)
    start_nodes = get_evacuee_start_nodes(
        iteration=itr - 1, filename="evacuee_startNode.txt"
    )

    for key in start_nodes:
        if key not in path_map or key not in cum_map:
            continue
        path, cum = path_map[key], cum_map[key]
        for _ in range(5):  # 5 evacuees per starting location
            evacuees.append(
                Evacuee(
                    eid=f"car_{car_counter + 1}",
                    starting_time=(itr - 1) * itr_span,
                    path=path,
                    cum=cum,
                )
            )
            car_counter += 1

    # Save evacuees state
    with open(os.path.join(args.output_dir, "evacuees_list.pkl"), "wb") as f:
        pickle.dump(evacuees, f)

    # Phase 3: Simulate movement and estimate traffic delay
    active_evacuees = [e for e in evacuees if not e.finished]
    for evac in active_evacuees:
        evac.move(current_time=current_time)

    edges_with_traffic = set()
    simulate_traffic(
        evacuees, active_evacuees, edges_with_traffic,
        traffic_df, edge_df_updated, changed_edges
    )

    # Phase 4: Detect edge changes and output
    merged1 = edge_df_updated.merge(edge_df, how="outer", indicator=True)
    ins_edges = merged1[merged1["_merge"] == "right_only"].drop(columns=["_merge"])

    merged2 = edge_df.merge(edge_df_updated, how="outer", indicator=True)
    del_edges = merged2[merged2["_merge"] == "right_only"].drop(columns=["_merge"])

    # Write output files
    edge_df_updated.to_csv(
        os.path.join(args.output_dir, "updated_graph.csv"), index=False
    )
    ins_edges.to_csv(
        os.path.join(args.output_dir, "ins_edges.csv"), index=False
    )
    del_edges.to_csv(
        os.path.join(args.output_dir, "del_edges.csv"), index=False
    )

    print(f"  Changed edges: {len(changed_edges)}")
    print(f"  Active evacuees: {len(active_evacuees)}")

    # Phase 5: Write final results at last iteration
    if itr == 4:
        results_file = os.path.join(
            args.output_dir, f"results_{evacuees_num}_{itr}.csv"
        )
        with open(results_file, "w", newline="") as csvfile:
            writer = csv.writer(csvfile)
            writer.writerow(["eid", "total_dist_to_cover", "total_risk", "total_delay"])
            for e in evacuees:
                writer.writerow(
                    [e.eid, e.total_dist_to_cover, e.total_risk, e.total_delay]
                )
        print(f"  Results written to {results_file}")


if __name__ == "__main__":
    main()
