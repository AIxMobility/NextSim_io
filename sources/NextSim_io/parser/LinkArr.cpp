/**
 * NextSim Captain
 * @file : LinkArr.cpp
 * @version : 1.0
 * @author : Jeyun Kim
 */

#include <algorithm>
#include <filesystem>
#include <NextSim_io/RunErrors.hpp>
#include <iostream>
#include <string>
#include <cstdlib>
#include <sstream>
#include <vector>
#include <utility>

#include <NextSim_io/parser/DedicatedLaneArr.hpp>
#include <NextSim_io/parser/LinkArr.hpp>
#include <NextSim_io/parser/NetworkXmlAttributes.hpp>
#include <NextSim_io/parser/ShortNodeFold.hpp>

#include <NextSim_io/tinyapi/tinystr.h>
#include <NextSim_io/tinyapi/tinyxml.h>
#include <NextSim_io/FilePath.hpp>

namespace NextSimIO
{
// tool functions
void SetCellAttrs(const InputLink& parentLink, InputCell& cell);
InputLaneLine ParseLaneLine(const TiXmlElement* e, const char* linkId, const char* laneId,
                            const char* rightLaneId, double linkLength);
void CheckLaneLinesDoNotOverlap(InputLane& lane, const char* linkId, const char* laneId);
bool a_to_bool(const char* val);
std::vector<std::pair<double, double>> ParseShapePoints(const char* val);

// Note: All IDs of all objects should be more than 0, if ID is 0 the object is
// not valid

// LinkArr Constructor
LinkArr::LinkArr()
{
    TiXmlDocument doc;
    bool loadSuccess = doc.LoadFile(NextSimIO::NetworkXMLPath.string().c_str());

    if (!loadSuccess)
    {
        NextSimIO::ReportRunError("Loading failed (LinkArr)");
        // std::cerr << doc.ErrorDesc() << std::endl;
        return;
    }
    FoldShortNormalNodes(doc);

    TiXmlElement* root = doc.FirstChildElement();

    // dedicatedLane.xml, when present, replaces the laneAccessType attributes
    const DedicatedLaneArr dedicated;
    std::size_t dedicatedFound = 0;

    for (TiXmlElement* elem = root->FirstChildElement(); elem != nullptr;
         elem = elem->NextSiblingElement())
    {
        std::string elemName = elem->Value();

        if (elemName == "links")
        {
            for (TiXmlElement* e = elem->FirstChildElement(); e != nullptr;
                 e = e->NextSiblingElement())
            {
                std::string elemName2 = e->Value();

                if (elemName2 == "link")
                {
                    const char *linkId = e->Attribute("id");
                    const char *num_lane = e->Attribute("num_lane");
                    const char *linkLength = e->Attribute("length");
                    const char *width = e->Attribute("width");
                    const char *stop_line = e->Attribute("stop_line");
                    const char *linkShape = e->Attribute("shape");

                    if (!linkId)   throw MissingAttribute("", e, "id");
                    if (!num_lane)   throw MissingAttribute(std::string("link ") + linkId, e, "num_lane");
                    if (!linkLength)   throw MissingAttribute(std::string("link ") + linkId, e, "length");
                    if (!width)   throw MissingAttribute(std::string("link ") + linkId, e, "width");
                    if (!stop_line)   throw MissingAttribute(std::string("link ") + linkId, e, "stop_line");

                    const std::string linkOwner = std::string("link ") + linkId;
                    const double linkLengthValue = Number(linkOwner, e, "length");
                    InputLink demoLink(
                        static_cast<std::size_t>(
                            WholeNumber(linkOwner, e, "id")),
                            static_cast<int>(WholeNumber(linkOwner, e, "num_lane")),
                            linkLengthValue,
                            Number(linkOwner, e, "width"),
                            Number(linkOwner, e, "stop_line"));

                    demoLink.SetShapePoints(ParseShapePoints(linkShape));

                    // set the Link 2d, 1d values here.
                    // TODO: add set min max speed

                    const char *ffspeed = e->Attribute("ff_spd");  // km/h
                    const char *qmax = e->Attribute("qmax");  // veh/hr
                    const char *waveSpd = e->Attribute("wave_spd");  // km/h
                    const char *maxVeh = e->Attribute("max_veh");  // veh/link
                    const char *from_node = e->Attribute("from_node");
                    const char *to_node = e->Attribute("to_node");
                    const char *maxSpd = e->Attribute("max_spd");  // km/h
                    const char *minSpd = e->Attribute("min_spd");  // km/h
                    const char *type = e->Attribute("type");

                    if (!ffspeed)   throw MissingAttribute(std::string("link ") + linkId, e, "ff_spd");
                    if (!qmax)   throw MissingAttribute(std::string("link ") + linkId, e, "qmax");
                    if (!waveSpd)   throw MissingAttribute(std::string("link ") + linkId, e, "wave_spd");
                    if (!maxVeh)   throw MissingAttribute(std::string("link ") + linkId, e, "max_veh");
                    if (!from_node)   throw MissingAttribute(std::string("link ") + linkId, e, "from_node");
                    if (!to_node)   throw MissingAttribute(std::string("link ") + linkId, e, "to_node");
                    if (!maxSpd)   throw MissingAttribute(std::string("link ") + linkId, e, "max_spd");
                    if (!minSpd)   throw MissingAttribute(std::string("link ") + linkId, e, "min_spd");
                    if (!type)   throw MissingAttribute(std::string("link ") + linkId, e, "type");

                    demoLink.freeFlowSpeed = Number(linkOwner, e, "ff_spd");
                    demoLink.qMax = Number(linkOwner, e, "qmax");
                    demoLink.waveSpeed = Number(linkOwner, e, "wave_spd");
                    // max_veh is written with decimals (length x lanes / jam spacing); it is cut to a whole count
                    demoLink.maxVehicle = static_cast<int>(Number(linkOwner, e, "max_veh"));
                    demoLink.SetFromNode(
                        static_cast<std::size_t>(WholeNumber(linkOwner, e, "from_node")));
                    demoLink.SetToNode(
                        static_cast<std::size_t>(WholeNumber(linkOwner, e, "to_node")));
                    demoLink.maxSpeed = Number(linkOwner, e, "max_spd");
                    demoLink.minSpeed = Number(linkOwner, e, "min_spd");
                    demoLink.SetType(type);

                    // save lane infos for each link
                    // int lane_num = 0;
                    for (TiXmlElement* ele = e->FirstChildElement();
                         ele != nullptr; ele = ele->NextSiblingElement())
                    {
                        std::string elemName3 = ele->Value();
                        if (elemName3 == "uturn")
                        {
                            InputUTurn uturn;
                            uturn.Id = static_cast<std::size_t>(WholeNumber(linkOwner, ele, "id"));
                            uturn.ToLink = static_cast<std::size_t>(WholeNumber(linkOwner, ele, "to_link"));
                            uturn.Start = Number(linkOwner, ele, "start");
                            uturn.End = Number(linkOwner, ele, "end");
                            uturn.ToStart = Number(linkOwner, ele, "to_start");
                            uturn.ToEnd = Number(linkOwner, ele, "to_end");
                            if (const char* condition = ele->Attribute("condition"); condition && *condition)
                                uturn.Condition = condition;
                            if (uturn.Condition != "Always" && uturn.Condition != "WithLeft")
                                throw std::runtime_error("network.xml: " + linkOwner + ": <uturn> condition must be Always or WithLeft, not \"" + uturn.Condition + "\"");
                            if (!(uturn.Start < uturn.End) || uturn.Start < 0.0 || uturn.End > linkLengthValue + 0.01)
                                throw std::runtime_error("network.xml: " + linkOwner + ": <uturn> start..end must lie inside the link, start before end");
                            demoLink.PushUTurn(uturn);
                        }
                        else if (elemName3 == "lane")
                        {
                            const char *left_lane_id = ele->Attribute("left_lane_id");
                            const char *right_lane_id = ele->Attribute("right_lane_id");
                            const char *laneId = ele->Attribute("id");
                            const char *num_cell = ele->Attribute("num_cell");
                            const char *laneAccessType = ele->Attribute("laneAccessType");
                            const char *laneShape = ele->Attribute("shape");
                            
                            if (!left_lane_id)   throw MissingAttribute(std::string("link ") + linkId, ele, "left_lane_id");
                            if (!right_lane_id)   throw MissingAttribute(std::string("link ") + linkId, ele, "right_lane_id");
                            if (!laneId)   throw MissingAttribute(std::string("link ") + linkId, ele, "id");
                            if (!num_cell)   throw MissingAttribute(std::string("link ") + linkId, ele, "num_cell");
                            if (!laneAccessType)   laneAccessType = "All";  // default value
                            
                            auto shapePoints = ParseShapePoints(laneShape);

                            // left_lane_id / right_lane_id are "None" at the edges, read as 0 as before
                            InputLane demoLane(
                                static_cast<std::size_t>(WholeNumber(linkOwner, ele, "id")),
                                (std::size_t)atoll(left_lane_id),
                                (std::size_t)atoll(right_lane_id),
                                laneAccessType,
                                static_cast<int>(WholeNumber(linkOwner, ele, "num_cell")),
                                shapePoints);
                            if (dedicated.HasFile())
                            {
                                const auto* rule = dedicated.Find(
                                    (std::size_t)atoll(linkId), (std::size_t)atoll(laneId));
                                if (rule)
                                {
                                    demoLane.SetDedicatedLane(*rule);
                                    ++dedicatedFound;
                                }
                                else
                                {
                                    demoLane.SetLaneAccessType("All");
                                }
                            }
                            else if (std::string(laneAccessType) != "All")
                            {
                                // Without dedicatedLane.xml the attribute alone: tram tracks are strict,
                                // other dedicated lanes allow mixing (as dedicated_lanes.py converts them)
                                InputDedicatedLane rule;
                                rule.Type = laneAccessType;
                                rule.Strict = rule.Type == "TramOnly";
                                demoLane.SetDedicatedLane(rule);
                            }

                            for (TiXmlElement* e_lane =
                                     ele->FirstChildElement();
                                 e_lane != nullptr;
                                 e_lane = e_lane->NextSiblingElement())
                            {
                                std::string elementName = e_lane->Value();
                                if (elementName == "cell")
                                {
                                    const char *cellId = e_lane->Attribute("id");
                                    const char *offset = e_lane->Attribute("offset");
                                    const char *cellLength = e_lane->Attribute("length");
                                    
                                    if (!cellId)   throw MissingAttribute(std::string("link ") + linkId + " lane " + laneId, e_lane, "id");
                                    if (!offset)   throw MissingAttribute(std::string("link ") + linkId + " lane " + laneId, e_lane, "offset");
                                    if (!cellLength)   throw MissingAttribute(std::string("link ") + linkId + " lane " + laneId, e_lane, "length");

                                    const std::string laneOwner = linkOwner + " lane " + laneId;
                                    InputCell demoCell(
                                        static_cast<std::size_t>(WholeNumber(laneOwner, e_lane, "id")),
                                        Number(laneOwner, e_lane, "offset"),
                                        Number(laneOwner, e_lane, "length"));
                                    SetCellAttrs(demoLink, demoCell);
                                    demoLane.PushCell(demoCell);
                                }

                                else if (elementName == "segment")
                                {
                                    const char *segmentId = e_lane->Attribute("id");
                                    const char *init_point = e_lane->Attribute("init_point");
                                    const char *end_point = e_lane->Attribute("end_point");
                                    const char *block = e_lane->Attribute("block");
                                    
                                    if (!segmentId)   throw MissingAttribute(std::string("link ") + linkId + " lane " + laneId, e_lane, "id");
                                    if (!init_point)   throw MissingAttribute(std::string("link ") + linkId + " lane " + laneId, e_lane, "init_point");
                                    if (!end_point)   throw MissingAttribute(std::string("link ") + linkId + " lane " + laneId, e_lane, "end_point");
                                    if (!block)   throw MissingAttribute(std::string("link ") + linkId + " lane " + laneId, e_lane, "block");

                                    bool blocked = a_to_bool(block);

                                    const std::string laneOwner = linkOwner + " lane " + laneId;
                                    InputSegment demoSegment(
                                        static_cast<std::size_t>(WholeNumber(laneOwner, e_lane, "id")),
                                        blocked,
                                        Number(laneOwner, e_lane, "init_point"),
                                        Number(laneOwner, e_lane, "end_point"));
                                    demoLane.PushSegment(demoSegment);
                                }

                                else if (elementName == "line")
                                {
                                    demoLane.PushRightLine(ParseLaneLine(
                                        e_lane, linkId, laneId, right_lane_id, linkLengthValue));
                                }
                            }
                            CheckLaneLinesDoNotOverlap(demoLane, linkId, laneId);

                            demoLane.MergeShortResidualCell();
                            demoLink.PushLaneId(demoLane);
                        }
                    }

                    if (demoLink.GetType() == "return")
                        m_returnLinks.push_back(demoLink);

                    m_links.push_back(demoLink);
                }
            }
        }
    }
    doc.Clear();

    if (dedicatedFound != dedicated.GetLanes().size())
    {
        for (const auto& [key, rule] : dedicated.GetLanes())
        {
            bool exists = false;
            for (const auto& link : m_links)
                if (link.GetID() == key.first)
                    for (const auto& lane : link.GetLaneVector())
                        exists = exists || lane.GetID() == key.second;
            if (!exists)
                throw std::runtime_error("dedicatedLane.xml: link " + std::to_string(key.first) + " lane "
                                         + std::to_string(key.second) + " is not in network.xml");
        }
    }
};

bool a_to_bool(const char* val)
{
    bool temp = false;
    if (strcmp(val, "True") == 0)
    {
        temp = true;
    }
    else if (strcmp(val, "False") == 0)
    {
        temp = false;
    }
    // else
    // {
    //     assert(false);
    // }
    return temp;
}

std::vector<std::pair<double, double>> ParseShapePoints(const char* val)
{
    std::vector<std::pair<double, double>> shapePoints;
    if (val == nullptr)
        return shapePoints;

    std::stringstream ss(val);
    std::string token;
    while (ss >> token)
    {
        const auto commaPos = token.find(',');
        if (commaPos == std::string::npos)
            continue;

        const std::string xStr = token.substr(0, commaPos);
        const std::string yStr = token.substr(commaPos + 1);
        if (xStr.empty() || yStr.empty())
            continue;

        shapePoints.emplace_back(std::stod(xStr), std::stod(yStr));
    }

    return shapePoints;
}

InputLaneLine ParseLaneLine(const TiXmlElement* e, const char* linkId, const char* laneId,
                            const char* rightLaneId, double linkLength)
{
    const std::string where = std::string("network.xml: link ") + linkId + " lane " + laneId + " <line>: ";
    const char* side = e->Attribute("side");
    const char* init = e->Attribute("init_point");
    const char* end = e->Attribute("end_point");
    const char* type = e->Attribute("type");
    if (!side || std::string(side) != "right")
        throw std::runtime_error(where + "side should be \"right\" (each boundary is written on the lane to its left)");
    if (std::string(rightLaneId) == "None")
        throw std::runtime_error(where + "the rightmost lane has no boundary to its right");
    if (!init || !end)
        throw std::runtime_error(where + "needs init_point and end_point");
    if (!type || (std::string(type) != "dashed" && std::string(type) != "solid"
                  && std::string(type) != "dashed_solid" && std::string(type) != "solid_dashed"))
        throw std::runtime_error(where + "type should be dashed, solid, dashed_solid or solid_dashed, got '"
                                 + (type ? type : "") + "'");
    const std::string owner = std::string("link ") + linkId + " lane " + laneId;
    InputLaneLine line;
    line.InitPoint = Number(owner, e, "init_point");
    line.EndPoint = Number(owner, e, "end_point");
    line.Type = type;
    // Link lengths are rounded in network.xml; allow a few centimetres past the end.
    if (!(line.InitPoint >= 0.0) || !(line.EndPoint > line.InitPoint) || line.EndPoint > linkLength + 0.05)
        throw std::runtime_error(where + "needs 0 <= init_point < end_point <= link length ("
                                 + std::to_string(linkLength) + " m), got " + init + " - " + end);
    return line;
}

void CheckLaneLinesDoNotOverlap(InputLane& lane, const char* linkId, const char* laneId)
{
    auto lines = lane.GetRightLines();
    std::sort(lines.begin(), lines.end(),
              [](const InputLaneLine& a, const InputLaneLine& b) { return a.InitPoint < b.InitPoint; });
    for (std::size_t i = 1; i < lines.size(); ++i)
        if (lines[i].InitPoint < lines[i - 1].EndPoint - 1e-6)
            throw std::runtime_error(std::string("network.xml: link ") + linkId + " lane " + laneId
                                     + " <line>: stretches overlap at " + std::to_string(lines[i].InitPoint) + " m");
}

void SetCellAttrs(const InputLink& parentLink, InputCell& cell)
{
    cell.freeFlowSpeed = parentLink.freeFlowSpeed;
    cell.maxSpeed = parentLink.maxSpeed;
    cell.minSpeed = parentLink.minSpeed;
    cell.maxVehicle = parentLink.maxVehicle;
    cell.qMax = parentLink.qMax;
    cell.waveSpeed = parentLink.waveSpeed;
    cell.width = -1;
}
}  // namespace NextSimIO
