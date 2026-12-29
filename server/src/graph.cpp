#include "graph.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>

using json = nlohmann::json;

bool loadGraph(const std::string& path, Graph& graph) {
    std::ifstream f(path);
    if (!f.is_open()) {
        std::cerr << "[graph] Cannot open: " << path << "\n";
        return false;
    }

    json j;
    try {
        f >> j;
    } catch (const json::exception& e) {
        std::cerr << "[graph] Parse error: " << e.what() << "\n";
        return false;
    }

    if (!j.contains("nodes") || !j["nodes"].is_array() ||
        !j.contains("edges") || !j["edges"].is_array()) {
        std::cerr << "[graph] Invalid graph schema\n";
        return false;
    }

    graph.nodes.clear();
    graph.edges.clear();
    graph.idToIdx.clear();
    graph.nodes.reserve(j["nodes"].size());
    graph.edges.reserve(j["edges"].size());

    for (const auto& n : j["nodes"]) {
        if (!n.is_object()) continue;
        try {
            Node node{
                n.at("node_id"),
                n.at("lat"),
                n.at("lon"),
                n.value("x", 0.0),
                n.value("y", 0.0)
            };
            graph.idToIdx[node.node_id] = static_cast<int>(graph.nodes.size());
            graph.nodes.push_back(node);
        } catch (const json::exception& e) {
            std::cerr << "[graph] Bad node: " << e.what() << "\n";
        }
    }

    graph.adj.assign(graph.nodes.size(), {});

    for (const auto& e : j["edges"]) {
        if (!e.is_object()) continue;
        try {
            Edge edge{
                e.at("from"),
                e.at("to"),
                e.value("length", 1.0)
            };
            auto fit = graph.idToIdx.find(edge.from);
            auto tit = graph.idToIdx.find(edge.to);
            if (fit == graph.idToIdx.end() || tit == graph.idToIdx.end() || edge.length <= 0.0) {
                continue;
            }
            graph.edges.push_back(edge);
            graph.adj[fit->second].push_back({tit->second, edge.length});
            graph.adj[tit->second].push_back({fit->second, edge.length});
        } catch (const json::exception& e) {
            std::cerr << "[graph] Bad edge: " << e.what() << "\n";
        }
    }

    std::cout << "[graph] " << graph.nodes.size() << " nodes, " << graph.edges.size() << " edges\n";
    return true;
}
