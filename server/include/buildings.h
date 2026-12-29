#pragma once
#include <string>
#include <vector>

struct Building {
    int building_id;
    std::string name;
    double lat;
    double lon;
    int nearest_node_id;
};

bool loadBuildings(const std::string& path, std::vector<Building>& buildings);
std::vector<Building> searchBuildings(
    const std::vector<Building>& buildings,
    const std::string& query,
    int limit = 8
);
