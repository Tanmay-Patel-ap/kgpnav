#include "buildings.h"
#include <nlohmann/json.hpp>
#include <cctype>
#include <fstream>
#include <iostream>

using json = nlohmann::json;

static bool icontains(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    if (needle.size() > haystack.size()) return false;
    for (size_t i = 0; i <= haystack.size() - needle.size(); ++i) {
        size_t j = 0;
        while (j < needle.size() &&
               std::tolower(static_cast<unsigned char>(haystack[i + j])) ==
               std::tolower(static_cast<unsigned char>(needle[j]))) {
            ++j;
        }
        if (j == needle.size()) return true;
    }
    return false;
}

bool loadBuildings(const std::string& path, std::vector<Building>& buildings) {
    std::ifstream f(path);
    if (!f.is_open()) {
        std::cerr << "[buildings] Cannot open: " << path << "\n";
        return false;
    }

    json j;
    try {
        f >> j;
    } catch (const json::exception& e) {
        std::cerr << "[buildings] Parse error: " << e.what() << "\n";
        return false;
    }

    if (!j.is_array()) {
        std::cerr << "[buildings] Root is not an array\n";
        return false;
    }

    buildings.clear();
    buildings.reserve(j.size());

    for (const auto& b : j) {
        if (!b.is_object()) continue;
        try {
            if (!b.contains("name") || !b["name"].is_string()) continue;
            std::string name = b["name"].get<std::string>();
            if (name.empty() || name == "nan") continue;

            Building bld{
                b.at("building_id"),
                std::move(name),
                b.at("lat"),
                b.at("lon"),
                b.value("nearest_node_id", -1)
            };
            if (bld.lat < -90.0 || bld.lat > 90.0 || bld.lon < -180.0 || bld.lon > 180.0) continue;
            buildings.push_back(std::move(bld));
        } catch (const json::exception& e) {
            std::cerr << "[buildings] Bad entry: " << e.what() << "\n";
        }
    }

    std::cout << "[buildings] " << buildings.size() << " buildings\n";
    return true;
}

std::vector<Building> searchBuildings(
    const std::vector<Building>& buildings,
    const std::string& query,
    int limit)
{
    std::vector<Building> results;
    if (limit <= 0) return results;
    results.reserve(static_cast<size_t>(limit));

    for (const auto& b : buildings) {
        if (icontains(b.name, query)) {
            results.push_back(b);
            if (static_cast<int>(results.size()) >= limit) break;
        }
    }
    return results;
}
