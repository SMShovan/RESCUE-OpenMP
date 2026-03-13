/**
 * @file rescueGraph.cpp
 * @brief Bridge layer implementation: CSV <-> CSR format conversion.
 *
 * Converts between RESCUE's CSV road network format and MOSPOpenMP's CSR
 * graph format. Handles weight scaling (double -> long long) and node ID
 * mapping (original IDs -> 0-based compressed indices).
 */

#include "rescueGraph.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <set>
#include <map>
#include <cmath>
#include <iomanip>
#include <filesystem>

// ---------------------------------------------------------------------------
// parseRoadNetworkCSV
// ---------------------------------------------------------------------------
bool parseRoadNetworkCSV(const std::string &csvPath, RoadNetwork &network) {
    std::ifstream file(csvPath);
    if (!file.is_open()) {
        std::cerr << "Error: Could not open CSV file: " << csvPath << std::endl;
        return false;
    }

    // Skip header line
    std::string line;
    std::getline(file, line);

    // Collect unique node IDs (sorted set) and edges
    std::set<int> nodeSet;
    std::vector<RescueEdge> edges;

    while (std::getline(file, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string token;
        RescueEdge e;

        std::getline(ss, token, ','); e.from = static_cast<int>(std::stod(token));
        std::getline(ss, token, ','); e.to   = static_cast<int>(std::stod(token));
        std::getline(ss, token, ','); e.w1   = std::stod(token);
        std::getline(ss, token, ','); e.w2   = std::stod(token);
        std::getline(ss, token, ','); e.w3   = std::stod(token);

        edges.push_back(e);
        nodeSet.insert(e.from);
        nodeSet.insert(e.to);
    }
    file.close();

    // Build node mapping: sorted original IDs -> 0-based indices
    NodeMapping &m = network.mapping;
    m.numNodes = static_cast<int>(nodeSet.size());
    m.idxToNode.resize(m.numNodes);
    int idx = 0;
    for (int nodeId : nodeSet) {
        m.nodeToIdx[nodeId] = idx;
        m.idxToNode[idx] = nodeId;
        idx++;
    }

    network.edges = std::move(edges);
    std::cout << "  Parsed " << network.edges.size() << " edges, "
              << m.numNodes << " nodes from " << csvPath << std::endl;
    return true;
}

// ---------------------------------------------------------------------------
// writeCSRFromNetwork
// ---------------------------------------------------------------------------
bool writeCSRFromNetwork(const RoadNetwork &network, const std::string &prefix) {
    const NodeMapping &m = network.mapping;
    int n = m.numNodes;

    // Build sorted edge list (by from_idx, then to_idx)
    struct IndexedEdge {
        int from, to;
        long long w1, w2, w3;
    };
    std::vector<IndexedEdge> sortedEdges;
    sortedEdges.reserve(network.edges.size());

    for (const auto &e : network.edges) {
        auto itU = m.nodeToIdx.find(e.from);
        auto itV = m.nodeToIdx.find(e.to);
        if (itU == m.nodeToIdx.end() || itV == m.nodeToIdx.end()) continue;
        sortedEdges.push_back({
            itU->second, itV->second,
            std::llround(e.w1 * WEIGHT_SCALE),
            std::llround(e.w2 * WEIGHT_SCALE),
            std::llround(e.w3 * WEIGHT_SCALE)
        });
    }
    std::sort(sortedEdges.begin(), sortedEdges.end(),
              [](const IndexedEdge &a, const IndexedEdge &b) {
                  return a.from < b.from || (a.from == b.from && a.to < b.to);
              });

    // Ensure output directory exists
    std::string dir = prefix.substr(0, prefix.find_last_of('/'));
    if (!dir.empty()) std::filesystem::create_directories(dir);

    // Write RowPtr
    std::ofstream rowFile(prefix + "RowPtr.txt");
    if (!rowFile.is_open()) {
        std::cerr << "Error: Could not write " << prefix << "RowPtr.txt" << std::endl;
        return false;
    }
    int edgeIdx = 0;
    for (int i = 0; i < n; ++i) {
        rowFile << edgeIdx << "\n";
        while (edgeIdx < (int)sortedEdges.size() && sortedEdges[edgeIdx].from == i) {
            edgeIdx++;
        }
    }
    rowFile << edgeIdx << "\n"; // sentinel
    rowFile.close();

    // Write ColInd
    std::ofstream colFile(prefix + "ColInd.txt");
    if (!colFile.is_open()) return false;
    for (const auto &e : sortedEdges) {
        colFile << e.to << "\n";
    }
    colFile.close();

    // Write Values (3 objectives per edge, space-separated)
    std::ofstream valFile(prefix + "Values.txt");
    if (!valFile.is_open()) return false;
    for (const auto &e : sortedEdges) {
        valFile << e.w1 << " " << e.w2 << " " << e.w3 << "\n";
    }
    valFile.close();

    std::cout << "  Wrote CSR files: " << prefix << "{RowPtr,ColInd,Values}.txt"
              << " (" << n << " nodes, " << sortedEdges.size() << " edges)" << std::endl;
    return true;
}

// ---------------------------------------------------------------------------
// convertChangesToMOSPFormat
// ---------------------------------------------------------------------------
bool convertChangesToMOSPFormat(const std::string &delCSV,
                                const std::string &insCSV,
                                const NodeMapping &mapping,
                                const std::string &insertPath,
                                const std::string &deletePath) {
    // Ensure output directory
    std::string dir = insertPath.substr(0, insertPath.find_last_of('/'));
    if (!dir.empty()) std::filesystem::create_directories(dir);

    // Write deletions
    {
        std::ifstream fin(delCSV);
        std::ofstream fout(deletePath);
        if (!fout.is_open()) {
            std::cerr << "Error: Could not write " << deletePath << std::endl;
            return false;
        }
        std::string line;
        if (fin.is_open()) {
            std::getline(fin, line); // skip header
            while (std::getline(fin, line)) {
                if (line.empty()) continue;
                std::stringstream ss(line);
                std::string token;
                std::getline(ss, token, ',');
                int from = static_cast<int>(std::stod(token));
                std::getline(ss, token, ',');
                int to = static_cast<int>(std::stod(token));

                auto itU = mapping.nodeToIdx.find(from);
                auto itV = mapping.nodeToIdx.find(to);
                if (itU != mapping.nodeToIdx.end() && itV != mapping.nodeToIdx.end()) {
                    fout << itU->second << " " << itV->second << "\n";
                }
            }
        }
        fout.close();
    }

    // Write insertions
    {
        std::ifstream fin(insCSV);
        std::ofstream fout(insertPath);
        if (!fout.is_open()) {
            std::cerr << "Error: Could not write " << insertPath << std::endl;
            return false;
        }
        std::string line;
        if (fin.is_open()) {
            std::getline(fin, line); // skip header
            while (std::getline(fin, line)) {
                if (line.empty()) continue;
                std::stringstream ss(line);
                std::string token;
                std::getline(ss, token, ',');
                int from = static_cast<int>(std::stod(token));
                std::getline(ss, token, ',');
                int to = static_cast<int>(std::stod(token));
                std::getline(ss, token, ',');
                double w1 = std::stod(token);
                std::getline(ss, token, ',');
                double w2 = std::stod(token);
                std::getline(ss, token, ',');
                double w3 = std::stod(token);

                auto itU = mapping.nodeToIdx.find(from);
                auto itV = mapping.nodeToIdx.find(to);
                if (itU != mapping.nodeToIdx.end() && itV != mapping.nodeToIdx.end()) {
                    fout << itU->second << " " << itV->second << " "
                         << std::llround(w1 * WEIGHT_SCALE) << " "
                         << std::llround(w2 * WEIGHT_SCALE) << " "
                         << std::llround(w3 * WEIGHT_SCALE) << "\n";
                }
            }
        }
        fout.close();
    }

    std::cout << "  Converted edge changes to MOSP format" << std::endl;
    return true;
}

// ---------------------------------------------------------------------------
// writeNodeMapping / readNodeMapping
// ---------------------------------------------------------------------------
bool writeNodeMapping(const NodeMapping &mapping, const std::string &path) {
    std::string dir = path.substr(0, path.find_last_of('/'));
    if (!dir.empty()) std::filesystem::create_directories(dir);

    std::ofstream file(path);
    if (!file.is_open()) return false;
    for (int i = 0; i < mapping.numNodes; ++i) {
        file << mapping.idxToNode[i] << " " << i << "\n";
    }
    file.close();
    return true;
}

bool readNodeMapping(const std::string &path, NodeMapping &mapping) {
    std::ifstream file(path);
    if (!file.is_open()) return false;
    mapping.idxToNode.clear();
    mapping.nodeToIdx.clear();

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        int origId, idx;
        ss >> origId >> idx;
        if (idx >= (int)mapping.idxToNode.size()) {
            mapping.idxToNode.resize(idx + 1);
        }
        mapping.idxToNode[idx] = origId;
        mapping.nodeToIdx[origId] = idx;
    }
    mapping.numNodes = static_cast<int>(mapping.idxToNode.size());
    file.close();
    return true;
}

// ---------------------------------------------------------------------------
// writePathObjectives
// ---------------------------------------------------------------------------
bool writePathObjectives(const std::string &treePath,
                         const RoadNetwork &network,
                         int source,
                         const std::string &outputPath) {
    const NodeMapping &m = network.mapping;

    // Read parent array from combined tree file
    // Format: "vertexId parentId" per line
    std::vector<int> parent(m.numNodes, -1);
    {
        std::ifstream treeFile(treePath);
        if (!treeFile.is_open()) {
            std::cerr << "Error: Could not open tree file: " << treePath << std::endl;
            return false;
        }
        std::string line;
        while (std::getline(treeFile, line)) {
            if (line.empty()) continue;
            std::stringstream ss(line);
            int v, p;
            ss >> v >> p;
            if (v >= 0 && v < m.numNodes) {
                parent[v] = p;
            }
        }
        treeFile.close();
    }

    // Build edge weight lookup: (from_orig, to_orig) -> (w1, w2, w3)
    std::map<std::pair<int,int>, std::tuple<double,double,double>> edgeWeights;
    for (const auto &e : network.edges) {
        edgeWeights[{e.from, e.to}] = {e.w1, e.w2, e.w3};
    }

    // Ensure output directory
    std::string dir = outputPath.substr(0, outputPath.find_last_of('/'));
    if (!dir.empty()) std::filesystem::create_directories(dir);

    // Write path objectives
    std::ofstream out(outputPath);
    if (!out.is_open()) {
        std::cerr << "Error: Could not write " << outputPath << std::endl;
        return false;
    }
    out << std::fixed << std::setprecision(6);

    for (int dest = 0; dest < m.numNodes; ++dest) {
        if (dest == source) continue;

        // Trace path from dest back to source
        std::vector<int> pathIdx;
        int at = dest;
        bool reachable = true;
        while (at != -1 && at != source) {
            pathIdx.push_back(at);
            int p = parent[at];
            if (p == at || p < 0) {
                reachable = false;
                break;
            }
            at = p;
        }
        if (!reachable || at != source) continue;
        pathIdx.push_back(source);
        std::reverse(pathIdx.begin(), pathIdx.end());

        // Write path line: "DestOrigID Path: origNode1 origNode2 ..."
        int destOrig = m.idxToNode[dest];
        out << destOrig << " Path: ";
        for (int idx : pathIdx) {
            out << m.idxToNode[idx] << " ";
        }
        out << "\n";

        // Write cumulative distances line
        out << destOrig << " cumDist: ";
        double c1 = 0, c2 = 0, c3 = 0;
        for (size_t i = 0; i + 1 < pathIdx.size(); ++i) {
            int uOrig = m.idxToNode[pathIdx[i]];
            int vOrig = m.idxToNode[pathIdx[i + 1]];
            auto it = edgeWeights.find({uOrig, vOrig});
            if (it != edgeWeights.end()) {
                auto [w1, w2, w3] = it->second;
                c1 += w1; c2 += w2; c3 += w3;
                out << "(" << c1 << "," << c2 << "," << c3 << ")";
            }
        }
        out << "\n";
    }
    out.close();

    std::cout << "  Wrote path objectives to " << outputPath << std::endl;
    return true;
}
