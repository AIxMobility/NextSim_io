/**
 * NextSim Captain
 * @file : NodeArr.cpp
 * @version : 1.0
 * @author : Jeyun Kim
 */

#include <iostream>
#include <NextSim_io/RunErrors.hpp>
#include <sstream>
#include <string>
#include <algorithm>

#include <NextSim_io/parser/NodeArr.hpp>
#include <NextSim_io/parser/NetworkXmlAttributes.hpp>
#include <NextSim_io/parser/ShortNodeFold.hpp>

#include <NextSim_io/tinyapi/tinystr.h>
#include <NextSim_io/tinyapi/tinyxml.h>
#include <NextSim_io/FilePath.hpp>

namespace NextSimIO
{
namespace
{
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
}

NodeArr::NodeArr()
{
    TiXmlDocument doc;
    bool loadSuccess = doc.LoadFile(NextSimIO::NetworkXMLPath.string().c_str());

    if (!loadSuccess)
    {
        NextSimIO::ReportRunError("Loading failed (NodeArr-Network.xml)");
        return;
    }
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
                const char *nodeId = e2->Attribute("id");
                const char *nodeType = e2->Attribute("type");
                const char *numConnection = e2->Attribute("num_connection");
                const char *numPort = e2->Attribute("num_port");
                const char *v2x = e2->Attribute("v2x");
                const char *center = e2->Attribute("center");
                
                if (!nodeId)   throw MissingAttribute("", e2, "id");
                if (!nodeType)   throw MissingAttribute(std::string("node ") + nodeId, e2, "type");
                if (!numConnection)   throw MissingAttribute(std::string("node ") + nodeId, e2, "num_connection");
                if (!numPort)   throw MissingAttribute(std::string("node ") + nodeId, e2, "num_port");
                const std::string nodeOwner = std::string("node ") + nodeId;
                const long nodeIdValue = static_cast<long>(WholeNumber(nodeOwner, e2, "id"));
                const int numConnectionValue = static_cast<int>(WholeNumber(nodeOwner, e2, "num_connection"));
                const int numPortValue = static_cast<int>(WholeNumber(nodeOwner, e2, "num_port"));
                if (!v2x)   v2x = "";

                std::string v2xText = v2x;
                std::transform(v2xText.begin(), v2xText.end(), v2xText.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                const bool v2xEnabled = (v2xText == "on" || v2xText == "true" || v2xText == "1");

                // keep_clear: a box junction (정차금지지대) - no vehicle may stop inside it.
                std::string keepClearText = e2->Attribute("keep_clear") ? e2->Attribute("keep_clear") : "";
                std::transform(keepClearText.begin(), keepClearText.end(), keepClearText.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                const bool keepClear = (keepClearText == "true" || keepClearText == "1" || keepClearText == "on");

                double x = 0, y = 0;
                if (center)
                {
                    std::stringstream ss(center);
                    ss >> x >> y;
                }

                auto parsePort = [](TiXmlElement *element, InputNode& targetNode) {
                    int temp = -1;

                    const char *link_id = element->Attribute("link_id");
                    // const char *direction = element->Attribute("direction");
                    const char *direction = "";
                    const char *portType = element->Attribute("type");

                    if (!link_id)   throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "link_id");
                    // if (!direction)   throw std::runtime_error ("Element should have 'direction' attribute");
                    if (!portType)   throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "type");

                    if (!strcmp (portType, "in"))
                    {
                        temp = 1;
                    }

                    port single_link(
                        static_cast<long>(WholeNumber("node " + std::to_string(targetNode.GetId()), element, "link_id")),
                        atoi(direction),
                        temp);

                    targetNode.pushLink(single_link);
                };

                auto parseConnection = [](TiXmlElement *element, InputNode& targetNode) {
                    const char *connectionId = element->Attribute("id");
                    const char *from_link = element->Attribute("from_link");
                    const char *from_lane = element->Attribute("from_lane");
                    const char *to_link = element->Attribute("to_link");
                    const char *to_lane = element->Attribute("to_lane");
                    const char *turning = element->Attribute("turning");
                    const char *length = element->Attribute("length");
                    const char *ffspeed = element->Attribute("ff_spd");
                    const char *shape = element->Attribute("shape");

                    if (!connectionId)   throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "id");
                    if (!from_link)   throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "from_link");
                    if (!from_lane)   throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "from_lane");
                    if (!to_link)   throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "to_link");
                    if (!to_lane)   throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "to_lane");
                    if (!turning)   throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "turning");
                    if (!length)   throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "length");
                    if (!ffspeed)   throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "ff_spd");

                    const char *connShape = element->Attribute("shape");
                    std::string shapeStr;
                    if (connShape) {
                        shapeStr = std::string(connShape);
                    }
                    else
                    {
                        throw MissingAttribute("node " + std::to_string(targetNode.GetId()), element, "shape");
                    }

                    const std::string owner = "node " + std::to_string(targetNode.GetId());
                    connection single_connection(
                        static_cast<long>(WholeNumber(owner, element, "id")),
                        static_cast<long>(WholeNumber(owner, element, "from_link")),
                        static_cast<long>(WholeNumber(owner, element, "from_lane")),
                        static_cast<long>(WholeNumber(owner, element, "to_link")),
                        static_cast<long>(WholeNumber(owner, element, "to_lane")),
                        turning,
                        NumberOr(owner, element, "priority", 1.0),
                        Number(owner, element, "length"),
                        NumberOr(owner, element, "width", 3.5),
                        Number(owner, element, "ff_spd"),
                        ParseShapePoints(shape));

                    targetNode.pushConnection(single_connection);
                };

                auto parseNodeChildren = [&](TiXmlElement *nodeElement, InputNode& targetNode, bool includeConnections) {
                    for (TiXmlElement *e3 = nodeElement->FirstChildElement(); e3 != NULL;
                         e3 = e3->NextSiblingElement())
                    {
                        std::string val1 = e3->Value();
                        if (val1 == "port")
                        {
                            parsePort(e3, targetNode);
                        }
                        else if (includeConnections && val1 == "connection")
                        {
                            parseConnection(e3, targetNode);
                        }
                    }
                };

                if (!strcmp (nodeType, "normal"))
                {
                    InputNode single_node(
                        0,
                        nodeIdValue,
                        numConnectionValue,
                        numPortValue,
                        v2xEnabled);

                    single_node.SetGlobalPos({x, y});
                    single_node.SetKeepClear(keepClear);
                    parseNodeChildren(e2, single_node, true);
                    m_nodes.push_back(single_node);
                    m_normalNodes.push_back(single_node);

                    single_node.FreeConnectedLinks();
                    single_node.FreeConnectedTable();
                    single_node.FreePhaseTable();
                }

                else if (!strcmp (nodeType, "intersection"))
                {
                    InputNode single_node(
                        1,
                        nodeIdValue,
                        numConnectionValue,
                        numPortValue,
                        v2xEnabled);

                    single_node.SetGlobalPos({x, y});
                    single_node.SetKeepClear(keepClear);
                    parseNodeChildren(e2, single_node, true);
                    m_nodes.push_back(single_node);
                    m_intersectionNodes.push_back(single_node);

                    single_node.FreeConnectedLinks();
                    single_node.FreeConnectedTable();
                    single_node.FreePhaseTable();
                }
                
                else if (!strcmp (nodeType, "merging"))
                {
                    InputNode single_node(
                        2, 
                        nodeIdValue,
                        numConnectionValue,
                        numPortValue,
                        v2xEnabled);

                    single_node.SetGlobalPos({x, y});
                    single_node.SetKeepClear(keepClear);
                    parseNodeChildren(e2, single_node, true);
                    m_nodes.push_back(single_node);
                    m_intersectionNodes.push_back(single_node);
                    m_mergingNodes.push_back(single_node);

                    single_node.FreeConnectedLinks();
                    single_node.FreeConnectedTable();
                }

                else if (!strcmp (nodeType, "diverging"))
                {
                    InputNode single_node(
                        3,
                        nodeIdValue,
                        numConnectionValue,
                        numPortValue,
                        v2xEnabled);

                    single_node.SetGlobalPos({x, y});
                    single_node.SetKeepClear(keepClear);
                    parseNodeChildren(e2, single_node, true);
                    m_nodes.push_back(single_node);
                    m_intersectionNodes.push_back(single_node);
                    m_divergingNodes.push_back(single_node);

                    single_node.FreeConnectedLinks();
                    single_node.FreeConnectedTable();
                }

                else if (!strcmp (nodeType, "terminal"))
                {
                    InputNode single_node(
                        4, 
                        nodeIdValue, 
                        -1,
                        numPortValue,
                        v2xEnabled);

                    single_node.SetGlobalPos({x, y});
                    single_node.SetKeepClear(keepClear);
                    parseNodeChildren(e2, single_node, false);

                    m_nodes.push_back(single_node);
                    m_terminalNodes.push_back(single_node);
                    
                    single_node.FreeConnectedLinks();
                }

                else if (!strcmp (nodeType, "garage"))
                {
                    InputNode single_node(
                        5, 
                        nodeIdValue, 
                        -1,
                        numPortValue,
                        v2xEnabled);

                    single_node.SetGlobalPos({x, y});
                    single_node.SetKeepClear(keepClear);
                    parseNodeChildren(e2, single_node, true);
                    m_nodes.push_back(single_node);
                    m_garageNodes.push_back(single_node);

                    single_node.FreeConnectedLinks();
                    single_node.FreeConnectedTable();
                }
            }
        }
    }
    doc.Clear();
};

void NodeArr::ShowArr()
{
    if (m_nodes.size() == 0)
    {
        std::cout << "ITS EMPTY" << std::endl;
    }

    for (size_t i = 0; i < m_nodes.size(); i++)
    {
        std::cout << m_nodes[i].GetId() << " " << m_nodes[i].GetNumConn() << " "
                  << m_nodes[i].GetNumLink() << std::endl;

        // Example:: Getting the first connection ID of each intersection
        std::cout << "connID :" << m_nodes[i].GetConnections()[0].GetConnId()
                  << std::endl;
    }
}
} // namespace NextSimIO