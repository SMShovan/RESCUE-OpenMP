#ifndef RESCUE_PIPELINE_H
#define RESCUE_PIPELINE_H

/**
 * @file rescuePipeline.h
 * @brief MOSP pipeline orchestration using MOSPOpenMP modules.
 *
 * @details
 * Provides high-level functions that wire together MOSPOpenMP's core
 * algorithms (Dijkstra, parallelSOSPUpdate, parallelCombinedGraph) to
 * implement the RESCUE framework's MOSP computation.
 *
 * Two modes of operation:
 *   1. Initial MOSP: Run Dijkstra for each objective, then combine trees.
 *   2. Incremental MOSP: Apply edge changes, update SOSP per objective,
 *      then recompute combined graph.
 */

#include <string>
#include <vector>

/// Number of objectives in the RESCUE framework (distance, risk, delay).
constexpr int RESCUE_K = 3;

/**
 * @brief Run initial MOSP computation from scratch.
 *
 * For each of K objectives:
 *   1. Run Dijkstra on the CSR graph to get distances + SSSP tree
 * Then:
 *   2. Run parallelCombinedGraph on K trees to get combined shortest paths
 *
 * @param csrPrefix   Prefix for CSR graph files (e.g., "output/csr/graphCsr").
 * @param source      Source vertex (0-indexed).
 * @param workDir     Working directory for intermediate files.
 * @return True on success.
 */
bool runInitialMOSP(const std::string &csrPrefix,
                    int source,
                    const std::string &workDir = "output");

/**
 * @brief Run incremental MOSP computation after graph changes.
 *
 * Steps:
 *   1. Update CSR graph with insertions/deletions (updateGraphCSR)
 *   2. For each of K objectives, run parallelSOSPUpdate
 *   3. Run parallelCombinedGraph on K updated trees
 *
 * @param originalCsrPrefix  Prefix for original CSR graph.
 * @param insertPath         Path to insert.txt (MOSP format).
 * @param deletePath         Path to delete.txt (MOSP format).
 * @param source             Source vertex (0-indexed).
 * @param workDir            Working directory for intermediate files.
 * @return True on success.
 */
bool runIncrementalMOSP(const std::string &originalCsrPrefix,
                        const std::string &insertPath,
                        const std::string &deletePath,
                        int source,
                        const std::string &workDir = "output");

#endif // RESCUE_PIPELINE_H
