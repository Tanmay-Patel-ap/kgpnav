#pragma once
#include "graph.h"
#include <string>
#include <vector>

struct RouteResult {
    bool found;
    double distance;
    std::vector<int> node_ids;
};

struct OutdoorStep {
    std::string instruction;
    double distance;
};

int nearestNode(const Graph& graph, double lat, double lon);
RouteResult findRoute(const Graph& graph, int from_id, int to_id);
std::vector<OutdoorStep> generateOutdoorSteps(
    const std::vector<int>& node_ids,
    const Graph& graph,
    const std::string& fromName,
    const std::string& toName,
    double toLat = 0.0,
    double toLon = 0.0
);
