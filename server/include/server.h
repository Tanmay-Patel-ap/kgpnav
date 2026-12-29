#pragma once
#include "auth.h"
#include "buildings.h"
#include "graph.h"
#include "indoor.h"
#include <string>
#include <unordered_map>
#include <vector>

struct ServerConfig {
    std::string host = "0.0.0.0";
    int port = 8080;
    std::string usersPath = "server/data/users.json";
};

void runServer(
    const ServerConfig& config,
    const Graph& graph,
    const std::vector<Building>& buildings,
    const std::unordered_map<std::string, IndoorGraph>& indoorGraphs,
    std::vector<User>& users,
    std::unordered_map<std::string, Session>& sessions
);
