#!/usr/bin/env python3
"""
generate_evacuee_nodes.py - Generate evacuee starting nodes from MOSP path objectives.

Reads the path objectives file to find reachable destination nodes, then
randomly samples starting locations for each simulation iteration.

Each starting node produces 5 evacuees (hardcoded in simulate_evacuees.py),
so num_start_nodes = num_evacuees / 5.

Usage:
    python generate_evacuee_nodes.py \
        -p output/paths/path_objectives.txt \
        -e 100 -i 5
"""

import argparse
import os
import random


def extract_nodes_from_path_objectives(path_objectives_file):
    """
    Extract all destination node IDs from a path objectives file.

    Args:
        path_objectives_file: Path to the file.

    Returns:
        List of integer node IDs.
    """
    nodes = []
    with open(path_objectives_file, "r") as f:
        for line in f:
            if " Path:" in line:
                try:
                    node_id = int(line.split(" Path:")[0].strip().split()[0])
                    nodes.append(node_id)
                except (ValueError, IndexError):
                    continue
    return nodes


def generate_evacuee_start_nodes(nodes, num_evacuees, num_iterations, output_file):
    """
    Generate and write evacuee starting nodes for each iteration.

    Args:
        nodes: Available node IDs to sample from.
        num_evacuees: Total evacuees per iteration.
        num_iterations: Number of simulation iterations.
        output_file: Path to write evacuee_startNode.txt.
    """
    if not nodes:
        print("Error: No nodes available for evacuee starting points")
        return

    num_start_nodes = max(1, num_evacuees // 5)
    print(f"  Available nodes: {len(nodes)}")
    print(f"  Start nodes per iteration: {num_start_nodes}")

    with open(output_file, "w") as f:
        for itr in range(num_iterations):
            selected = random.sample(nodes, min(num_start_nodes, len(nodes)))
            f.write(f"itr = {itr}\n")
            f.write(f"evacuee_startNode = {selected}\n")

    print(f"  Wrote {output_file}")


def main():
    parser = argparse.ArgumentParser(
        description="Generate evacuee starting nodes from MOSP path objectives."
    )
    parser.add_argument("-p", "--path-objectives", required=True,
                        help="Path to path objectives file")
    parser.add_argument("-e", "--evacuees", type=int, default=100,
                        help="Number of evacuees per iteration (default: 100)")
    parser.add_argument("-i", "--iterations", type=int, default=5,
                        help="Number of iterations (default: 5)")
    parser.add_argument("-o", "--output", default="evacuee_startNode.txt",
                        help="Output file path (default: evacuee_startNode.txt)")
    args = parser.parse_args()

    if not os.path.exists(args.path_objectives):
        print(f"Error: File not found: {args.path_objectives}")
        return

    nodes = extract_nodes_from_path_objectives(args.path_objectives)
    if not nodes:
        print("Error: No valid nodes found in path objectives file")
        return

    generate_evacuee_start_nodes(nodes, args.evacuees, args.iterations, args.output)


if __name__ == "__main__":
    main()
