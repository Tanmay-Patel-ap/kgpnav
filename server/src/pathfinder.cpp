#define _USE_MATH_DEFINES
#include "pathfinder.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

using HeapItem = std::pair<double, int>;

static double haversine(double lat1, double lon1, double lat2, double lon2) {
    constexpr double R = 6371000.0;
    constexpr double deg2rad = M_PI / 180.0;
    double dlat = (lat2 - lat1) * deg2rad;
    double dlon = (lon2 - lon1) * deg2rad;
    double s1 = std::sin(dlat * 0.5);
    double s2 = std::sin(dlon * 0.5);
    double a = s1 * s1 + std::cos(lat1 * deg2rad) * std::cos(lat2 * deg2rad) * s2 * s2;
    return R * 2.0 * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
}

static double bearing(double lat1, double lon1, double lat2, double lon2) {
    constexpr double deg2rad = M_PI / 180.0;
    double dlon = (lon2 - lon1) * deg2rad;
    double rlat1 = lat1 * deg2rad;
    double rlat2 = lat2 * deg2rad;
    double y = std::sin(dlon) * std::cos(rlat2);
    double x = std::cos(rlat1) * std::sin(rlat2) - std::sin(rlat1) * std::cos(rlat2) * std::cos(dlon);
    return std::fmod(std::atan2(y, x) * (180.0 / M_PI) + 360.0, 360.0);
}

static double angleDiff(double a, double b) {
    double d = b - a;
    while (d > 180.0) d -= 360.0;
    while (d < -180.0) d += 360.0;
    return d;
}

int nearestNode(const Graph& graph, double lat, double lon) {
    int bestId = -1;
    double bestDist = std::numeric_limits<double>::infinity();
    for (const auto& node : graph.nodes) {
        double d = haversine(lat, lon, node.lat, node.lon);
        if (d < bestDist) {
            bestDist = d;
            bestId = node.node_id;
        }
    }
    return bestId;
}

RouteResult findRoute(const Graph& graph, int from_id, int to_id) {
    RouteResult res{false, 0.0, {}};
    auto fit = graph.idToIdx.find(from_id);
    auto tit = graph.idToIdx.find(to_id);
    if (fit == graph.idToIdx.end() || tit == graph.idToIdx.end()) return res;

    int src = fit->second;
    int dst = tit->second;
    if (src == dst) {
        return {true, 0.0, {from_id}};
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

    res.found = true;
    res.distance = dist[dst];
    for (int cur = dst; cur != -1; cur = prev[cur]) {
        res.node_ids.push_back(graph.nodes[cur].node_id);
    }
    std::reverse(res.node_ids.begin(), res.node_ids.end());
    return res;
}

std::vector<OutdoorStep> generateOutdoorSteps(
    const std::vector<int>& node_ids,
    const Graph& graph,
    const std::string& fromName,
    const std::string& toName,
    double toLat,
    double toLon)
{
    std::vector<OutdoorStep> steps;
    if (node_ids.size() < 2) return steps;

    struct EdgeInfo { double brg, dist; };
    std::vector<EdgeInfo> edges;
    edges.reserve(node_ids.size() - 1);

    int lastIdx = -1;
    for (size_t i = 0; i + 1 < node_ids.size(); ++i) {
        auto it1 = graph.idToIdx.find(node_ids[i]);
        auto it2 = graph.idToIdx.find(node_ids[i + 1]);
        if (it1 == graph.idToIdx.end() || it2 == graph.idToIdx.end()) continue;
        int u = it1->second;
        int v = it2->second;
        double d = 0.0;
        for (const auto& [nbr, w] : graph.adj[u]) {
            if (nbr == v) { d = w; break; }
        }
        edges.push_back({bearing(graph.nodes[u].lat, graph.nodes[u].lon, graph.nodes[v].lat, graph.nodes[v].lon), d});
        lastIdx = v;
    }

    if (edges.empty()) return steps;

    steps.push_back({"Start at " + fromName, 0.0});

    std::vector<double> segDist{edges[0].dist};
    std::vector<const char*> turns;

    for (size_t i = 1; i < edges.size(); ++i) {
        double diff = angleDiff(edges[i - 1].brg, edges[i].brg);
        if (std::abs(diff) > 25.0) {
            segDist.push_back(edges[i].dist);
            turns.push_back(diff > 0.0 ? "right" : "left");
        } else {
            segDist.back() += edges[i].dist;
        }
    }

    for (size_t i = 0; i < segDist.size(); ++i) {
        double d = std::round(segDist[i]);
        if (d > 0.0) {
            steps.push_back({"Walk " + std::to_string(static_cast<int>(d)) + "m", d});
        }
        if (i < turns.size()) {
            std::string dir = turns[i];
            steps.push_back({i == 0 ? "Take the " + dir + " road" : "Turn " + dir, 0.0});
        }
    }

    if ((toLat != 0.0 || toLon != 0.0) && lastIdx >= 0) {
        double toBrg = bearing(graph.nodes[lastIdx].lat, graph.nodes[lastIdx].lon, toLat, toLon);
        double diff = angleDiff(edges.back().brg, toBrg);
        const char* pos = std::abs(diff) < 30.0 ? "ahead" : (diff > 0.0 ? "on your right" : "on your left");
        steps.push_back({toName + " is " + pos, 0.0});
    }

    return steps;
}
