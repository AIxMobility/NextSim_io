/**
 * NextSim Captain
 * @file GraphArr.cpp
 * @version 1.0
 * @author Dongheon Lee
 */

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <algorithm>
#include <NextSim_io/parser/ShortNodeFold.hpp>
#include <unordered_set>

#include <NextSim_io/parser/DedicatedLaneArr.hpp>
#include <NextSim_io/parser/GraphArr.hpp>
#include <NextSim_io/parser/NetworkXmlAttributes.hpp>

#include <NextSim_io/tinyapi/tinystr.h>
#include <NextSim_io/tinyapi/tinyxml.h>
#include <NextSim_io/FilePath.hpp>

namespace NextSimIO
{
namespace
{
void ThrowLoadFailure(const TiXmlDocument& doc)
{
    throw std::runtime_error("network.xml could not be read (" + NextSimIO::NetworkXMLPath.string() +
                             "): " + doc.ErrorDesc());
}
}  // namespace

VertexArr::VertexArr()
{
    TiXmlDocument doc;
    bool loadSuccess = doc.LoadFile(NextSimIO::NetworkXMLPath.string().c_str());

    if (!loadSuccess)
        ThrowLoadFailure(doc);
    FoldShortNormalNodes(doc);

    TiXmlElement *root = doc.FirstChildElement();

    for (TiXmlElement *e = root->FirstChildElement(); e != NULL;
         e = e->NextSiblingElement())
    {
        std::string elemName2 = e->Value();

        if (elemName2 == "nodes")
        {
            for (TiXmlElement *e2 = e->FirstChildElement(); e2 != NULL;
            e2 = e2->NextSiblingElement())
            {
                const long long vertexid = WholeNumber("", e2, "id");
                const std::string owner = "node " + std::to_string(vertexid);
                const char *type = RequiredAttribute(owner, e2, "type");
                const char *center = e2->Attribute("center");

                int nodeType;
                if (!strcmp(type, "normal")){
                    nodeType = 0;
                }
                else if (!strcmp(type, "intersection")){
                    nodeType = 1;
                }
                else if (!strcmp(type, "merging")){
                    nodeType = 2;
                }
                else if (!strcmp(type, "diverging")){
                    nodeType = 3;
                }
                else if (!strcmp(type, "terminal")){
                    nodeType = 4;
                }
                else if (!strcmp(type, "garage")){
                    nodeType = 5;
                }
                else if (!strcmp(type, "return")){
                    nodeType = 6;
                }
                else{
                    throw std::runtime_error ("Invalid node type");
                }

                InputGraphVertex single_vertex(
                    vertexid,
                    nodeType,
                    0.0,
                    0);
                
                double xcoord = 0.0;
                double ycoord = 0.0;
                if (center)
                {
                    std::istringstream iss(center);
                    std::string x, y;
                    if (std::getline(iss, x, ' ') && std::getline(iss, y))
                    {
                        xcoord = atof(x.c_str());
                        ycoord = atof(y.c_str());
                    }
                    else
                    {
                        throw std::runtime_error ("Invalid center format");
                    }
                }
                else
                {
                    xcoord = Number(owner, e2, "x_coord");
                    ycoord = Number(owner, e2, "y_coord");
                }

                VertexCoord single_coord(xcoord, ycoord);

                single_vertex.SetCoordinates({single_coord});

                for (TiXmlElement *e3 = e2->FirstChildElement(); e3 != NULL;
                    e3 = e3->NextSiblingElement())
                {
                    std::string val1 = e3->Value();
                    if (val1 == "port")
                    {
                        int temp = -1;

                        const long long link_id = WholeNumber(owner, e3, "link_id");
                        // const char *direction = e3->Attribute("direction");
                        const char *direction = "";
                        const char *portType = RequiredAttribute(owner, e3, "type");

                        if (!strcmp (portType, "in"))
                        {
                            temp = 1;
                        }

                        port single_link(
                            link_id,
                            atoi(direction),
                            temp);

                        single_vertex.pushLink(single_link);
                    }

                    else if (val1 == "connection")
                    {
                        const char *turning = e3->Attribute("turning");

                        ConnectionInfo NewconnectionInfo(
                            WholeNumber(owner, e3, "from_link"),
                            WholeNumber(owner, e3, "to_link"),
                            WholeNumber(owner, e3, "from_lane"),
                            WholeNumber(owner, e3, "to_lane"),
                            Number(owner, e3, "length"),
                            Number(owner, e3, "ff_spd"),
                            turning == nullptr ? "" : turning);
                        
                        single_vertex.pushConnectionInfo(NewconnectionInfo);
                    }
                }
                m_vertices.push_back(single_vertex);

                single_vertex.FreeLinks();
            }
        }
    }

    for (auto &vertex : m_vertices)
    {
        m_vertexInfo[vertex.GetId()] = vertex;

        if (vertex.GetType() == 4)
        {
            if (vertex.GetLinks().empty())
                throw std::runtime_error("Terminal node " + std::to_string(vertex.GetId()) +
                                         " has no port");
            if (vertex.GetLinks()[0].GetType() == -1)
            {
                m_sourceTerminals.emplace_back(vertex.GetId());
            }
            else if (vertex.GetLinks()[0].GetType() == 1)
            {
                m_sinkTerminals.emplace_back(vertex.GetId());
            }
        }
    }

    doc.Clear();
}; // VertexArr::VertexArr

ArcArr::ArcArr()
{
    TiXmlDocument doc;
    bool loadSuccess = doc.LoadFile(NextSimIO::NetworkXMLPath.string().c_str());

    if (!loadSuccess)
        ThrowLoadFailure(doc);
    FoldShortNormalNodes(doc);

    TiXmlElement* root = doc.FirstChildElement();
    const DedicatedLaneArr dedicated;

    for (TiXmlElement* elem = root->FirstChildElement(); elem != nullptr;
         elem = elem->NextSiblingElement())
    {
        std::string elemName = elem->Value();

        if (elemName == "links"){
            for (TiXmlElement* e = elem->FirstChildElement(); e != nullptr;
                 e = e->NextSiblingElement())
            {
                std::string elemName2 = e->Value();

                if (elemName2 == "link")
                {
                    const long long arcId = WholeNumber("", e, "id");
                    const std::string owner = "link " + std::to_string(arcId);
                    const double arcLength = Number(owner, e, "length");

                    InputGraphArc demoArc(
                        static_cast<std::size_t>(arcId),
                        static_cast<std::size_t>(WholeNumber(owner, e, "from_node")),
                        static_cast<std::size_t>(WholeNumber(owner, e, "to_node")),
                        static_cast<std::size_t>(WholeNumber(owner, e, "num_lane")),
                        arcLength,
                        Number(owner, e, "ff_spd")
                    );
                    
                    demoArc.SetArcCost(ArcCost(0, arcLength, 0, 0));

                    std::vector<int> availableLanes = {};
                    for (TiXmlElement* laneElem = e->FirstChildElement(); laneElem != nullptr;
                         laneElem = laneElem->NextSiblingElement())
                    {
                        if (std::string(laneElem->Value()) != "lane")
                            continue;
                        const long long laneId = WholeNumber(owner, laneElem, "id");
                        const std::string laneOwner = owner + " lane " + std::to_string(laneId);
                        bool isBlock = false;
                        for (TiXmlElement* segElem = laneElem->FirstChildElement(); segElem != nullptr;
                             segElem = segElem->NextSiblingElement())
                        {
                            std::string name = segElem->Value();
                            if (name == "line" && segElem->Attribute("init_point") && segElem->Attribute("end_point"))
                            {
                                InputLaneLine line;
                                line.InitPoint = Number(laneOwner, segElem, "init_point");
                                line.EndPoint = Number(laneOwner, segElem, "end_point");
                                line.Type = segElem->Attribute("type") ? segElem->Attribute("type") : "dashed";
                                demoArc.PushRightLine(static_cast<int>(laneId), line);
                            }
                            else if (name == "segment")
                            {
                                const char *block = RequiredAttribute(laneOwner, segElem, "block");
                                if (strcmp(block, "True") == 0
                                    && std::abs(Number(laneOwner, segElem, "end_point") - arcLength) < 3)
                                    isBlock = true;
                            }
                            else continue;
                        }

                        if (!isBlock)
                        {
                            const std::string laneAccessType = dedicated.AccessType(
                                static_cast<std::size_t>(arcId),
                                static_cast<std::size_t>(laneId),
                                laneElem->Attribute("laneAccessType"));

                            if (laneAccessType == "All") {
                                availableLanes.push_back(static_cast<int>(laneId));
                            }
                            else {
                                demoArc.PushPTLaneList(static_cast<int>(laneId));
                                if (dedicated.IsStrict(static_cast<std::size_t>(arcId),
                                                       static_cast<std::size_t>(laneId),
                                                       laneElem->Attribute("laneAccessType")))
                                    demoArc.PushStrictLane(static_cast<int>(laneId));
                            }
                        }
                    }

                    demoArc.SetAvailableLanes(availableLanes);

                    m_arcs.push_back(demoArc);
                }
            }
        }
    }

    for (auto &arc : m_arcs)
    {
        m_arcInfo[arc.GetID()] = arc;
    }

    doc.Clear();
}; // ArcArr::ArcArr

Graph::Graph(ArcArr arcArr, VertexArr vertexArr)
{
    std::vector<InputGraphVertex> vertices = vertexArr.GetVertices();
    std::unordered_map<int, InputGraphArc> arcInfo = arcArr.GetArcInfo();

    m_arcToArc.clear();

    // The route generator looks up both end nodes of every link; a missing one aborted it
    // with a bare unordered_map::at.
    std::unordered_set<std::size_t> vertexIds;
    for (auto &vertex : vertices)
        vertexIds.insert(static_cast<std::size_t>(vertex.GetId()));
    for (auto &[linkId, arc] : arcInfo)
    {
        for (std::size_t nodeId : {arc.GetFromNode(), arc.GetToNode()})
        {
            if (vertexIds.count(nodeId) == 0)
                throw std::runtime_error("Link " + std::to_string(linkId) + ": node " + std::to_string(nodeId) +
                                         " is not in network.xml");
        }
    }

    for (auto &vertex : vertices)
    {
        for (const auto &port : vertex.GetLinks())
        {
            if (arcInfo.count(port.GetLinkId()) == 0)
                throw std::runtime_error("Node " + std::to_string(vertex.GetId()) +
                                         ": port link " + std::to_string(port.GetLinkId()) +
                                         " is not in network.xml");
        }
        std::vector<ConnectionInfo> linkConnections = vertex.GetConnectionInfo();
        for (auto &conn : linkConnections)
        {
            int fromLink = conn.GetFromLink();
            int fromLane = conn.GetFromLane();
            int toLink = conn.GetToLink();
            int toLane = conn.GetToLane();

            for (int linkId : {fromLink, toLink})
            {
                if (arcInfo.count(linkId) == 0)
                    throw std::runtime_error("Node " + std::to_string(vertex.GetId()) +
                                             ": connection link " + std::to_string(linkId) +
                                             " is not in network.xml");
            }
            InputGraphArc &fromLinkInfo = arcInfo.at(fromLink);
            InputGraphArc &toLinkInfo = arcInfo.at(toLink);
            std::vector<int> fromLinkAvailableLanes = fromLinkInfo.GetAvailableLanes();
            std::vector<int> toLinkAvailableLanes = toLinkInfo.GetAvailableLanes();

            // A link with dedicated lanes only is not for cars at all (no through traffic).
            if (fromLinkAvailableLanes.empty() || toLinkAvailableLanes.empty())
            {
                continue;
            }

            // Mixing-allowed dedicated lanes count: a turn made only from or into a
            // bus lane is still a car movement. Strict lanes (tram tracks) do not.
            if (!fromLinkInfo.IsCarUsableLane(fromLane) && !toLinkInfo.IsCarUsableLane(toLane))
            {
                continue;
            }

            if(std::find(m_arcToArc[fromLink].begin(), m_arcToArc[fromLink].end(), toLink) == m_arcToArc[fromLink].end())
            {
                m_arcToArc[fromLink].emplace_back(toLink);
            }
        }
    }
}; // Graph::Graph

} // namespace NextSimIO
