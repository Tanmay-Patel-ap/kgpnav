#include "indoor.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <dirent.h>
#include <fstream>
#include <iostream>
#include <limits>
#include <queue>
#include <sys/stat.h>

using json = nlohmann::json;
using HeapItem = std::pair<double, int>;

static std::string trimWs(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    return s.substr(start);
}

static std::string formatFloor(int f) {
    return f == 0 ? "Ground Floor" : "Floor " + std::to_string(f);
}

static std::string formatBlockFloor(const IndoorNode& n) {
    return n.block + ", " + formatFloor(n.floor);
}

static double edgeWeight(const IndoorGraph& g, int u, int v) {
    for (const auto& [nbr, w] : g.adj[u]) {
        if (nbr == v) return w;
    }
    return 0.0;
}

bool loadAllIndoorGraphs(
    const std::string& directory,
    std::unordered_map<std::string, IndoorGraph>& out)
{
    struct stat st;
    if (stat(directory.c_str(), &st) != 0 || !(st.st_mode & S_IFDIR)) {
        std::cerr << "[indoor] Directory not found: " << directory << "\n";
        return false;
    }

    std::vector<std::string> files;
    if (DIR* dir = opendir(directory.c_str())) {
        while (struct dirent* entry = readdir(dir)) {
            std::string name(entry->d_name);
            if (name.size() > 11 && name.compare(name.size() - 11, 11, "_graph.json") == 0) {
                files.push_back(std::move(name));
            }
        }
        closedir(dir);
    }

    if (files.empty()) {
        std::cerr << "[indoor] No *_graph.json files in " << directory << "\n";
        return false;
    }

    for (const auto& fname : files) {
        std::ifstream f(directory + "/" + fname);
        if (!f.is_open()) continue;

        json j;
        try {
            f >> j;
        } catch (const json::exception& e) {
            std::cerr << "[indoor] Parse error in " << fname << ": " << e.what() << "\n";
            continue;
        }

        IndoorGraph g;
        g.id = j.value("id", 0);
        g.prefix = j.value("prefix", "");
        g.name = trimWs(j.value("name", ""));
        g.totalRooms = j.value("total_rooms", 0);
        if (g.prefix.empty()) continue;

        if (j.contains("blocks") && j["blocks"].is_array()) {
            for (const auto& b : j["blocks"]) {
                g.blocks.push_back({b.value("name", ""), b.value("floors", 0)});
            }
        }

        if (j.contains("nodes") && j["nodes"].is_array()) {
            g.nodes.reserve(j["nodes"].size());
            for (const auto& n : j["nodes"]) {
                try {
                    IndoorNode node{
                        n.at("id"),
                        trimWs(n.value("name", "")),
                        trimWs(n.value("type", "room")),
                        trimWs(n.value("block", "")),
                        n.value("blockIdx", 0),
                        n.value("floor", 0)
                    };
                    int idx = static_cast<int>(g.nodes.size());
                    if (g.entranceIdx < 0 && node.type == "entrance") g.entranceIdx = idx;
                    g.nodeIndex[node.id] = idx;
                    g.nodes.push_back(std::move(node));
                } catch (const json::exception& e) {
                    std::cerr << "[indoor] Bad node in " << fname << ": " << e.what() << "\n";
                }
            }
        }

        g.adj.assign(g.nodes.size(), {});

        if (j.contains("edges") && j["edges"].is_array()) {
            for (const auto& e : j["edges"]) {
                try {
                    IndoorEdge edge{
                        e.at("from"),
                        e.at("to"),
                        e.value("weight", 1.0),
                        "corridor"
                    };
                    auto fit = g.nodeIndex.find(edge.from);
                    auto tit = g.nodeIndex.find(edge.to);
                    if (fit == g.nodeIndex.end() || tit == g.nodeIndex.end() || edge.weight < 0.0) continue;

                    g.adj[fit->second].push_back({tit->second, edge.weight});
                    g.adj[tit->second].push_back({fit->second, edge.weight});
                    g.edges.push_back(std::move(edge));
                } catch (const json::exception& e) {
                    std::cerr << "[indoor] Bad edge in " << fname << ": " << e.what() << "\n";
                }
            }
        }

        bool hasConnections = j.contains("connections") && j["connections"].is_array();
        if (hasConnections) {
            for (const auto& c : j["connections"]) {
                try {
                    IndoorConnection con{
                        c.value("type", "staircase"),
                        c.value("fromLevel", 0),
                        c.at("fromNode"),
                        c.value("toLevel", 0),
                        c.at("toNode"),
                        c.value("weight", 1.0)
                    };
                    auto fit = g.nodeIndex.find(con.fromNode);
                    auto tit = g.nodeIndex.find(con.toNode);
                    if (fit == g.nodeIndex.end() || tit == g.nodeIndex.end() || con.weight < 0.0) continue;

                    g.adj[fit->second].push_back({tit->second, con.weight});
                    g.adj[tit->second].push_back({fit->second, con.weight});
                    g.connections.push_back(std::move(con));
                } catch (const json::exception& e) {
                    std::cerr << "[indoor] Bad connection in " << fname << ": " << e.what() << "\n";
                }
            }
        } else if (j.contains("edges") && j["edges"].is_array()) {
            for (const auto& e : j["edges"]) {
                try {
                    std::string etype = e.value("type", "");
                    if (etype != "staircase" && etype != "elevator") continue;
                    std::string fn = e.at("from");
                    std::string tn = e.at("to");
                    double w = e.value("weight", 1.0);
                    if (w < 0.0 || !g.nodeIndex.count(fn) || !g.nodeIndex.count(tn)) continue;
                    int fl = fn.size() >= 3 ? std::stoi(fn.substr(2, 1)) : 0;
                    int tl = tn.size() >= 3 ? std::stoi(tn.substr(2, 1)) : 0;
                    g.connections.push_back({etype, fl, fn, tl, tn, w});
                } catch (...) {}
            }
        }

        std::cout << "[indoor] " << g.prefix << ": " << g.nodes.size() << " nodes, "
                  << g.edges.size() << " edges, " << g.connections.size() << " connections\n";
        out[g.prefix] = std::move(g);
    }

    return !out.empty();
}

IndoorRouteResult navigateIndoors(
    const IndoorGraph& graph,
    const std::string& fromId,
    const std::string& toId)
{
    IndoorRouteResult res{false, 0.0, {}, {}};
    auto fit = graph.nodeIndex.find(fromId);
    auto tit = graph.nodeIndex.find(toId);
    if (fit == graph.nodeIndex.end() || tit == graph.nodeIndex.end()) return res;

    int src = fit->second;
    int dst = tit->second;
    if (src == dst) {
        return {true, 0.0, {fromId}, {{"Already at destination", 0.0}}};
    }

    const size_t n = graph.nodes.size();
    const double INF = std::numeric_limits<double>::infinity();
    std::vector<double> dist(n, INF);
    std::vector<int> prev(n, -1);
    std::priority_queue<HeapItem, std::vector<HeapItem>, std::greater<HeapItem>> pq;

    dist[src] = 0.0;
    pq.push({0.0, src});

    while (!pq.empty()) {
        auto [d, u] = pq.top();
        pq.pop();
        if (d > dist[u]) continue;
        if (u == dst) break;
        for (const auto& [v, w] : graph.adj[u]) {
            double nd = d + w;
            if (nd < dist[v]) {
                dist[v] = nd;
                prev[v] = u;
                pq.push({nd, v});
            }
        }
    }

    if (dist[dst] == INF) return res;

    std::vector<int> pathIdx;
    for (int cur = dst; cur != -1; cur = prev[cur]) pathIdx.push_back(cur);
    std::reverse(pathIdx.begin(), pathIdx.end());

    res.found = true;
    res.distance = dist[dst];
    res.nodeIds.reserve(pathIdx.size());
    for (int idx : pathIdx) res.nodeIds.push_back(graph.nodes[idx].id);

    auto sumWalk = [&](size_t a, size_t b) {
        double total = 0.0;
        for (size_t i = a + 1; i <= b; ++i) {
            total += edgeWeight(graph, pathIdx[i - 1], pathIdx[i]);
        }
        return total;
    };

    auto connType = [&](const std::string& a, const std::string& b) -> std::string {
        for (const auto& c : graph.connections) {
            if ((c.fromNode == a && c.toNode == b) || (c.fromNode == b && c.toNode == a)) {
                return c.type;
            }
        }
        return "staircase";
    };

    struct Transition {
        size_t pre = 0;
        size_t post = 0;
        double weight = 0.0;
        std::string kind;
    };
    std::vector<Transition> runs;

    for (size_t i = 1; i < pathIdx.size(); ++i) {
        const auto& n1 = graph.nodes[pathIdx[i - 1]];
        const auto& n2 = graph.nodes[pathIdx[i]];
        if (n1.blockIdx == n2.blockIdx && n1.floor == n2.floor) continue;
        double w = edgeWeight(graph, pathIdx[i - 1], pathIdx[i]);
        if (runs.empty() || runs.back().post != i - 1) {
            runs.push_back({i - 1, i, w, connType(n1.id, n2.id)});
        } else {
            runs.back().post = i;
            runs.back().weight += w;
        }
    }

    const auto& start = graph.nodes[pathIdx.front()];
    res.steps.push_back({"Start at " + start.name + " (" + formatBlockFloor(start) + ")", 0.0});

    size_t cur = 0;
    for (const auto& run : runs) {
        double wd = sumWalk(cur, run.pre);
        if (wd > 0.0) {
            const auto& pn = graph.nodes[pathIdx[run.pre]];
            res.steps.push_back({"Walk " + std::to_string(static_cast<int>(std::round(wd))) + "m → " + pn.name, wd});
        }

        const auto& pre = graph.nodes[pathIdx[run.pre]];
        const auto& post = graph.nodes[pathIdx[run.post]];
        bool floorChanged = pre.floor != post.floor;
        std::string label = (!floorChanged && pre.blockIdx != post.blockIdx) ? "corridor" : run.kind;
        std::string msg = floorChanged
            ? "Take " + label + " from " + formatFloor(pre.floor) + " to " + formatFloor(post.floor)
            : "Take " + label + " from " + pre.block + " to " + post.block;
        res.steps.push_back({std::move(msg), run.weight});

        if (run.post + 1 < pathIdx.size()) {
            res.steps.push_back({"You are near " + post.name, 0.0});
        }
        cur = run.post;
    }

    double fw = sumWalk(cur, pathIdx.size() - 1);
    const auto& dest = graph.nodes[pathIdx.back()];
    if (fw > 0.0) {
        res.steps.push_back({"Walk " + std::to_string(static_cast<int>(std::round(fw))) + "m → " + dest.name, fw});
    }
    if (pathIdx.size() > 1) {
        res.steps.push_back({"Arrive at " + dest.name + " (" + formatBlockFloor(dest) + ")", 0.0});
    }

    return res;
}
