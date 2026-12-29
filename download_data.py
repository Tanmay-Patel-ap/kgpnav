import json
import os
import sys
import osmnx as ox
import pandas as pd

if sys.platform == "win32":
    try:
        sys.stdout.reconfigure(encoding="utf-8")
    except Exception:
        pass

PLACE_NAME = "IIT Kharagpur"
OUT_NAV = "server/data/outdoor"
OUT_REN = "client/data/outdoor"

os.makedirs(OUT_NAV, exist_ok=True)
os.makedirs(OUT_REN, exist_ok=True)


def round_coord(v, d=6):
    return round(float(v), d)


def safe_str(v):
    if v is None:
        return None
    if isinstance(v, float) and pd.isna(v):
        return None
    s = str(v).strip()
    return s if s and s.lower() != "nan" else None


def geom_to_coords(geom):
    if geom.geom_type == "Polygon":
        return {"type": "Polygon", "coordinates": [[[round_coord(x), round_coord(y)] for x, y in geom.exterior.coords]]}
    if geom.geom_type == "MultiPolygon":
        return {"type": "MultiPolygon", "coordinates": [[[[round_coord(x), round_coord(y)] for x, y in p.exterior.coords]] for p in geom.geoms]}
    if geom.geom_type == "LineString":
        return {"type": "LineString", "coordinates": [[round_coord(x), round_coord(y)] for x, y in geom.coords]}
    return None


def save_geojson(path, features):
    with open(path, "w", encoding="utf-8") as f:
        json.dump({"type": "FeatureCollection", "features": features}, f)


def check(label, ok, detail=""):
    tag = "[OK]" if ok else "[FAIL]"
    print(f"{tag} {label}" + (f" [{detail}]" if detail else ""))


def main():
    G_raw = ox.graph_from_place(PLACE_NAME, network_type="walk", simplify=False, retain_all=True)
    if not G_raw or len(G_raw.nodes) == 0:
        sys.exit("Empty walk graph returned from OSM")
    G_proj = ox.project_graph(G_raw)

    node_id_map = {osm_id: i for i, osm_id in enumerate(G_raw.nodes())}
    nodes_out = []
    for osm_id in G_raw.nodes():
        d = G_raw.nodes[osm_id]
        dp = G_proj.nodes[osm_id]
        nodes_out.append({
            "node_id": node_id_map[osm_id],
            "lat": round_coord(d["y"]),
            "lon": round_coord(d["x"]),
            "x": round(float(dp["x"]), 2),
            "y": round(float(dp["y"]), 2),
        })

    seen_edges = set()
    edges_out = []
    for u, v, ed in G_raw.edges(data=True):
        u_id = node_id_map.get(u)
        v_id = node_id_map.get(v)
        if u_id is None or v_id is None:
            continue
        key = (min(u_id, v_id), max(u_id, v_id))
        if key in seen_edges:
            continue
        seen_edges.add(key)
        edges_out.append({"from": u_id, "to": v_id, "length": round(float(ed.get("length", 1.0)), 2)})

    with open(f"{OUT_NAV}/campus_graph.json", "w", encoding="utf-8") as f:
        json.dump({"nodes": nodes_out, "edges": edges_out}, f)

    valid_ids = {n["node_id"] for n in nodes_out}
    check("walk graph nodes", len(nodes_out) > 0, str(len(nodes_out)))
    check("unique node ids", len(valid_ids) == len(nodes_out))
    check("valid edges", all(e["from"] in valid_ids and e["to"] in valid_ids for e in edges_out), str(len(edges_out)))

    buildings_raw = ox.features_from_place(PLACE_NAME, tags={"building": True})
    if buildings_raw is None or buildings_raw.empty:
        sys.exit("No building features returned")

    buildings_out = []
    seen_names = set()
    for _, row in buildings_raw.iterrows():
        name = safe_str(row.get("name"))
        if not name or name in seen_names:
            continue
        seen_names.add(name)
        c = row.geometry.centroid
        lat, lon = round_coord(c.y), round_coord(c.x)
        nearest_osm = ox.distance.nearest_nodes(G_raw, lon, lat)
        buildings_out.append({
            "building_id": len(buildings_out),
            "name": name,
            "lat": lat,
            "lon": lon,
            "nearest_node_id": node_id_map.get(int(nearest_osm), -1),
        })

    with open(f"{OUT_NAV}/campus_buildings.json", "w", encoding="utf-8") as f:
        json.dump(buildings_out, f, indent=2)

    check("named buildings", len(buildings_out) > 0, str(len(buildings_out)))
    check("unique building ids", len({b["building_id"] for b in buildings_out}) == len(buildings_out))

    shape_features = []
    for _, row in buildings_raw.iterrows():
        geom = row.geometry
        if geom.geom_type not in ("Polygon", "MultiPolygon"):
            continue
        geo = geom_to_coords(geom)
        if not geo:
            continue
        shape_features.append({
            "type": "Feature",
            "properties": {"id": len(shape_features), "name": safe_str(row.get("name"))},
            "geometry": geo,
        })
    save_geojson(f"{OUT_REN}/building_shapes.geojson", shape_features)
    check("building shapes", len(shape_features) > 0, str(len(shape_features)))

    road_features = []
    seen_roads = set()
    for u, v, ed in G_raw.edges(data=True):
        key = (min(u, v), max(u, v))
        if key in seen_roads:
            continue
        seen_roads.add(key)
        if "geometry" in ed:
            coords = [[round_coord(x), round_coord(y)] for x, y in ed["geometry"].coords]
        else:
            fn, tn = G_raw.nodes[u], G_raw.nodes[v]
            coords = [[round_coord(fn["x"]), round_coord(fn["y"])], [round_coord(tn["x"]), round_coord(tn["y"])]]
        raw_hw = ed.get("highway")
        if isinstance(raw_hw, list):
            raw_hw = raw_hw[0] if raw_hw else None
        road_features.append({
            "type": "Feature",
            "properties": {
                "id": len(road_features),
                "name": safe_str(ed.get("name")),
                "highway": safe_str(raw_hw),
                "length": round(float(ed.get("length", 0)), 2),
            },
            "geometry": {"type": "LineString", "coordinates": coords},
        })
    save_geojson(f"{OUT_REN}/roads.geojson", road_features)
    check("roads", len(road_features) > 0, str(len(road_features)))

    boundary_gdf = ox.geocode_to_gdf(PLACE_NAME)
    boundary_feats = []
    for _, row in boundary_gdf.iterrows():
        geo = geom_to_coords(row.geometry)
        if geo:
            boundary_feats.append({"type": "Feature", "properties": {"name": PLACE_NAME}, "geometry": geo})
    save_geojson(f"{OUT_REN}/campus_boundary.geojson", boundary_feats)
    check("boundary", len(boundary_feats) > 0, str(len(boundary_feats)))

    extra_tags = {
        "natural": ["water", "wood", "tree_row"],
        "leisure": ["park", "garden", "pitch", "sports_centre", "swimming_pool"],
        "landuse": ["grass", "forest", "recreation_ground"],
        "amenity": ["parking"],
    }
    extra_features = []
    for tag_key, tag_values in extra_tags.items():
        for tag_val in tag_values:
            try:
                feats = ox.features_from_place(PLACE_NAME, tags={tag_key: tag_val})
                for _, row in feats.iterrows():
                    if row.geometry.geom_type not in ("Polygon", "MultiPolygon", "LineString"):
                        continue
                    geo = geom_to_coords(row.geometry)
                    if not geo:
                        continue
                    extra_features.append({
                        "type": "Feature",
                        "properties": {
                            "id": len(extra_features),
                            "name": safe_str(row.get("name")),
                            "category": tag_key,
                            "type": tag_val,
                        },
                        "geometry": geo,
                    })
            except Exception:
                pass
    save_geojson(f"{OUT_REN}/features.geojson", extra_features)
    check("extra features", len(extra_features) > 0, str(len(extra_features)))


if __name__ == "__main__":
    main()
