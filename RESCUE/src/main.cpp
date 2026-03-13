/**
 * @file main.cpp
 * @brief RESCUE framework entry point: CSV -> CSR -> MOSP -> Path Objectives.
 *
 * @details
 * This is the C++ entry point for the RESCUE wildfire evacuation routing
 * framework. It bridges RESCUE's CSV road network format to MOSPOpenMP's
 * core MOSP algorithms.
 *
 * Usage:
 *   Initial run:      ./rescue -g <csv> -s <source>
 *   Incremental run:   ./rescue -g <csv> -s <source> --incremental \
 *                        --del <del_edges.csv> --ins <ins_edges.csv>
 *
 * The program:
 *   1. Parses the road network CSV to extract edges and node mapping
 *   2. Writes CSR files for MOSPOpenMP
 *   3. Runs either initial or incremental MOSP
 *   4. Reconstructs path objectives from the combined SSSP tree
 *   5. Outputs path_objectives.txt for the Python simulation pipeline
 */

#include "rescueGraph.h"
#include "rescuePipeline.h"

#include <iostream>
#include <string>
#include <chrono>
#include <filesystem>

// ---------------------------------------------------------------------------
// Command line argument parsing
// ---------------------------------------------------------------------------
struct Args {
    std::string graphCSV;        ///< Path to road network CSV
    int sourceNode = 0;          ///< Source node (original ID)
    bool incremental = false;    ///< Whether to do incremental update
    std::string delCSV;          ///< Path to del_edges.csv (incremental)
    std::string insCSV;          ///< Path to ins_edges.csv (incremental)
    std::string workDir = "output"; ///< Working directory for outputs
    std::string pathOutput;      ///< Override for path objectives output path
};

static bool parseArgs(int argc, char **argv, Args &args) {
    for (int i = 1; i < argc; ++i) {
        std::string opt(argv[i]);
        if (opt == "-g" && i + 1 < argc) {
            args.graphCSV = argv[++i];
        } else if (opt == "-s" && i + 1 < argc) {
            args.sourceNode = std::stoi(argv[++i]);
        } else if (opt == "--incremental") {
            args.incremental = true;
        } else if (opt == "--del" && i + 1 < argc) {
            args.delCSV = argv[++i];
        } else if (opt == "--ins" && i + 1 < argc) {
            args.insCSV = argv[++i];
        } else if (opt == "--workdir" && i + 1 < argc) {
            args.workDir = argv[++i];
        } else if (opt == "--path-output" && i + 1 < argc) {
            args.pathOutput = argv[++i];
        } else {
            std::cerr << "Unknown option: " << opt << std::endl;
            return false;
        }
    }

    if (args.graphCSV.empty()) {
        std::cerr << "Usage: rescue -g <csv> -s <source> [--incremental --del <csv> --ins <csv>]"
                  << std::endl;
        return false;
    }

    // Strip quotes if present
    auto stripQuotes = [](std::string &s) {
        if (s.size() >= 2 && s.front() == '"' && s.back() == '"')
            s = s.substr(1, s.size() - 2);
    };
    stripQuotes(args.graphCSV);
    stripQuotes(args.delCSV);
    stripQuotes(args.insCSV);

    return true;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
int main(int argc, char **argv) {
    auto startTime = std::chrono::high_resolution_clock::now();

    // Parse command line
    Args args;
    if (!parseArgs(argc, argv, args)) return 1;

    std::cout << "========================================" << std::endl;
    std::cout << "  RESCUE Evacuation Routing Framework" << std::endl;
    std::cout << "  Mode: " << (args.incremental ? "Incremental" : "Initial") << std::endl;
    std::cout << "  Graph: " << args.graphCSV << std::endl;
    std::cout << "  Source: " << args.sourceNode << std::endl;
    std::cout << "========================================" << std::endl;

    // Step 1: Parse CSV road network
    std::cout << "\nStep 1: Parsing road network CSV..." << std::endl;
    RoadNetwork network;
    if (!parseRoadNetworkCSV(args.graphCSV, network)) return 1;

    // Validate source node exists
    auto srcIt = network.mapping.nodeToIdx.find(args.sourceNode);
    if (srcIt == network.mapping.nodeToIdx.end()) {
        std::cerr << "Error: Source node " << args.sourceNode
                  << " not found in graph" << std::endl;
        return 1;
    }
    int source = srcIt->second; // 0-indexed

    // Step 2: Write CSR and node mapping
    std::string csrPrefix = args.workDir + "/csr/graphCsr";
    std::string mappingPath = args.workDir + "/node_mapping.txt";

    std::cout << "\nStep 2: Writing CSR graph files..." << std::endl;
    std::filesystem::create_directories(args.workDir + "/csr");
    if (!writeCSRFromNetwork(network, csrPrefix)) return 1;
    if (!writeNodeMapping(network.mapping, mappingPath)) return 1;

    // Step 3: Run MOSP computation
    if (!args.incremental) {
        // Initial: Dijkstra for each objective + combined graph
        std::cout << "\nStep 3: Running initial MOSP computation..." << std::endl;
        if (!runInitialMOSP(csrPrefix, source, args.workDir)) return 1;
    } else {
        // Incremental: convert changes + update SOSP + combined graph
        if (args.delCSV.empty() || args.insCSV.empty()) {
            std::cerr << "Error: --incremental requires --del and --ins" << std::endl;
            return 1;
        }

        std::cout << "\nStep 3a: Converting edge changes to MOSP format..." << std::endl;
        std::string insertPath = args.workDir + "/changes/insert.txt";
        std::string deletePath = args.workDir + "/changes/delete.txt";
        if (!convertChangesToMOSPFormat(args.delCSV, args.insCSV,
                                        network.mapping, insertPath, deletePath)) {
            return 1;
        }

        std::cout << "\nStep 3b: Running incremental MOSP computation..." << std::endl;
        if (!runIncrementalMOSP(csrPrefix, insertPath, deletePath,
                                 source, args.workDir)) {
            return 1;
        }
    }

    // Step 4: Write path objectives
    std::string combinedTree = args.workDir + "/combined/SSSPTreeCsr.txt";
    std::string pathObjPath = args.pathOutput.empty()
        ? args.workDir + "/paths/path_objectives.txt"
        : args.pathOutput;

    std::cout << "\nStep 4: Writing path objectives..." << std::endl;
    if (!writePathObjectives(combinedTree, network, source, pathObjPath)) return 1;

    // Done
    auto endTime = std::chrono::high_resolution_clock::now();
    double elapsed = std::chrono::duration<double>(endTime - startTime).count();

    std::cout << "\n========================================" << std::endl;
    std::cout << "  RESCUE Complete" << std::endl;
    std::cout << "  Total time: " << elapsed << " seconds" << std::endl;
    std::cout << "  Path objectives: " << pathObjPath << std::endl;
    std::cout << "  Node mapping: " << mappingPath << std::endl;
    std::cout << "========================================" << std::endl;

    return 0;
}
