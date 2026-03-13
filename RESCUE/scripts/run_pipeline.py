#!/usr/bin/env python3
"""
run_pipeline.py - Master orchestrator for the RESCUE evacuation framework.

Runs the full RESCUE pipeline:
  Step 1: Initial MOSP computation (C++ binary using MOSPOpenMP)
  Step 2: Generate evacuee starting nodes
  Iterations 1-4: Evacuee simulation + incremental MOSP updates

This script is city-agnostic: configure via command line arguments.

Usage:
    cd data/San_Francisco
    python ../../scripts/run_pipeline.py \
        --city San_Francisco \
        --graph road_network.csv \
        --zones fire_zones.csv \
        --traffic traffic_flow.csv \
        --source 0 \
        --evacuees 100 \
        --iterations 4
"""

import argparse
import os
import shutil
import subprocess
import sys
import time


def run_command(cmd, description, cwd=None):
    """Run a shell command and report success/failure."""
    print(f"\n  >> {description}")
    print(f"     Command: {cmd}")
    try:
        result = subprocess.run(
            cmd, shell=True, capture_output=True, text=True, cwd=cwd or "."
        )
        if result.returncode == 0:
            if result.stdout.strip():
                for line in result.stdout.strip().split("\n"):
                    print(f"     {line}")
            print(f"  >> {description} - OK")
            return True
        else:
            print(f"  >> {description} - FAILED")
            if result.stderr.strip():
                for line in result.stderr.strip().split("\n"):
                    print(f"     ERROR: {line}")
            return False
    except Exception as e:
        print(f"  >> {description} - EXCEPTION: {e}")
        return False


def find_rescue_binary():
    """Locate the rescue binary (searches common locations)."""
    candidates = [
        "../../bin/rescue",
        "../bin/rescue",
        "bin/rescue",
    ]
    for path in candidates:
        if os.path.isfile(path) and os.access(path, os.X_OK):
            return path
    return None


def find_scripts_dir():
    """Locate the scripts directory."""
    candidates = [
        "../../scripts",
        "../scripts",
        "scripts",
    ]
    for path in candidates:
        if os.path.isdir(path):
            return path
    return None


def main():
    parser = argparse.ArgumentParser(
        description="RESCUE evacuation pipeline orchestrator."
    )
    parser.add_argument("--city", default="San_Francisco",
                        help="City name (default: San_Francisco)")
    parser.add_argument("--graph", default="road_network.csv",
                        help="Road network CSV file")
    parser.add_argument("--zones", default="fire_zones.csv",
                        help="Fire probability zone CSV file")
    parser.add_argument("--traffic", default="traffic_flow.csv",
                        help="Traffic flow CSV file")
    parser.add_argument("--source", type=int, default=0,
                        help="Source node ID (default: 0)")
    parser.add_argument("--evacuees", type=int, default=100,
                        help="Number of evacuees (default: 100)")
    parser.add_argument("--iterations", type=int, default=4,
                        help="Number of simulation iterations (default: 4)")
    parser.add_argument("--workdir", default="output",
                        help="Working directory for outputs (default: output)")
    args = parser.parse_args()

    rescue_bin = find_rescue_binary()
    scripts_dir = find_scripts_dir()
    python_cmd = sys.executable  # Use current Python interpreter

    if not rescue_bin:
        print("ERROR: Could not find rescue binary. Run 'make' first.")
        return False
    if not scripts_dir:
        print("ERROR: Could not find scripts directory.")
        return False

    print("=" * 60)
    print(f"  RESCUE Pipeline - {args.city}")
    print(f"  Graph: {args.graph}")
    print(f"  Source: {args.source}")
    print(f"  Evacuees: {args.evacuees}")
    print(f"  Iterations: {args.iterations}")
    print("=" * 60)

    start_time = time.time()
    workdir = args.workdir

    # Create directories
    for d in ["paths", "iterations", "backup", "csr", "trees", "combined", "changes"]:
        os.makedirs(os.path.join(workdir, d), exist_ok=True)

    # ---------------------------------------------------------------
    # Step 1: Initial MOSP computation
    # ---------------------------------------------------------------
    cmd = f'{rescue_bin} -g "{args.graph}" -s {args.source} --workdir {workdir}'
    if not run_command(cmd, "Step 1: Initial MOSP Computation"):
        print("FATAL: Step 1 failed")
        return False

    path_obj = os.path.join(workdir, "paths/path_objectives.txt")

    # ---------------------------------------------------------------
    # Step 2: Generate evacuee starting nodes
    # ---------------------------------------------------------------
    num_itr_gen = args.iterations + 1  # extra iterations for safety
    cmd = (
        f'{python_cmd} {scripts_dir}/generate_evacuee_nodes.py '
        f'-p "{path_obj}" -e {args.evacuees} -i {num_itr_gen}'
    )
    if not run_command(cmd, "Step 2: Generate Evacuee Starting Nodes"):
        return False

    # Backup initial paths
    backup_path = os.path.join(workdir, "backup/path_objectives_initial.txt")
    shutil.copy2(path_obj, backup_path)
    print(f"  Backed up initial paths to {backup_path}")

    # ---------------------------------------------------------------
    # Iterations 1-N: Evacuee simulation + incremental MOSP
    # ---------------------------------------------------------------
    for itr in range(1, args.iterations + 1):
        print(f"\n{'='*20} ITERATION {itr} {'='*20}")

        itr_dir = os.path.join(workdir, f"iterations/{itr}")
        os.makedirs(itr_dir, exist_ok=True)

        # Run evacuee simulation
        cmd = (
            f'{python_cmd} {scripts_dir}/simulate_evacuees.py '
            f'-z "{args.zones}" -w "{args.graph}" -f "{args.traffic}" '
            f'-p "{path_obj}" '
            f'-e {args.evacuees} -i {itr} -o "{itr_dir}"'
        )
        if not run_command(cmd, f"Iteration {itr}: Evacuee Simulation"):
            return False

        # Update graph and regenerate paths (except last iteration)
        if itr < args.iterations:
            del_file = os.path.join(itr_dir, "del_edges.csv")
            ins_file = os.path.join(itr_dir, "ins_edges.csv")

            if not (os.path.exists(del_file) and os.path.exists(ins_file)):
                print(f"  ERROR: Missing edge change files for iteration {itr}")
                return False

            # Run incremental MOSP
            cmd = (
                f'{rescue_bin} -g "{args.graph}" -s {args.source} '
                f'--incremental --del "{del_file}" --ins "{ins_file}" '
                f'--workdir {workdir}'
            )
            if not run_command(cmd, f"Iteration {itr}: Incremental MOSP"):
                return False

            # Save iteration-specific path objectives snapshot
            snapshot = os.path.join(workdir, f"paths/path_objectives_iteration{itr}.txt")
            shutil.copy2(path_obj, snapshot)
            print(f"  Saved path snapshot: {snapshot}")

    # ---------------------------------------------------------------
    # Summary
    # ---------------------------------------------------------------
    elapsed = time.time() - start_time
    print(f"\n{'='*60}")
    print(f"  RESCUE Pipeline Complete - {args.city}")
    print(f"  Total time: {elapsed:.1f} seconds")
    print(f"  Outputs: {workdir}/")
    print(f"  Results: {workdir}/iterations/{args.iterations}/")
    print(f"{'='*60}")

    return True


if __name__ == "__main__":
    success = main()
    sys.exit(0 if success else 1)
