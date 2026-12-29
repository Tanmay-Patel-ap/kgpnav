#pragma once
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

struct Node {
    int node_id;
    double lat;
    double lon;
    double x;
    double y;
};

struct Edge {
    int from;
    int to;
    double length;
};

struct Graph {
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    std::vector<std::vector<std::pair<int, double>>> adj;
    std::unordered_map<int, int> idToIdx;
};

bool loadGraph(const std::string& path, Graph& graph);
