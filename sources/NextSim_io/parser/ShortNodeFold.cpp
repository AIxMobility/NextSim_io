//! NextSim IO
//! \file : ShortNodeFold.cpp
//! \brief Reading a short normal node as the road it is (see ShortNodeFold.hpp).

#include <NextSim_io/parser/ShortNodeFold.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace NextSimIO
{
namespace
{
using Point = std::pair<double, double>;
using Shape = std::vector<Point>;

std::set<long long> g_folded;

bool readNumber(const TiXmlElement* element, const char* name, double& value)
{
    const char* text = element->Attribute(name);
    if (text == nullptr || *text == '\0')
        return false;
    char* end = nullptr;
    value = std::strtod(text, &end);
    return end != text && std::isfinite(value);
}

bool readId(const TiXmlElement* element, const char* name, long long& value)
{
    double number = 0.0;
    if (!readNumber(element, name, number))
        return false;
    value = static_cast<long long>(std::llround(number));
    return true;
}

Shape readShape(const TiXmlElement* element)
{
    Shape shape;
    const char* text = element->Attribute("shape");
    if (text == nullptr)
        return shape;
    std::stringstream stream(text);
    std::string token;
    while (stream >> token)
    {
        const auto comma = token.find(',');
        if (comma == std::string::npos)
            return {};
        char* end = nullptr;
        const double x = std::strtod(token.c_str(), &end);
        const double y = std::strtod(token.c_str() + comma + 1, &end);
        shape.emplace_back(x, y);
    }
    return shape;
}

std::string formatNumber(double value)
{
    std::ostringstream text;
    text.setf(std::ios::fixed);
    text.precision(2);
    text << value;
    return text.str();
}

std::string formatShape(const Shape& shape)
{
    std::ostringstream text;
    text.setf(std::ios::fixed);
    text.precision(2);
    for (std::size_t i = 0; i < shape.size(); ++i)
        text << (i == 0 ? "" : " ") << shape[i].first << "," << shape[i].second;
    return text.str();
}

double distance(const Point& a, const Point& b)
{
    return std::hypot(a.first - b.first, a.second - b.second);
}

std::vector<TiXmlElement*> children(TiXmlElement* parent, const char* name)
{
    std::vector<TiXmlElement*> found;
    for (TiXmlElement* child = parent->FirstChildElement(name); child != nullptr;
         child = child->NextSiblingElement(name))
        found.push_back(child);
    return found;
}

struct Connection
{
    long long FromLink = 0;
    long long ToLink = 0;
    long long FromLane = 0;
    long long ToLane = 0;
    double Length = 0.0;
    Shape Piece;
    TiXmlElement* Element = nullptr;
};

//! The lane's shape drawn on to the lanes it leads into (one: along the piece;
//! several: to the middle of their starts)
Shape extension(const Shape& laneShape, const std::vector<const Connection*>& pieces)
{
    Shape added;
    if (pieces.size() == 1)
    {
        for (const auto& point : pieces.front()->Piece)
            if (distance(point, added.empty() ? laneShape.back() : added.back()) > 0.01)
                added.push_back(point);
        return added;
    }
    Point middle{ 0.0, 0.0 };
    for (const auto* piece : pieces)
    {
        middle.first += piece->Piece.back().first / static_cast<double>(pieces.size());
        middle.second += piece->Piece.back().second / static_cast<double>(pieces.size());
    }
    if (distance(middle, laneShape.back()) > 0.01)
        added.push_back(middle);
    return added;
}

double lengthOf(const Point& from, const Shape& added)
{
    double length = 0.0;
    Point last = from;
    for (const auto& point : added)
    {
        length += distance(last, point);
        last = point;
    }
    return length;
}

//! Moves an end point that reached the old end of the link to the new end
void carryEnd(TiXmlElement* element, const char* name, double oldLength, double newLength)
{
    double value = 0.0;
    if (readNumber(element, name, value) && value >= oldLength - 0.05)
        element->SetAttribute(name, formatNumber(newLength).c_str());
}

bool foldNode(TiXmlElement* node, std::map<long long, TiXmlElement*>& links)
{
    const char* type = node->Attribute("type");
    if (type == nullptr || std::strcmp(type, "normal") != 0)
        return false;

    long long inLink = 0;
    long long outLink = 0;
    int ins = 0;
    int outs = 0;
    for (TiXmlElement* port : children(node, "port"))
    {
        const char* portType = port->Attribute("type");
        long long link = 0;
        if (portType == nullptr || !readId(port, "link_id", link))
            return false;
        if (std::strcmp(portType, "in") == 0)
        {
            inLink = link;
            ++ins;
        }
        else if (std::strcmp(portType, "out") == 0)
        {
            outLink = link;
            ++outs;
        }
    }
    if (ins != 1 || outs != 1 || inLink == outLink || links.count(inLink) == 0 || links.count(outLink) == 0)
        return false;

    std::vector<Connection> connections;
    double longest = 0.0;
    std::set<long long> fedLanes;
    for (TiXmlElement* element : children(node, "connection"))
    {
        Connection connection;
        connection.Element = element;
        if (!readId(element, "from_link", connection.FromLink) || !readId(element, "to_link", connection.ToLink)
            || !readId(element, "from_lane", connection.FromLane) || !readId(element, "to_lane", connection.ToLane)
            || !readNumber(element, "length", connection.Length))
            return false;
        connection.Piece = readShape(element);
        if (connection.FromLink != inLink || connection.ToLink != outLink || connection.Piece.size() < 2)
            return false;
        if (!fedLanes.insert(connection.ToLane).second)
            return false;  // two lanes merge into one: their order is a junction's business
        longest = std::max(longest, connection.Length);
        connections.push_back(std::move(connection));
    }
    if (connections.empty() || longest <= PlainJointLength || longest > FoldedNodeMaxConnectionLength)
        return false;

    TiXmlElement* link = links.at(inLink);
    double oldLength = 0.0;
    if (!readNumber(link, "length", oldLength) || oldLength <= 0.0)
        return false;

    // Every lane of the link in goes on through the node
    struct LaneFold
    {
        TiXmlElement* Element = nullptr;
        Shape Lane;
        Shape Added;
        double Length = 0.0;
    };
    std::vector<LaneFold> lanes;
    for (TiXmlElement* lane : children(link, "lane"))
    {
        long long laneId = 0;
        if (!readId(lane, "id", laneId))
            return false;
        std::vector<const Connection*> pieces;
        for (const auto& connection : connections)
            if (connection.FromLane == laneId)
                pieces.push_back(&connection);
        LaneFold fold;
        fold.Element = lane;
        fold.Lane = readShape(lane);
        if (pieces.empty() || fold.Lane.size() < 2)
            return false;
        fold.Added = extension(fold.Lane, pieces);
        fold.Length = lengthOf(fold.Lane.back(), fold.Added);
        lanes.push_back(std::move(fold));
    }
    if (lanes.empty())
        return false;

    double added = 0.0;
    Point linkEnd{ 0.0, 0.0 };
    for (const auto& lane : lanes)
    {
        added += lane.Length / static_cast<double>(lanes.size());
        const Point end = lane.Added.empty() ? lane.Lane.back() : lane.Added.back();
        linkEnd.first += end.first / static_cast<double>(lanes.size());
        linkEnd.second += end.second / static_cast<double>(lanes.size());
    }
    const double newLength = oldLength + added;

    // The link in
    link->SetAttribute("length", formatNumber(newLength).c_str());
    Shape linkShape = readShape(link);
    if (linkShape.size() >= 2 && distance(linkShape.back(), linkEnd) > 0.01)
    {
        linkShape.push_back(linkEnd);
        link->SetAttribute("shape", formatShape(linkShape).c_str());
    }
    double maxVehicles = 0.0;
    if (readNumber(link, "max_veh", maxVehicles))
        link->SetAttribute("max_veh", formatNumber(maxVehicles * newLength / oldLength).c_str());
    double stopLine = 0.0;
    if (readNumber(link, "stop_line", stopLine) && stopLine > 0.0)
        link->SetAttribute("stop_line", formatNumber(stopLine + added).c_str());

    for (auto& lane : lanes)
    {
        Shape shape = lane.Lane;
        shape.insert(shape.end(), lane.Added.begin(), lane.Added.end());
        lane.Element->SetAttribute("shape", formatShape(shape).c_str());

        TiXmlElement* lastCell = nullptr;
        double lastOffset = -1.0;
        for (TiXmlElement* cell : children(lane.Element, "cell"))
        {
            double offset = 0.0;
            if (readNumber(cell, "offset", offset) && offset > lastOffset)
            {
                lastOffset = offset;
                lastCell = cell;
            }
        }
        double cellLength = 0.0;
        if (lastCell != nullptr && readNumber(lastCell, "length", cellLength))
            lastCell->SetAttribute("length", formatNumber(cellLength + added).c_str());
        for (TiXmlElement* segment : children(lane.Element, "segment"))
            carryEnd(segment, "end_point", oldLength, newLength);
        for (TiXmlElement* line : children(lane.Element, "line"))
            carryEnd(line, "end_point", oldLength, newLength);
    }

    // The node joins the two links directly
    for (const auto& connection : connections)
        connection.Element->SetAttribute("length", "0");
    return true;
}
}  // namespace

std::set<long long> FoldShortNormalNodes(TiXmlDocument& doc)
{
    std::set<long long> folded;
    TiXmlElement* root = doc.FirstChildElement();
    if (root == nullptr)
        return folded;

    std::map<long long, TiXmlElement*> links;
    for (TiXmlElement* group : children(root, "links"))
        for (TiXmlElement* link : children(group, "link"))
        {
            long long id = 0;
            if (readId(link, "id", id))
                links[id] = link;
        }

    for (TiXmlElement* group : children(root, "nodes"))
        for (TiXmlElement* node : children(group, "node"))
        {
            long long id = 0;
            if (readId(node, "id", id) && foldNode(node, links))
                folded.insert(id);
        }
    g_folded = folded;
    return folded;
}

const std::set<long long>& FoldedNormalNodes()
{
    return g_folded;
}
}  // namespace NextSimIO
