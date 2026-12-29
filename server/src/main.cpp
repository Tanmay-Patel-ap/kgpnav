#include "auth.h"
#include "buildings.h"
#include "graph.h"
#include "indoor.h"
#include "server.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <unordered_map>
#include <vector>

static bool parsePort(const char* raw, int& out) {
    if (!raw) return false;
    char* end = nullptr;
    long p = std::strtol(raw, &end, 10);
    if (end == raw || *end != '\0' || p <= 0 || p > 65535) return false;
    out = static_cast<int>(p);
    return true;
}

int main(int argc, char* argv[]) {
    std::string dataDir = "server/data";
    int port = 8080;

    if (const char* envPort = std::getenv("PORT")) {
        if (!parsePort(envPort, port)) {
            std::cerr << "[main] Invalid PORT env: " << envPort << "\n";
        }
    }
    if (argc >= 2 && !parsePort(argv[1], port)) {
        std::cerr << "[main] Invalid port: " << argv[1] << "\n";
    }
    if (argc >= 3) dataDir = argv[2];

    std::string graphPath = dataDir + "/outdoor/campus_graph.json";
    std::string buildingsPath = dataDir + "/outdoor/campus_buildings.json";
    std::string usersPath = dataDir + "/users.json";

    Graph graph;
    if (!loadGraph(graphPath, graph)) return 1;

    std::vector<Building> buildings;
    if (!loadBuildings(buildingsPath, buildings)) return 1;

    std::unordered_map<std::string, IndoorGraph> indoorGraphs;
    loadAllIndoorGraphs(dataDir + "/indoor", indoorGraphs);

    std::vector<User> users;
    if (!loadUsers(usersPath, users)) users.clear();

    std::unordered_map<std::string, Session> sessions;
    ServerConfig config{"0.0.0.0", port, usersPath};
    runServer(config, graph, buildings, indoorGraphs, users, sessions);
    return 0;
}
