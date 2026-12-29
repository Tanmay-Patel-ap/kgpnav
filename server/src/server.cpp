#include "server.h"
#include "pathfinder.h"
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <string>
#include <unordered_map>

using json = nlohmann::json;

static void setCORS(httplib::Response& res) {
    res.set_header("Access-Control-Allow-Origin", "*");
    res.set_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    res.set_header("Access-Control-Allow-Headers", "Authorization, Content-Type");
}

static void sendRawJson(httplib::Response& res, const std::string& payload, int status = 200) {
    setCORS(res);
    res.status = status;
    res.set_content(payload, "application/json");
}

static void sendJson(httplib::Response& res, const json& j, int status = 200) {
    sendRawJson(res, j.dump(), status);
}

static void sendError(httplib::Response& res, const std::string& msg, int status = 400) {
    sendJson(res, {{"error", msg}}, status);
}

static bool parseStrictInt(const std::string& s, int& out) {
    if (s.empty()) return false;
    errno = 0;
    char* end = nullptr;
    long val = std::strtol(s.c_str(), &end, 10);
    if (errno == ERANGE || end == s.c_str() || *end != '\0' || val < INT_MIN || val > INT_MAX) return false;
    out = static_cast<int>(val);
    return true;
}

static json buildingToJson(const Building& b) {
    return {
        {"id", b.building_id},
        {"name", b.name},
        {"lat", b.lat},
        {"lon", b.lon},
        {"nearest_node_id", b.nearest_node_id}
    };
}

static std::string extractToken(const httplib::Request& req) {
    auto it = req.headers.find("Authorization");
    if (it == req.headers.end()) return "";
    const std::string& val = it->second;
    return (val.size() > 7 && val.compare(0, 7, "Bearer ") == 0) ? val.substr(7) : "";
}

static bool requireAuth(
    const httplib::Request& req,
    std::unordered_map<std::string, Session>& sessions,
    std::mutex& authMutex,
    httplib::Response& res,
    std::string& username)
{
    std::string token = extractToken(req);
    bool valid = false;
    if (!token.empty()) {
        std::lock_guard<std::mutex> lock(authMutex);
        valid = validateToken(sessions, token, username);
    }
    if (!valid) {
        sendJson(res, {{"error", "Unauthorized"}}, 401);
        return false;
    }
    return true;
}

static bool computeOutdoorSegment(
    const Graph& graph,
    const Building& fromBld,
    const Building& toBld,
    RouteResult& outRoute,
    json& outPath,
    std::vector<OutdoorStep>& outSteps,
    std::string& err)
{
    int fromNode = fromBld.nearest_node_id >= 0 ? fromBld.nearest_node_id : nearestNode(graph, fromBld.lat, fromBld.lon);
    int toNode = toBld.nearest_node_id >= 0 ? toBld.nearest_node_id : nearestNode(graph, toBld.lat, toBld.lon);
    if (fromNode == -1) { err = "Origin has no reachable graph node"; return false; }
    if (toNode == -1) { err = "Destination has no reachable graph node"; return false; }

    outRoute = findRoute(graph, fromNode, toNode);
    if (!outRoute.found) { err = "No route found"; return false; }

    outPath = json::array();
    for (int nid : outRoute.node_ids) {
        auto it = graph.idToIdx.find(nid);
        if (it == graph.idToIdx.end()) continue;
        const auto& n = graph.nodes[it->second];
        outPath.push_back({{"lat", n.lat}, {"lon", n.lon}});
    }
    outSteps = generateOutdoorSteps(outRoute.node_ids, graph, fromBld.name, toBld.name, toBld.lat, toBld.lon);
    return true;
}

void runServer(
    const ServerConfig& config,
    const Graph& graph,
    const std::vector<Building>& buildings,
    const std::unordered_map<std::string, IndoorGraph>& indoorGraphs,
    std::vector<User>& users,
    std::unordered_map<std::string, Session>& sessions)
{
    std::unordered_map<int, const Building*> buildingById;
    buildingById.reserve(buildings.size());
    json buildingsArr = json::array();
    for (const auto& b : buildings) {
        buildingById[b.building_id] = &b;
        buildingsArr.push_back(buildingToJson(b));
    }
    const std::string buildingsPayload = buildingsArr.dump();

    std::string outdoorGraphPayload;
    if (!graph.nodes.empty()) {
        json nodesObj = json::object();
        for (const auto& n : graph.nodes) {
            nodesObj[std::to_string(n.node_id)] = {
                {"id", n.node_id},
                {"lat", n.lat},
                {"lon", n.lon},
                {"x", n.x},
                {"y", n.y}
            };
        }
        json edgesArr = json::array();
        for (const auto& e : graph.edges) {
            edgesArr.push_back({{"from", e.from}, {"to", e.to}, {"length", e.length}});
        }
        outdoorGraphPayload = json{{"nodes", nodesObj}, {"edges", edgesArr}}.dump();
    }

    std::unordered_map<int, const IndoorGraph*> indoorById;
    std::unordered_map<std::string, std::string> indoorGraphPayloads;
    json indoorListArr = json::array();
    for (const auto& [prefix, ig] : indoorGraphs) {
        indoorById[ig.id] = &ig;
        json blocksArr = json::array();
        for (const auto& b : ig.blocks) {
            blocksArr.push_back({{"name", b.name}, {"floors", b.floors}});
        }
        indoorListArr.push_back({
            {"id", ig.id},
            {"prefix", ig.prefix},
            {"name", ig.name},
            {"total_rooms", ig.totalRooms},
            {"blocks", blocksArr}
        });

        json nodesArr = json::array();
        for (const auto& n : ig.nodes) {
            nodesArr.push_back({
                {"id", n.id},
                {"name", n.name},
                {"type", n.type},
                {"block", n.block},
                {"blockIdx", n.blockIdx},
                {"floor", n.floor}
            });
        }
        indoorGraphPayloads[prefix] = json{
            {"prefix", ig.prefix},
            {"name", ig.name},
            {"blocks", blocksArr},
            {"nodes", nodesArr}
        }.dump();
    }
    const std::string indoorListPayload = indoorListArr.dump();

    httplib::Server svr;
    std::mutex authMutex;

    svr.set_pre_routing_handler([](const httplib::Request& req, httplib::Response& res) {
        if (req.method == "OPTIONS") {
            setCORS(res);
            res.status = 204;
            return httplib::Server::HandlerResponse::Handled;
        }
        return httplib::Server::HandlerResponse::Unhandled;
    });

    svr.Get("/buildings", [&](const httplib::Request&, httplib::Response& res) {
        sendRawJson(res, buildingsPayload);
    });

    svr.Get("/search", [&](const httplib::Request& req, httplib::Response& res) {
        if (!req.has_param("q")) { sendError(res, "Missing parameter: q"); return; }
        json arr = json::array();
        for (const auto& b : searchBuildings(buildings, req.get_param_value("q"))) {
            arr.push_back(buildingToJson(b));
        }
        sendJson(res, arr);
    });

    svr.Get("/route", [&](const httplib::Request& req, httplib::Response& res) {
        if (!req.has_param("from") || !req.has_param("to")) {
            sendError(res, "Missing parameters: from, to");
            return;
        }
        int fromId, toId;
        if (!parseStrictInt(req.get_param_value("from"), fromId) ||
            !parseStrictInt(req.get_param_value("to"), toId)) {
            sendError(res, "Parameters from/to must be integers");
            return;
        }
        auto fit = buildingById.find(fromId);
        auto tit = buildingById.find(toId);
        if (fit == buildingById.end()) { sendError(res, "Origin building not found", 404); return; }
        if (tit == buildingById.end()) { sendError(res, "Destination building not found", 404); return; }

        RouteResult route;
        json path;
        std::vector<OutdoorStep> outSteps;
        std::string err;
        if (!computeOutdoorSegment(graph, *fit->second, *tit->second, route, path, outSteps, err)) {
            sendError(res, err, 404);
            return;
        }

        json stepsArr = json::array();
        for (const auto& s : outSteps) {
            stepsArr.push_back({{"text", s.instruction}, {"distance", s.distance}});
        }
        sendJson(res, {{"path", path}, {"distance", route.distance}, {"steps", stepsArr}});
    });

    svr.Get("/outdoor/graph", [&](const httplib::Request&, httplib::Response& res) {
        if (outdoorGraphPayload.empty()) { sendError(res, "Graph not loaded", 503); return; }
        sendRawJson(res, outdoorGraphPayload);
    });

    svr.Post("/auth/register", [&](const httplib::Request& req, httplib::Response& res) {
        json body;
        try { body = json::parse(req.body); }
        catch (...) { sendError(res, "Invalid JSON body"); return; }

        if (!body.is_object() ||
            !body.contains("email") || !body["email"].is_string() ||
            !body.contains("username") || !body["username"].is_string() ||
            !body.contains("password") || !body["password"].is_string()) {
            sendError(res, "Missing or invalid parameters (email, username, password)");
            return;
        }

        std::string email = body["email"].get<std::string>();
        std::string username = body["username"].get<std::string>();
        std::string password = body["password"].get<std::string>();
        if (email.empty() || username.empty() || password.empty()) {
            sendError(res, "Missing parameters");
            return;
        }

        std::string err;
        int status = 400;
        std::string token = registerUser(users, sessions, authMutex, config.usersPath, email, username, password, err, status);
        if (token.empty()) { sendError(res, err, status); return; }
        sendJson(res, {{"token", token}, {"username", username}});
    });

    svr.Post("/auth/login", [&](const httplib::Request& req, httplib::Response& res) {
        json body;
        try { body = json::parse(req.body); }
        catch (...) { sendError(res, "Invalid JSON body"); return; }

        if (!body.is_object() ||
            !body.contains("login") || !body["login"].is_string() ||
            !body.contains("password") || !body["password"].is_string()) {
            sendError(res, "Missing or invalid parameters (login, password)");
            return;
        }

        std::string err, outUsername;
        std::string token = loginUser(
            users, authMutex, config.usersPath,
            body["login"].get<std::string>(), body["password"].get<std::string>(),
            sessions, outUsername, err
        );
        if (token.empty()) { sendError(res, err, 401); return; }
        sendJson(res, {{"token", token}, {"username", outUsername}});
    });

    svr.Get("/auth/validate", [&](const httplib::Request& req, httplib::Response& res) {
        std::string token = extractToken(req);
        std::string username;
        bool valid = false;
        if (!token.empty()) {
            std::lock_guard<std::mutex> lock(authMutex);
            valid = validateToken(sessions, token, username);
        }
        if (!valid) { sendJson(res, {{"valid", false}}, 401); return; }
        sendJson(res, {{"valid", true}, {"username", username}});
    });

    svr.Post("/auth/logout", [&](const httplib::Request& req, httplib::Response& res) {
        std::string token = extractToken(req);
        if (!token.empty()) {
            std::lock_guard<std::mutex> lock(authMutex);
            removeSession(sessions, token);
        }
        sendJson(res, {{"ok", true}});
    });

    svr.Get("/auth/me", [&](const httplib::Request& req, httplib::Response& res) {
        std::string username;
        if (!requireAuth(req, sessions, authMutex, res, username)) return;
        std::lock_guard<std::mutex> lock(authMutex);
        for (const auto& u : users) {
            if (u.username == username) {
                sendJson(res, {{"email", u.email}, {"username", u.username}});
                return;
            }
        }
        sendError(res, "User not found", 404);
    });

    svr.Get("/indoor", [&](const httplib::Request&, httplib::Response& res) {
        sendRawJson(res, indoorListPayload);
    });

    svr.Get("/indoor/graph", [&](const httplib::Request& req, httplib::Response& res) {
        std::string user;
        if (!requireAuth(req, sessions, authMutex, res, user)) return;
        if (!req.has_param("b")) { sendError(res, "Missing parameter: b"); return; }

        std::string prefix = req.get_param_value("b");
        auto it = indoorGraphPayloads.find(prefix);
        if (it == indoorGraphPayloads.end()) {
            sendError(res, "Building not found: " + prefix, 404);
            return;
        }
        sendRawJson(res, it->second);
    });

    svr.Get("/indoor/navigate", [&](const httplib::Request& req, httplib::Response& res) {
        std::string user;
        if (!requireAuth(req, sessions, authMutex, res, user)) return;
        if (!req.has_param("b") || !req.has_param("from") || !req.has_param("to")) {
            sendError(res, "Missing parameters: b, from, to");
            return;
        }

        std::string prefix = req.get_param_value("b");
        auto it = indoorGraphs.find(prefix);
        if (it == indoorGraphs.end()) {
            sendError(res, "Building not found: " + prefix, 404);
            return;
        }

        IndoorRouteResult route = navigateIndoors(it->second, req.get_param_value("from"), req.get_param_value("to"));
        if (!route.found) { sendError(res, "No route found", 404); return; }

        json stepsArr = json::array();
        for (const auto& s : route.steps) {
            stepsArr.push_back({{"text", s.text}, {"distance", s.distance}});
        }
        sendJson(res, {{"found", true}, {"distance", route.distance}, {"path", route.nodeIds}, {"steps", stepsArr}});
    });

    svr.Get("/combined-route", [&](const httplib::Request& req, httplib::Response& res) {
        std::string user;
        if (!requireAuth(req, sessions, authMutex, res, user)) return;
        if (!req.has_param("from_bld") || !req.has_param("to_bld")) {
            sendError(res, "Missing parameters: from_bld, to_bld");
            return;
        }

        int fromId, toId;
        if (!parseStrictInt(req.get_param_value("from_bld"), fromId) ||
            !parseStrictInt(req.get_param_value("to_bld"), toId)) {
            sendError(res, "Parameters from_bld/to_bld must be integers");
            return;
        }

        auto fit = buildingById.find(fromId);
        auto tit = buildingById.find(toId);
        if (fit == buildingById.end()) { sendError(res, "Origin building not found", 404); return; }
        if (tit == buildingById.end()) { sendError(res, "Destination building not found", 404); return; }

        const Building& fromBld = *fit->second;
        const Building& toBld = *tit->second;
        std::string fromRoom = req.get_param_value("from_room");
        std::string toRoom = req.get_param_value("to_room");

        auto entranceOf = [](const IndoorGraph& ig) -> std::string {
            return ig.entranceIdx >= 0 ? ig.nodes[ig.entranceIdx].id : "";
        };

        if (fromId == toId && (!fromRoom.empty() || !toRoom.empty())) {
            auto iit = indoorById.find(fromId);
            if (iit == indoorById.end()) {
                sendError(res, "No indoor map available for " + fromBld.name, 404);
                return;
            }
            const IndoorGraph& ig = *iit->second;
            std::string entrance = entranceOf(ig);
            std::string srcId = fromRoom.empty() ? entrance : fromRoom;
            std::string dstId = toRoom.empty() ? entrance : toRoom;
            if (srcId.empty() || dstId.empty()) {
                sendError(res, "No entrance node available for " + fromBld.name, 404);
                return;
            }
            IndoorRouteResult ir = navigateIndoors(ig, srcId, dstId);
            if (!ir.found) {
                sendError(res, "No indoor route found inside " + ig.name, 404);
                return;
            }
            json stepsArr = json::array();
            for (const auto& s : ir.steps) {
                stepsArr.push_back({{"text", s.text}, {"distance", s.distance}});
            }
            sendJson(res, {
                {"distance", ir.distance},
                {"outdoor_distance", 0.0},
                {"indoor_from_distance", ir.distance},
                {"indoor_to_distance", 0.0},
                {"path", json::array({{{"lat", fromBld.lat}, {"lon", fromBld.lon}}})},
                {"steps", stepsArr},
                {"has_indoor_from", true},
                {"has_indoor_to", false}
            });
            return;
        }

        json steps = json::array();
        json indoorToSteps = json::array();
        double indoorFromDist = 0.0;
        double indoorToDist = 0.0;
        bool hasIndoorFrom = false;
        bool hasIndoorTo = false;

        if (!fromRoom.empty()) {
            auto iit = indoorById.find(fromId);
            if (iit == indoorById.end()) { sendError(res, "Origin building has no indoor graph", 404); return; }
            const IndoorGraph& ig = *iit->second;
            std::string entrance = entranceOf(ig);
            if (entrance.empty()) { sendError(res, "No entrance node in indoor graph for " + ig.name, 404); return; }
            if (fromRoom != entrance) {
                IndoorRouteResult ir = navigateIndoors(ig, fromRoom, entrance);
                if (!ir.found) { sendError(res, "Origin room route not found in " + ig.name, 404); return; }
                hasIndoorFrom = true;
                indoorFromDist = ir.distance;
                for (const auto& s : ir.steps) steps.push_back({{"text", s.text}, {"distance", s.distance}});
                steps.push_back({{"text", "Exit " + ig.name}, {"distance", 0.0}});
            }
        }

        if (!toRoom.empty()) {
            auto iit = indoorById.find(toId);
            if (iit == indoorById.end()) { sendError(res, "Destination building has no indoor graph", 404); return; }
            const IndoorGraph& ig = *iit->second;
            std::string entrance = entranceOf(ig);
            if (entrance.empty()) { sendError(res, "No entrance node in indoor graph for " + ig.name, 404); return; }
            if (toRoom != entrance) {
                IndoorRouteResult ir = navigateIndoors(ig, entrance, toRoom);
                if (!ir.found) { sendError(res, "Destination room route not found in " + ig.name, 404); return; }
                hasIndoorTo = true;
                indoorToDist = ir.distance;
                indoorToSteps.push_back({{"text", "Enter " + ig.name}, {"distance", 0.0}});
                for (const auto& s : ir.steps) indoorToSteps.push_back({{"text", s.text}, {"distance", s.distance}});
            }
        }

        RouteResult route;
        json outPath;
        std::vector<OutdoorStep> outSteps;
        std::string err;
        if (!computeOutdoorSegment(graph, fromBld, toBld, route, outPath, outSteps, err)) {
            sendError(res, err, 404);
            return;
        }

        for (const auto& s : outSteps) steps.push_back({{"text", s.instruction}, {"distance", s.distance}});
        for (const auto& s : indoorToSteps) steps.push_back(s);

        sendJson(res, {
            {"distance", route.distance + indoorFromDist + indoorToDist},
            {"outdoor_distance", route.distance},
            {"indoor_from_distance", indoorFromDist},
            {"indoor_to_distance", indoorToDist},
            {"path", outPath},
            {"steps", steps},
            {"has_indoor_from", hasIndoorFrom},
            {"has_indoor_to", hasIndoorTo}
        });
    });

    if (!svr.set_mount_point("/", "client")) {
        std::cerr << "[server] Failed to mount client/\n";
    }

    std::cout << "[server] http://127.0.0.1:" << config.port << "/\n";
    if (!svr.listen(config.host, config.port)) {
        std::cerr << "[server] Failed to bind port " << config.port << "\n";
    }
}
