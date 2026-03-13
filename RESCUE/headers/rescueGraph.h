#ifndef RESCUE_GRAPH_H
#define RESCUE_GRAPH_H

/**
 * @file rescueGraph.h
 * @brief Bridge layer: converts RESCUE CSV road network to MOSPOpenMP CSR format.
 *
 * @details
 * This module handles all format conversion between RESCUE's CSV-based
 * road network representation and MOSPOpenMP's CSR graph format.
 *
 * Key responsibilities:
 *   1. Parse RESCUE CSV (From_Node_ID, To_Node_ID, w1, w2, w3)
 *   2. Build node index mapping (original node IDs <-> 0-based indices)
 *   3. Write CSR files (RowPtr, ColInd, Values) for MOSPOpenMP
 *   4. Convert Python-generated change CSVs to MOSPOpenMP insert/delete format
 *   5. Reconstruct path objectives from combined SSSP tree output
 *
 * Weight scaling:
 *   RESCUE uses floating-point weights (double). MOSPOpenMP uses integer
 *   weights (long long). We scale by WEIGHT_SCALE = 1,000,000 and round.
 *   Path objective output converts back to original floating-point values.
 */

#include <string>
#include <vector>
#include <unordered_map>
#include <tuple>

/// Scale factor for converting double weights to integers for CSR storage.
/// MOSPOpenMP uses int (32-bit) for weights, so we use 1000 to keep
/// values within INT_MAX range while preserving 3 decimal places.
/// Multiply double by this, round to nearest integer for CSR storage.
/// Divide integer by this to recover original double for output.
constexpr long long WEIGHT_SCALE = 1000LL;

/**
 * @brief Bidirectional mapping between original node IDs and 0-based indices.
 */
struct NodeMapping {
    std::vector<int> idxToNode;                      ///< index -> original node ID
    std::unordered_map<int, int> nodeToIdx;           ///< original node ID -> index
    int numNodes = 0;
};

/**
 * @brief A single directed edge with 3 floating-point objective weights.
 */
struct RescueEdge {
    int from;       ///< Original source node ID
    int to;         ///< Original destination node ID
    double w1;      ///< Objective 1: distance
    double w2;      ///< Objective 2: fire risk
    double w3;      ///< Objective 3: congestion delay
};

/**
 * @brief Parsed road network from CSV.
 */
struct RoadNetwork {
    std::vector<RescueEdge> edges;
    NodeMapping mapping;
};

/**
 * @brief Parse a RESCUE road network CSV file.
 *
 * Expected CSV format (header + data rows):
 *   From_Node_ID, To_Node_ID, w1, w2, w3
 *
 * Builds node index mapping (sorted by original ID) and edge list.
 *
 * @param csvPath  Path to the CSV file.
 * @param network  Output: parsed edges and node mapping.
 * @return True on success, false on I/O error.
 */
bool parseRoadNetworkCSV(const std::string &csvPath, RoadNetwork &network);

/**
 * @brief Write a road network as CSR files for MOSPOpenMP.
 *
 * Produces three files:
 *   {prefix}RowPtr.txt  - Row pointer array (numNodes + 1 integers)
 *   {prefix}ColInd.txt  - Column index array (numEdges integers)
 *   {prefix}Values.txt  - Weight array (numEdges rows, 3 integers each)
 *
 * Weights are scaled: CSR_weight = round(double_weight * WEIGHT_SCALE).
 * Edges are sorted by (from_idx, to_idx) for CSR consistency.
 *
 * @param network  The parsed road network.
 * @param prefix   Output file prefix (e.g., "output/csr/graphCsr").
 * @return True on success.
 */
bool writeCSRFromNetwork(const RoadNetwork &network, const std::string &prefix);

/**
 * @brief Convert Python-generated edge change CSVs to MOSPOpenMP format.
 *
 * Reads del_edges.csv and ins_edges.csv (CSV with header From_Node_ID,To_Node_ID,w1,w2,w3),
 * maps node IDs to 0-based indices, scales weights, and writes:
 *   insertPath: "u v w1 w2 w3" (0-indexed, integer weights)
 *   deletePath: "u v" (0-indexed)
 *
 * @param delCSV      Path to del_edges.csv from Python simulation.
 * @param insCSV      Path to ins_edges.csv from Python simulation.
 * @param mapping     Node index mapping.
 * @param insertPath  Output path for insert.txt.
 * @param deletePath  Output path for delete.txt.
 * @return True on success.
 */
bool convertChangesToMOSPFormat(const std::string &delCSV,
                                const std::string &insCSV,
                                const NodeMapping &mapping,
                                const std::string &insertPath,
                                const std::string &deletePath);

/**
 * @brief Write node mapping file (original_id compressed_index).
 *
 * @param mapping  The node mapping.
 * @param path     Output file path.
 * @return True on success.
 */
bool writeNodeMapping(const NodeMapping &mapping, const std::string &path);

/**
 * @brief Read a previously saved node mapping file.
 *
 * @param path     Input file path.
 * @param mapping  Output: reconstructed node mapping.
 * @return True on success.
 */
bool readNodeMapping(const std::string &path, NodeMapping &mapping);

/**
 * @brief Reconstruct path objectives from a combined SSSP tree.
 *
 * Reads the combined tree file (vertex parent format from parallelCombinedGraph),
 * traces paths from source to each reachable vertex, then looks up per-edge
 * (w1, w2, w3) weights from the original CSV data to compute cumulative
 * objectives along each path.
 *
 * Output format (compatible with RESCUE Python scripts):
 *   DestID Path: node1 node2 node3 ...
 *   DestID cumDist: (cum_w1,cum_w2,cum_w3)(cum_w1,cum_w2,cum_w3)...
 *
 * @param treePath    Path to combined SSSP tree file.
 * @param network     The parsed road network (for edge weights and mapping).
 * @param source      Source vertex (0-indexed).
 * @param outputPath  Path to write path_objectives.txt.
 * @return True on success.
 */
bool writePathObjectives(const std::string &treePath,
                         const RoadNetwork &network,
                         int source,
                         const std::string &outputPath);

#endif // RESCUE_GRAPH_H
