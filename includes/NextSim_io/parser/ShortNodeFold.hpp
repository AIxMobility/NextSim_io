//! NextSim IO
//! \file : ShortNodeFold.hpp
//! \brief Reading a short normal node as the road it is. A normal node between one link
//! in and one link out whose connections are a few metres long (where a lane is added,
//! or the road just bends) is no junction: its pieces become the end of the link before
//! it, and the node joins the two links directly, as a node with connections of
//! PlainJointLength or less already does.

#ifndef NEXTSIM_IO_SHORT_NODE_FOLD_HPP
#define NEXTSIM_IO_SHORT_NODE_FOLD_HPP

#include <set>

#include <NextSim_io/tinyapi/tinyxml.h>

namespace NextSimIO
{
//! Connections this long or shorter join two links directly (the simulation's
//! NodeParams::NormalLinkThreshold) [m]
constexpr double PlainJointLength = 1.0;

//! The longest connection of a normal node that is still read as part of the
//! road; a longer one stays a junction of its own [m]
constexpr double FoldedNodeMaxConnectionLength = 20.0;

/**
 * @details Folds the short normal nodes of a loaded network.xml, in place. A node is
 * folded when it is "normal", has one link in and one other link out, every lane
 * of the link in has a connection, no lane of the link out is fed by two
 * connections, and its longest connection is longer than PlainJointLength and at
 * most FoldedNodeMaxConnectionLength.
 *
 * Each lane of the link in is drawn on along its connection to the lane it leads
 * into (where it leads into several, a lane being added, to the middle of their
 * starts, so a vehicle taking any of them moves less than half a lane sideways
 * there); the link grows by the mean of those pieces, its last cell with it, and
 * the lane lines and segments that ran to its end run to the new end (a stop line,
 * counted from the end, stays where it was). The connections get length 0. All
 * positions counted from the start of either link stay as they were.
 *
 * Every reader of network.xml (links, nodes, the route graph) folds the document
 * it loads, so they all see the same road.
 *
 * @return The ids of the nodes folded
 */
std::set<long long> FoldShortNormalNodes(TiXmlDocument& doc);

//! The nodes folded when network.xml was last read (a Route.json written before
//! may still name their junction units)
const std::set<long long>& FoldedNormalNodes();
}  // namespace NextSimIO

#endif
