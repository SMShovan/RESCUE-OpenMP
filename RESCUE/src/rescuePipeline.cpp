/**
 * @file rescuePipeline.cpp
 * @brief MOSP pipeline orchestration using MOSPOpenMP modules.
 *
 * Wires together Dijkstra, parallelSOSPUpdate, and parallelCombinedGraph
 * from the MOSPOpenMP library to implement RESCUE's multi-objective
 * shortest path computation.
 */

#include "rescuePipeline.h"
#include "dijkstra.h"
#include "parallelSOSPUpdate.h"
#include "parallelCombinedGraph.h"
#include "updateGraphCSR.h"

#include <iostream>
#include <filesystem>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Helper: build standard file paths
// ---------------------------------------------------------------------------
static std::string distPath(const std::string &workDir, int objIdx) {
    return workDir + "/trees/dist_w" + std::to_string(objIdx) + ".txt";
}

static std::string treePath(const std::string &workDir, int objIdx) {
    return workDir + "/trees/tree_w" + std::to_string(objIdx) + ".txt";
}

static std::string updatedDistPath(const std::string &workDir, int objIdx) {
    return workDir + "/trees/updated_dist_w" + std::to_string(objIdx) + ".txt";
}

static std::string updatedTreePath(const std::string &workDir, int objIdx) {
    return workDir + "/trees/updated_tree_w" + std::to_string(objIdx) + ".txt";
}

// ---------------------------------------------------------------------------
// runInitialMOSP
// ---------------------------------------------------------------------------
bool runInitialMOSP(const std::string &csrPrefix,
                    int source,
                    const std::string &workDir) {
    std::cout << "\n=== Initial MOSP Computation ===" << std::endl;

    // Ensure directories
    std::filesystem::create_directories(workDir + "/trees");
    std::filesystem::create_directories(workDir + "/combined");

    // Phase 1: Run Dijkstra for each of K objectives
    std::vector<std::string> treeInputPaths;
    for (int k = 0; k < RESCUE_K; ++k) {
        std::string dPath = distPath(workDir, k);
        std::string tPath = treePath(workDir, k);

        std::cout << "  Running Dijkstra for objective " << k << "..." << std::endl;
        if (!runDijkstraCSR(csrPrefix, k, source, dPath, tPath)) {
            std::cerr << "Error: Dijkstra failed for objective " << k << std::endl;
            return false;
        }
        treeInputPaths.push_back(tPath);
    }

    // Phase 2: Combine K trees into a single multi-objective shortest path
    std::string combinedWorkDir = workDir + "/combined";
    std::string combinedDistPath = combinedWorkDir + "/distancesCsr.txt";
    std::string combinedTreePath = combinedWorkDir + "/SSSPTreeCsr.txt";

    std::cout << "  Running parallelCombinedGraph (K=" << RESCUE_K << ")..." << std::endl;
    if (!parallelCombinedGraph(csrPrefix, treeInputPaths, RESCUE_K, source,
                                combinedWorkDir, combinedDistPath, combinedTreePath)) {
        std::cerr << "Error: parallelCombinedGraph failed" << std::endl;
        return false;
    }

    std::cout << "=== Initial MOSP Complete ===" << std::endl;
    return true;
}

// ---------------------------------------------------------------------------
// runIncrementalMOSP
// ---------------------------------------------------------------------------
bool runIncrementalMOSP(const std::string &originalCsrPrefix,
                        const std::string &insertPath,
                        const std::string &deletePath,
                        int source,
                        const std::string &workDir) {
    std::cout << "\n=== Incremental MOSP Computation ===" << std::endl;

    // Ensure directories
    std::filesystem::create_directories(workDir + "/trees");
    std::filesystem::create_directories(workDir + "/combined");
    std::filesystem::create_directories(workDir + "/csr");

    // Phase 1: Update CSR graph
    std::string updatedCsrPrefix = workDir + "/csr/updatedGraphCsr";
    std::cout << "  Updating CSR graph with edge changes..." << std::endl;
    if (!updateGraphCSR(originalCsrPrefix, updatedCsrPrefix,
                        insertPath, deletePath, true)) {
        std::cerr << "Error: updateGraphCSR failed" << std::endl;
        return false;
    }

    // Phase 2: Run parallelSOSPUpdate for each objective
    std::vector<std::string> updatedTreePaths;
    for (int k = 0; k < RESCUE_K; ++k) {
        std::string prevDist = distPath(workDir, k);
        std::string prevTree = treePath(workDir, k);
        std::string newDist = updatedDistPath(workDir, k);
        std::string newTree = updatedTreePath(workDir, k);

        std::cout << "  Running parallelSOSPUpdate for objective " << k << "..." << std::endl;
        if (!parallelSOSPUpdate(originalCsrPrefix, prevDist, prevTree,
                                 insertPath, deletePath, k, source,
                                 newDist, newTree)) {
            std::cerr << "Error: parallelSOSPUpdate failed for objective " << k << std::endl;
            return false;
        }
        updatedTreePaths.push_back(newTree);
    }

    // Phase 3: Combine K updated trees
    std::string combinedWorkDir = workDir + "/combined";
    std::string combinedDistPath = combinedWorkDir + "/distancesCsr.txt";
    std::string combinedTreePath = combinedWorkDir + "/SSSPTreeCsr.txt";

    std::cout << "  Running parallelCombinedGraph on updated trees..." << std::endl;
    if (!parallelCombinedGraph(updatedCsrPrefix, updatedTreePaths, RESCUE_K, source,
                                combinedWorkDir, combinedDistPath, combinedTreePath)) {
        std::cerr << "Error: parallelCombinedGraph failed on updated trees" << std::endl;
        return false;
    }

    // Phase 4: Rotate state — updated becomes the new "current" for next iteration
    // Copy updated distances/trees over the originals
    for (int k = 0; k < RESCUE_K; ++k) {
        std::filesystem::copy_file(updatedDistPath(workDir, k), distPath(workDir, k),
                                   std::filesystem::copy_options::overwrite_existing);
        std::filesystem::copy_file(updatedTreePath(workDir, k), treePath(workDir, k),
                                   std::filesystem::copy_options::overwrite_existing);
    }

    std::cout << "=== Incremental MOSP Complete ===" << std::endl;
    return true;
}
