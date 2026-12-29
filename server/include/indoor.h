#pragma once
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

struct IndoorNode {
    std::string id;
    std::string name;
    std::string type;
    std::string block;
    int blockIdx;
    int floor;
};

struct IndoorEdge {
    std::string from;
    std::string to;
    double weight;
    std::string type;
};

struct IndoorConnection {
    std::string type;
    int fromLevel;
    std::string fromNode;
    int toLevel;
    std::string toNode;
    double weight;
};

struct IndoorBlockInfo {
    std::string name;
    int floors;
};

struct IndoorGraph {
    int id = 0;
    std::string prefix;
    std::string name;
    std::vector<IndoorBlockInfo> blocks;
    int totalRooms = 0;
    int entranceIdx = -1;
    std::vector<IndoorNode> nodes;
    std::unordered_map<std::string, int> nodeIndex;
    std::vector<IndoorEdge> edges;
    std::vector<IndoorConnection> connections;
    std::vector<std::vector<std::pair<int, double>>> adj;
};

struct IndoorNavStep {
    std::string text;
    double distance;
};

struct IndoorRouteResult {
    bool found;
    double distance;
    std::vector<std::string> nodeIds;
    std::vector<IndoorNavStep> steps;
};

bool loadAllIndoorGraphs(
    const std::string& directory,
    std::unordered_map<std::string, IndoorGraph>& out
);

IndoorRouteResult navigateIndoors(
    const IndoorGraph& graph,
    const std::string& fromId,
    const std::string& toId
);
