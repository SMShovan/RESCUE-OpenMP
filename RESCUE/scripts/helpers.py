"""
helpers.py - Utility functions for the RESCUE evacuation pipeline.

Provides:
  - parse_path_file(): Parse MOSP path objectives output into path/distance dicts.
  - get_evacuee_start_nodes(): Read evacuee starting nodes for a given iteration.
"""

import re
import json


def get_evacuee_start_nodes(iteration, filename="evacuee_startNode.txt"):
    """
    Read evacuee starting nodes for a specific iteration.

    The file format is pairs of lines:
        itr = 0
        evacuee_startNode = [10, 15, 20, 5]
        itr = 1
        evacuee_startNode = [8, 18, 12, 6]

    Args:
        iteration: The iteration number (0-indexed) to retrieve.
        filename: Path to the evacuee_startNode.txt file.

    Returns:
        List of starting node IDs for the given iteration.
    """
    evacuees_by_iter = {}

    with open(filename, "r") as f:
        lines = f.readlines()
        for i in range(0, len(lines), 2):
            if i + 1 >= len(lines):
                break
            itr_line = lines[i].strip()
            evac_line = lines[i + 1].strip()

            # Extract iteration number
            itr = int(itr_line.split("=")[1].strip())

            # Parse the list safely using json (avoids eval() security risk)
            node_list_str = evac_line.split("=")[1].strip()
            evac_nodes = json.loads(node_list_str)
            evacuees_by_iter[itr] = evac_nodes

    return evacuees_by_iter[iteration]


def parse_path_file(path_txt):
    """
    Parse MOSP path objectives file into path and cumulative distance dicts.

    Expected file format (pairs of lines):
        DestID Path: node1 node2 node3 ...
        DestID cumDist: (cum_w1,cum_w2,cum_w3)(cum_w1,cum_w2,cum_w3)...

    Args:
        path_txt: Path to the path objectives file.

    Returns:
        Tuple of (path_blocks, dist_blocks) where:
          - path_blocks: dict {dest_node_id: [node_id, node_id, ...]}
          - dist_blocks: dict {dest_node_id: [(w1,w2,w3), (w1,w2,w3), ...]}
    """
    with open(path_txt, "r") as f:
        lines = f.readlines()

    path_blocks, dist_blocks = {}, {}

    i = 0
    while i < len(lines):
        line = lines[i].strip()
        if "Path:" in line:
            try:
                key_str = line.split("Path:")[0].strip()
                key = int(key_str.split()[0])
            except (ValueError, IndexError):
                i += 1
                continue

            # Extract path node IDs
            path_str = line.split("Path:", 1)[1].strip()
            path = [int(x) for x in re.findall(r"\d+", path_str)]

            # Next line: cumulative distances
            cum = []
            if i + 1 < len(lines) and "cumDist:" in lines[i + 1]:
                dist_str = lines[i + 1].split("cumDist:", 1)[1].strip()
                tuple_groups = re.findall(r"\(([^)]*)\)", dist_str)
                for grp in tuple_groups:
                    nums = [
                        float(x)
                        for x in re.findall(
                            r"[-+]?\d*\.?\d+(?:[eE][-+]?\d+)?", grp
                        )
                    ]
                    if len(nums) >= 3:
                        cum.append((nums[0], nums[1], nums[2]))

            if path and cum:
                path_blocks[key] = path
                dist_blocks[key] = cum

            i += 2
        else:
            i += 1

    return path_blocks, dist_blocks
