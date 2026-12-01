/**
 * NextSim Captain
 * @file : footpath.cpp
 * @version : 1.0
 * @author : Yeonwoo Yu
 */

#include <iostream>
#include <limits>
#include <cmath> 
#include <fstream>
#include <sstream>
#include <map>
#include <atomic>
#include <algorithm>
#include <functional>
#include <unordered_map>

#include <NextSim_io/inputclass/ptpath/footpath.hpp>
#include <NextSim_io/tinyapi/tinystr.h>
#include <NextSim_io/tinyapi/tinyxml.h>
#include <NextSim_io/FilePath.hpp>

namespace Captain
{

footpath::footpath() {}

std::atomic<long long> footpath::s_tempNodeCounter(0);

void footpath::LoadFootpathNetwork() {
    TiXmlDocument doc;
    bool loadSuccess = doc.LoadFile(NextSimIO::FootpathNetworkXMLPath.string().c_str());

    if (!loadSuccess) {
        std::cerr << "Loading failed (Footpath)\n";
        m_isNetworkLoaded = false;
        return;
    }

    TiXmlElement* pRoot = doc.RootElement();
    if (!pRoot) {
        std::cerr << "Error: Root element not found in network XML." << std::endl;
        m_isNetworkLoaded = false;
        return;
    }

    TiXmlElement* pNodesElem = pRoot->FirstChildElement("nodes");
    if (!pNodesElem) {
        std::cerr << "Warning: <nodes> element not found. Attempting to parse <node> elements directly under root." << std::endl;
        pNodesElem = pRoot;
    }

    int totalNodeCount = 0;
    int skippedNodeCount = 0;

    // ### Parsing nodes ###
    for (TiXmlElement* pNodeElem = pNodesElem->FirstChildElement("node"); 
         pNodeElem != nullptr; 
         pNodeElem = pNodeElem->NextSiblingElement("node")) {

        totalNodeCount++;
        
        std::string nodeId;
        if (pNodeElem->Attribute("id")) {
            nodeId = pNodeElem->Attribute("id");
        } else {
            std::cerr << "Warning: Node found without 'id' attribute. Skipping." << std::endl;
            skippedNodeCount++;
            continue;
        }

        double x_coord = 0.0, y_coord = 0.0;
        bool coordsFound = false;

        const char* center_attr = pNodeElem->Attribute("center");
        if (center_attr) {
            std::string centerStr(center_attr);
            std::istringstream iss(centerStr);
            
            if (iss >> x_coord >> y_coord) {
                coordsFound = true;
            } else {
                std::cerr << "Warning: Failed to parse center coordinates for node " << nodeId 
                          << ". Center value: '" << centerStr << "'" << std::endl;
            }
        }

        if (!coordsFound) {
            const char* x_attr = pNodeElem->Attribute("x_coord");
            const char* y_attr = pNodeElem->Attribute("y_coord");
            
            if (x_attr && y_attr) {
                try {
                    x_coord = std::stod(x_attr);
                    y_coord = std::stod(y_attr);
                    coordsFound = true;
                } catch (const std::exception& e) {
                    std::cerr << "Warning: Invalid coordinates for node " << nodeId 
                              << ". Error: " << e.what() << std::endl;
                }
            }
        }

        if (!coordsFound) {
            const char* x_attr = pNodeElem->Attribute("x");
            const char* y_attr = pNodeElem->Attribute("y");
            
            if (x_attr && y_attr) {
                try {
                    x_coord = std::stod(x_attr);
                    y_coord = std::stod(y_attr);
                    coordsFound = true;
                } catch (const std::exception& e) {
                    std::cerr << "Warning: Invalid x/y coordinates for node " << nodeId 
                              << ". Error: " << e.what() << std::endl;
                }
            }
        }

        if (!coordsFound) {
            std::cerr << "Warning: Node " << nodeId << " missing coordinate information. Skipping." << std::endl;
            skippedNodeCount++;
            continue;
        }

        FootpathNode fNode;
        fNode.id       = nodeId;
        fNode.x_coord  = x_coord;
        fNode.y_coord  = y_coord;

        m_footpathNodes[nodeId] = fNode;
    }

    // Summary of node parsing - For debugging
    // std::cout << "Node parsing summary:" << std::endl;
    // std::cout << "  Total nodes processed: " << totalNodeCount << std::endl;
    // std::cout << "  Nodes skipped: " << skippedNodeCount << std::endl;
    // std::cout << "  Nodes successfully loaded: " << m_footpathNodes.size() << std::endl;

    // ### Creating links between nodes ###
    int createdEdgeCount = 0;
    TiXmlElement* pLinksElem = pRoot->FirstChildElement("links");

    auto addEdgeIfMissing = [&](const std::string& fromNodeId,
                                const std::string& toNodeId,
                                double length) {
        auto& edges = m_footpathEdges[fromNodeId];
        auto edgeIt = std::find_if(
            edges.begin(), edges.end(),
            [&](const FootpathEdge& edge) {
                return edge.to_node_id == toNodeId;
            });
        if (edgeIt == edges.end()) {
            edges.push_back({fromNodeId, toNodeId, length, length});
            ++createdEdgeCount;
        } else if (length < edgeIt->length) {
            edgeIt->length = length;
            edgeIt->travel_time = length;
        }
    };

    if (pLinksElem) {
        for (TiXmlElement* pLinkElem = pLinksElem->FirstChildElement("link");
             pLinkElem != nullptr;
             pLinkElem = pLinkElem->NextSiblingElement("link")) {
            const char* fromNodeAttr = pLinkElem->Attribute("from_node");
            const char* toNodeAttr = pLinkElem->Attribute("to_node");
            if (!fromNodeAttr || !toNodeAttr) {
                std::cerr << "Warning: Footpath link is missing from_node or to_node. Skipping."
                          << std::endl;
                continue;
            }

            const std::string fromNodeId(fromNodeAttr);
            const std::string toNodeId(toNodeAttr);
            const auto fromNodeIt = m_footpathNodes.find(fromNodeId);
            const auto toNodeIt = m_footpathNodes.find(toNodeId);
            if (fromNodeIt == m_footpathNodes.end() ||
                toNodeIt == m_footpathNodes.end()) {
                std::cerr << "Warning: Footpath link references an unknown node ("
                          << fromNodeId << " -> " << toNodeId << "). Skipping."
                          << std::endl;
                continue;
            }

            double length = 0.0;
            if (const char* lengthAttr = pLinkElem->Attribute("length")) {
                try {
                    length = std::stod(lengthAttr);
                } catch (const std::exception&) {
                    length = 0.0;
                }
            }
            if (length <= 0.0) {
                length = calculateDistance(fromNodeIt->second, toNodeIt->second);
            }
            if (length <= 0.0) {
                continue;
            }

            // Road links are directional for vehicles, but the generated
            // pedestrian graph permits walking in both directions.
            addEdgeIfMissing(fromNodeId, toNodeId, length);
            addEdgeIfMissing(toNodeId, fromNodeId, length);
        }
    }

    // Legacy footpath files contain only nodes. Preserve their coordinate-
    // based inference, but never mix inferred shortcuts into an explicit road
    // topology.
    if (!pLinksElem) {
        constexpr double tolerance = 100.0;
        constexpr double verticalThreshold = 2000.0;
        constexpr double horizontalThreshold = 2000.0;

        for (const auto& [id1, node1] : m_footpathNodes) {
            for (const auto& [id2, node2] : m_footpathNodes) {
                if (id1 == id2) {
                    continue;
                }

                const double dx = std::abs(node1.x_coord - node2.x_coord);
                const double dy = std::abs(node1.y_coord - node2.y_coord);
                const bool isVerticalLink =
                    dx < tolerance && dy > 0 && dy <= verticalThreshold;
                const bool isHorizontalLink =
                    dy < tolerance && dx > 0 && dx <= horizontalThreshold;

                if (isVerticalLink || isHorizontalLink) {
                    const double length = std::sqrt(dx * dx + dy * dy);
                    addEdgeIfMissing(id1, id2, length);
                }
            }
        }
    }

    // std::cout << "[FOOTPATH NETWORK] Footpath network loading complete." << std::endl;

    size_t totalEdges = 0;
    for (const auto& pair : m_footpathEdges) {
        totalEdges += pair.second.size();
    }
    // std::cout << "Total Footpath Edges (bidirectional): " << totalEdges << std::endl;

    m_isNetworkLoaded = true;
    m_indexed = false;
}

NearestLinkPoint footpath::FindNearestFootpathLinkPoint(double x, double y) const {
    NearestLinkPoint result;
    result.found = false;
    result.distance = std::numeric_limits<double>::max();

    if (m_footpathNodes.empty() || m_footpathEdges.empty()) {
        return result;
    }

    for (const auto& pair : m_footpathEdges) {
        for (const auto& edge : pair.second) {
            // Temporary routing edges must never become candidates for a later
            // nearest-link query.  Otherwise every GetDistance() call expands
            // the search space and subsequent queries become progressively
            // slower.
            if (edge.from_node_id.rfind("TEMP_NODE_", 0) == 0 ||
                edge.to_node_id.rfind("TEMP_NODE_", 0) == 0) {
                continue;
            }

            const FootpathNode& p1 = m_footpathNodes.at(edge.from_node_id);
            const FootpathNode& p2 = m_footpathNodes.at(edge.to_node_id);

            double line_dx = p2.x_coord - p1.x_coord;
            double line_dy = p2.y_coord - p1.y_coord;
            double line_length_sq = line_dx * line_dx + line_dy * line_dy;

            if (line_length_sq < std::numeric_limits<double>::epsilon()) {
                double dist_sq = (x - p1.x_coord) * (x - p1.x_coord) + (y - p1.y_coord) * (y - p1.y_coord);
                double current_distance = std::sqrt(dist_sq);

                if (current_distance < result.distance) {
                    result.distance = current_distance;
                    result.x_coord = p1.x_coord;
                    result.y_coord = p1.y_coord;
                    result.from_node_id = p1.id; 
                    result.to_node_id = p2.id;   
                    result.found = true;
                }
                continue;
            }
            double t = ((x - p1.x_coord) * line_dx + (y - p1.y_coord) * line_dy) / line_length_sq;

            double closest_x, closest_y;
            if (t < 0.0) {
                closest_x = p1.x_coord;
                closest_y = p1.y_coord;
            } else if (t > 1.0) {
                closest_x = p2.x_coord;
                closest_y = p2.y_coord;
            } else {
                closest_x = p1.x_coord + t * line_dx;
                closest_y = p1.y_coord + t * line_dy;
            }

            double dist_sq = (x - closest_x) * (x - closest_x) + (y - closest_y) * (y - closest_y);
            double current_distance = std::sqrt(dist_sq);

            if (current_distance < result.distance) {
                result.distance = current_distance;
                result.x_coord = closest_x;
                result.y_coord = closest_y;
                result.from_node_id = edge.from_node_id; 
                result.to_node_id = edge.to_node_id;    
                result.found = true;
            }
        }
    }

    // Allocate exactly one ID per query.  Previously an ID was consumed each
    // time a closer candidate edge was encountered during the scan.
    if (result.found) {
        result.tempNodeId = "TEMP_NODE_" + std::to_string(s_tempNodeCounter++);
    }

    return result;
}

void footpath::AddFootpathNode(const FootpathNode& node) {
    m_indexed = false;
    m_footpathNodes[node.id] = node;
}

void footpath::AddFootpathEdge(const FootpathEdge& edge) {
    m_indexed = false;
    m_footpathEdges[edge.from_node_id].push_back(edge);
}

const FootpathNode& footpath::GetFootpathNode(const std::string& nodeId) const {
    auto it = m_footpathNodes.find(nodeId);
    if (it != m_footpathNodes.end()) {
        return it->second;
    }
    std::cerr << "Error: Node " << nodeId << " not found in GetFootpathNode" << std::endl;
    static FootpathNode dummyNode = {"", 0.0, 0.0};
    return dummyNode;
}

void footpath::RemoveTempNodesAndEdges() {
    m_indexed = false;
    std::vector<std::string> tempNodeIdsToRemove;
    for (const auto& pair : m_footpathNodes) {
        if (pair.first.rfind("TEMP_NODE_", 0) == 0) {
            tempNodeIdsToRemove.push_back(pair.first);
        }
    }

    for (const std::string& id : tempNodeIdsToRemove) {
        m_footpathNodes.erase(id);
    }
    for (const std::string& id : tempNodeIdsToRemove) {
        m_footpathEdges.erase(id);
    }

    for (auto it = m_footpathEdges.begin(); it != m_footpathEdges.end(); /* no increment here */) {
        std::vector<FootpathEdge>& edges = it->second;
        edges.erase(std::remove_if(edges.begin(), edges.end(), 
            [&](const FootpathEdge& edge) {
                return edge.to_node_id.rfind("TEMP_NODE_", 0) == 0 || edge.from_node_id.rfind("TEMP_NODE_", 0) == 0;
            }), 
            edges.end());
        if (edges.empty()) {
            it = m_footpathEdges.erase(it);
        } else {
            ++it;
        }
    }
}

double Captain::footpath::calculateDistance(const FootpathNode& n1, const FootpathNode& n2) const {
    return std::sqrt(std::pow(n1.x_coord - n2.x_coord, 2) + std::pow(n1.y_coord - n2.y_coord, 2));
}

double footpath::Dijkstra(const std::string& start_node_id, const std::string& end_node_id) {
    if (start_node_id.empty() || end_node_id.empty() ||
        m_footpathNodes.find(start_node_id) == m_footpathNodes.end() ||
        m_footpathNodes.find(end_node_id) == m_footpathNodes.end()) {
        std::cerr << "Error: Invalid start or end node ID for Dijkstra. (IDs: " << start_node_id << ", " << end_node_id << ")" << std::endl;
        return -1.0;
    }

    std::priority_queue<DijkstraState, std::vector<DijkstraState>, std::greater<DijkstraState>> pq;
    std::map<std::string, double> distances;
    std::map<std::string, std::string> predecessors;
    
    for (const auto& pair : m_footpathNodes) {
        distances[pair.first] = std::numeric_limits<double>::max();
    }

    distances[start_node_id] = 0.0;
    pq.push({start_node_id, 0.0});

     while (!pq.empty()) {
        DijkstraState current = pq.top();
        pq.pop();

        std::string u_id = current.node_id;
        double dist_u = current.distance;

        if (dist_u > distances[u_id]) {
            continue;
        }

        if (u_id == end_node_id) {
            std::vector<std::string> path;
            std::string current_path_node = end_node_id;
            while (current_path_node != start_node_id) {
                path.insert(path.begin(), current_path_node);
                current_path_node = predecessors[current_path_node];
            }
            path.insert(path.begin(), start_node_id);

            m_footpath = path; // Store the node IDs in the path

            return dist_u;
        }

        if (m_footpathEdges.count(u_id)) {
            for (const FootpathEdge& edge : m_footpathEdges.at(u_id)) {
                std::string v_id = edge.to_node_id;
                double edge_weight = edge.length;

                double new_dist = dist_u + edge_weight;

                if (new_dist < distances[v_id]) {
                    distances[v_id] = new_dist;
                    predecessors[v_id] = u_id; 
                    pq.push({v_id, new_dist});
                }
            }
        }
    }
    return -1.0;
}

std::size_t footpath::PointHash::operator()(const std::pair<double, double>& p) const noexcept {
    const std::size_t a = std::hash<double>{}(p.first);
    const std::size_t b = std::hash<double>{}(p.second);
    return a ^ (b + 0x9e3779b97f4a7c15ULL + (a << 6) + (a >> 2));
}

void footpath::invalidateIndex() {
    m_indexed = false;
    m_nodeList.clear();
    m_segments.clear();
    m_outBegin.clear();
    m_anchors.clear();
    m_treeEntries = 0;
}

void footpath::ensureIndex() {
    if (m_indexed) {
        return;
    }
    invalidateIndex();

    std::unordered_map<std::string, std::uint32_t> numberOf;
    numberOf.reserve(m_footpathNodes.size());
    m_nodeList.reserve(m_footpathNodes.size());
    for (const auto& [id, node] : m_footpathNodes) {
        numberOf.emplace(id, static_cast<std::uint32_t>(m_nodeList.size()));
        m_nodeList.push_back(node);
    }

    // m_footpathEdges is keyed by the from node in the same order as
    // m_footpathNodes, so the segments come out grouped by from node.
    m_outBegin.assign(m_nodeList.size() + 1, 0);
    for (const auto& [fromId, edges] : m_footpathEdges) {
        const auto from = numberOf.find(fromId);
        if (from == numberOf.end()) {
            continue;
        }
        for (const auto& edge : edges) {
            const auto to = numberOf.find(edge.to_node_id);
            if (to == numberOf.end()) {
                continue;
            }
            m_segments.push_back({from->second, to->second, edge.length});
            ++m_outBegin[from->second + 1];
        }
    }
    for (std::size_t n = 0; n < m_nodeList.size(); ++n) {
        m_outBegin[n + 1] += m_outBegin[n];
    }
    m_indexed = true;
}

footpath::Anchor& footpath::anchorFor(const std::pair<double, double>& point) {
    const auto cached = m_anchors.find(point);
    if (cached != m_anchors.end()) {
        return cached->second;
    }

    // Same search as FindNearestFootpathLinkPoint: the first segment met at
    // the smallest distance wins.
    Anchor anchor;
    double best = std::numeric_limits<double>::max();
    const double x = point.first;
    const double y = point.second;
    for (const Segment& segment : m_segments) {
        const FootpathNode& p1 = m_nodeList[segment.from];
        const FootpathNode& p2 = m_nodeList[segment.to];
        const double line_dx = p2.x_coord - p1.x_coord;
        const double line_dy = p2.y_coord - p1.y_coord;
        const double line_length_sq = line_dx * line_dx + line_dy * line_dy;

        double closest_x = p1.x_coord;
        double closest_y = p1.y_coord;
        if (!(line_length_sq < std::numeric_limits<double>::epsilon())) {
            const double t = ((x - p1.x_coord) * line_dx + (y - p1.y_coord) * line_dy) / line_length_sq;
            if (t < 0.0) {
                closest_x = p1.x_coord;
                closest_y = p1.y_coord;
            } else if (t > 1.0) {
                closest_x = p2.x_coord;
                closest_y = p2.y_coord;
            } else {
                closest_x = p1.x_coord + t * line_dx;
                closest_y = p1.y_coord + t * line_dy;
            }
        }
        const double dist_sq = (x - closest_x) * (x - closest_x) + (y - closest_y) * (y - closest_y);
        const double current_distance = std::sqrt(dist_sq);
        if (current_distance < best) {
            best = current_distance;
            anchor.found = true;
            anchor.x = closest_x;
            anchor.y = closest_y;
            anchor.from = segment.from;
            anchor.to = segment.to;
        }
    }
    return m_anchors.emplace(point, std::move(anchor)).first->second;
}

void footpath::buildTree(Anchor& anchor) {
    // The trees are what takes the memory (one distance per node each); past
    // 64 MB of them, start over rather than grow with every new point.
    constexpr std::size_t MaxTreeEntries = 8u << 20;
    if (m_treeEntries + m_nodeList.size() > MaxTreeEntries) {
        for (auto& entry : m_anchors) {
            std::vector<double>().swap(entry.second.tree);
        }
        m_treeEntries = 0;
    }

    constexpr double Unreached = std::numeric_limits<double>::max();
    std::vector<double> dist(m_nodeList.size(), Unreached);
    using Label = std::pair<double, std::uint32_t>;
    std::priority_queue<Label, std::vector<Label>, std::greater<Label>> pq;

    // The point stands on its segment, a step away from each end.
    const FootpathNode here = {"", anchor.x, anchor.y};
    for (const std::uint32_t end : {anchor.from, anchor.to}) {
        const double step = 0.0 + calculateDistance(m_nodeList[end], here);
        if (step < dist[end]) {
            dist[end] = step;
            pq.push({step, end});
        }
    }
    while (!pq.empty()) {
        const auto [dist_u, u] = pq.top();
        pq.pop();
        if (dist_u > dist[u]) {
            continue;
        }
        for (std::uint32_t s = m_outBegin[u]; s < m_outBegin[u + 1]; ++s) {
            const Segment& segment = m_segments[s];
            const double new_dist = dist_u + segment.length;
            if (new_dist < dist[segment.to]) {
                dist[segment.to] = new_dist;
                pq.push({new_dist, segment.to});
            }
        }
    }
    anchor.tree = std::move(dist);
    m_treeEntries += m_nodeList.size();
}

double footpath::GetDistance(const std::pair<double, double>& origin_coords, const std::pair<double, double>& dest_coords) {
    // Each point steps onto its nearest segment, and the walk runs from the
    // origin's point to the destination's along the network. The nearest
    // segment of a point and the distances from it to every node are worked
    // out once per point: a caller asking about every pair of N stations
    // costs N searches, not N * N. The sums are taken from the origin outward
    // in the order a search from scratch for that one pair takes them, so the
    // value is the same to the last bit.
    ensureIndex();

    Anchor& origin = anchorFor(origin_coords);
    if (!origin.found) {
        std::cerr << "GetDistance Error: Could not find nearest link point for origin ("
                  << origin_coords.first << ", " << origin_coords.second << ")\n";
        return -1.0;
    }
    // (references into m_anchors stay valid when another point is added)
    Anchor& dest = anchorFor(dest_coords);
    if (!dest.found) {
        std::cerr << "GetDistance Error: Could not find nearest link point for destination ("
                  << dest_coords.first << ", " << dest_coords.second << ")\n";
        return -1.0;
    }

    if (origin.tree.empty()) {
        buildTree(origin);
    }

    constexpr double Unreached = std::numeric_limits<double>::max();
    const FootpathNode destPoint = {"", dest.x, dest.y};
    double network_distance = Unreached;
    for (const std::uint32_t end : {dest.from, dest.to}) {
        if (origin.tree[end] == Unreached) {
            continue;
        }
        const double through = origin.tree[end] + calculateDistance(m_nodeList[end], destPoint);
        if (through < network_distance) {
            network_distance = through;
        }
    }
    if (network_distance == Unreached) {
        network_distance = -1.0;
    }

    double origin_offset = std::sqrt(std::pow(origin_coords.first - origin.x, 2) +
                                     std::pow(origin_coords.second - origin.y, 2));

    double dest_offset = std::sqrt(std::pow(dest_coords.first - dest.x, 2) +
                                   std::pow(dest_coords.second - dest.y, 2));

    double total_distance = -1.0;
    if (network_distance >= 0.0) {
        total_distance = origin_offset + network_distance + dest_offset;
    }
    return total_distance;
}

// void Footpath::ExportNetworkToCsv(const std::string& node_filepath, const std::string& edge_filepath, const std::string& path_filepath) const {
//     // Save nodes to CSV (footpath_nodes.csv)
//     std::ofstream nodes_ofs(node_filepath);
//     if (!nodes_ofs.is_open()) {
//         std::cerr << "[Footpath::ExportNetworkToCsv][Error] Failed to open node file for writing: " << node_filepath << std::endl;
//         return;
//     }
//     nodes_ofs << "id,x,y\n";

//     for (const auto& pair : m_footpathNodes) {
//         const FootpathNode& node = pair.second;
//         nodes_ofs << node.id << ","
//                   << std::fixed << std::setprecision(3) << node.x_coord << "," // 소수점 3자리까지 고정
//                   << std::fixed << std::setprecision(3) << node.y_coord << "\n";
//     }
//     nodes_ofs.close();
//     std::cout << "\n[Footpath::ExportNetworkToCsv][Info] Exported " << m_footpathNodes.size() << " nodes to " << node_filepath << std::endl;

//     // Save edges to CSV (footpath_edges.csv)
//     std::ofstream edges_ofs(edge_filepath);
//     if (!edges_ofs.is_open()) {
//         std::cerr << "[Footpath::ExportNetworkToCsv][Error] Failed to open edge file for writing: " << edge_filepath << std::endl;
//         return;
//     }
//     edges_ofs << "from_node,to_node,length\n";

//     for (const auto& pair : m_footpathEdges) {
//         for (const auto& edge : pair.second) {
//             edges_ofs << edge.from_node_id << ","
//                       << edge.to_node_id << ","
//                       << std::fixed << std::setprecision(3) << edge.length << "\n";
//         }
//     }
//     edges_ofs.close();
//     std::cout << "[Footpath::ExportNetworkToCsv][Info] Exported " << m_footpathEdges.size() << " edge lists to " << edge_filepath << std::endl;

//     // Save paths to CSV (footpath_paths.csv)
//     std::ofstream paths_ofs(path_filepath);
//     if (!paths_ofs.is_open()) {
//         std::cerr << "[Footpath::ExportNetworkToCsv][Error] Failed to open path file for writing: " << path_filepath << std::endl;
//         return;
//     }
//     paths_ofs << "node_id\n";

//     for (const auto& nodeId : m_footpath) {
//         paths_ofs << nodeId << "\n";
//     }
//     paths_ofs.close();
//     std::cout << "[Footpath::ExportNetworkToCsv][Info] Exported " << m_footpath.size() << " path nodes to " << path_filepath << std::endl;
// }

} // namespace Captain
