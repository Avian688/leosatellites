//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
// 
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Lesser General Public License for more details.
// 
// You should have received a copy of the GNU Lesser General Public License
// along with this program.  If not, see http://www.gnu.org/licenses/.
// 
#include "LeoIpv4.h"
#include "LeoKPathRouteTag.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <sstream>

#include <inet/common/ModuleAccess.h>
#include <inet/networklayer/common/IpProtocolId_m.h>
#include <inet/networklayer/common/L3Tools.h>
#include <inet/networklayer/ipv4/IcmpHeader.h>
#include <inet/transportlayer/tcp_common/TcpHeader.h>
#include "../../applications/pingapp/KShortestPathPingIdentifier.h"
#include "../configurator/ipv4/LeoIpv4NetworkConfigurator.h"

namespace inet {

static bool getKPathPingSelection(const Packet *packet, const Ptr<const Ipv4Header>& ipv4Header,
                                  int& pathGroup, int& pathIndex)
{
    if (ipv4Header->getProtocolId() != IP_PROT_ICMP)
        return false;
    const auto& icmpHeader = packet->peekDataAt<IcmpHeader>(B(ipv4Header->getHeaderLength()));
    int identifier = -1;
    if (icmpHeader->getType() == ICMP_ECHO_REQUEST) {
        const auto& echoRequest = dynamicPtrCast<const IcmpEchoRequest>(icmpHeader);
        if (echoRequest == nullptr)
            return false;
        identifier = echoRequest->getIdentifier();
    }
    else if (icmpHeader->getType() == ICMP_ECHO_REPLY) {
        const auto& echoReply = dynamicPtrCast<const IcmpEchoReply>(icmpHeader);
        if (echoReply == nullptr)
            return false;
        identifier = echoReply->getIdentifier();
    }
    else
        return false;
    return decodeKPathPingIdentifier(identifier, pathGroup, pathIndex);
}

Define_Module(LeoIpv4);
Register_Class(LeoKPathRouteTag);

LeoIpv4::LeoIpv4()
{
}

LeoIpv4::~LeoIpv4()
{
//    for (auto it : nextHops)
//        delete it.second;
}

void LeoIpv4::initialize(int stage)
{
    Ipv4::initialize(stage);
    if (stage == INITSTAGE_LOCAL) {
        configurator = dynamic_cast<LeoIpv4NetworkConfigurator *>(getParentModule()->getParentModule()->getParentModule()->getSubmodule("configurator"));
        kPathTcpPathGroup = par("kPathTcpPathGroup");
        std::istringstream groups(par("kPathTcpPathGroups").stdstringValue());
        int group;
        while (groups >> group) {
            if (group < 0)
                throw cRuntimeError("kPathTcpPathGroups requires nonnegative group indices");
            kPathTcpPathGroups.push_back(group);
        }
        if (!groups.eof())
            throw cRuntimeError("kPathTcpPathGroups requires whitespace-separated group indices");
        kPathTcpClientPort = par("kPathTcpClientPort");
        kPathTcpServerPort = par("kPathTcpServerPort");
        kPathTcpSubflows = par("kPathTcpSubflows");
        std::istringstream ranks(par("kPathTcpRankMap").stdstringValue());
        for (std::string token; ranks >> token;) {
            int rank;
            const auto end = token.data() + token.size();
            const auto parsed = std::from_chars(token.data(), end, rank);
            if (parsed.ec != std::errc() || parsed.ptr != end || rank < 1)
                throw cRuntimeError("kPathTcpRankMap requires whitespace-separated positive ranks");
            kPathTcpRankMap.push_back(rank);
        }
        if (!kPathTcpRankMap.empty() && static_cast<int>(kPathTcpRankMap.size()) != kPathTcpSubflows)
            throw cRuntimeError("kPathTcpRankMap requires one saved rank per kPathTcpSubflows slot");
        if ((kPathTcpPathGroup >= 0 || !kPathTcpPathGroups.empty()) && (kPathTcpSubflows < 1 ||
                kPathTcpClientPort < 1 || kPathTcpServerPort < 1 ||
                kPathTcpClientPort > 65535 - kPathTcpSubflows ||
                kPathTcpServerPort > 65535 - kPathTcpSubflows ||
                std::abs(kPathTcpClientPort - kPathTcpServerPort) <= kPathTcpSubflows))
            throw cRuntimeError("Invalid or overlapping K-path TCP port ranges");
    }
    if (stage == INITSTAGE_LAST && (kPathTcpPathGroup >= 0 || !kPathTcpPathGroups.empty()) &&
            (configurator == nullptr || !configurator->isKPathPingRoutingEnabled()))
        throw cRuntimeError("K-path TCP selection requires configurator.kPathPingRouting=true (loaded snapshots)");
    if (stage == INITSTAGE_LAST) {
        for (int group : kPathTcpPathGroups)
            if (group >= configurator->getKPathPingGroupCount())
                throw cRuntimeError("kPathTcpPathGroups contains unknown endpoint group %d", group);
        if (!kPathTcpRankMap.empty()) {
            if (kPathTcpPathGroup < 0 && kPathTcpPathGroups.empty())
                throw cRuntimeError("kPathTcpRankMap requires a configured K-path TCP endpoint group");
            if (*std::max_element(kPathTcpRankMap.begin(), kPathTcpRankMap.end()) > configurator->par("numOfKPaths").intValue())
                throw cRuntimeError("kPathTcpRankMap ranks must be within configurator.numOfKPaths");
        }
    }
}

bool LeoIpv4::getKPathTcpSelection(const Packet *packet, const Ptr<const Ipv4Header>& header,
                                  int destinationNodeId, int& pathGroup, int& pathIndex) const
{
    if ((kPathTcpPathGroup < 0 && kPathTcpPathGroups.empty()) || header->getProtocolId() != IP_PROT_TCP)
        return false;
    const int source = header->getSrcAddress().isUnspecified() ? nodeId :
        configurator->getModuleIdFromIpAddress(header->getSrcAddress().getInt());
    int selectedGroup = kPathTcpPathGroup;
    if (!kPathTcpPathGroups.empty()) {
        selectedGroup = -1;
        for (int candidate : kPathTcpPathGroups) {
            const int candidatePeer = configurator->getKPathPingPeerNodeId(candidate, destinationNodeId);
            const int sourcePeer = configurator->getKPathPingPeerNodeId(candidate, source);
            if ((destinationNodeId >= 0 ? candidatePeer >= 0 : sourcePeer >= 0) &&
                    (source < 0 || sourcePeer >= 0) &&
                    (source < 0 || destinationNodeId < 0 || source == candidatePeer)) {
                selectedGroup = candidate;
                break;
            }
        }
        if (selectedGroup < 0)
            return false; // Other terminal pairs retain ordinary shortest-path routing.
    }
    const int peer = configurator->getKPathPingPeerNodeId(selectedGroup, destinationNodeId);
    // Detaching an access link temporarily removes its IP-to-node mapping.
    // Keep recognizing the reserved TCP port pairs during that outage: the
    // saved-route lookup will drop packets until the endpoint is reachable.
    // Known addresses must still belong to the configured endpoint pair.
    if ((destinationNodeId >= 0 && peer < 0) ||
            (source >= 0 && configurator->getKPathPingPeerNodeId(selectedGroup, source) < 0) ||
            (source >= 0 && destinationNodeId >= 0 && source != peer))
        return false;
    // Selecting a TCP rank from a noninitial fragment is impossible. The
    // experiment uses MSS 1200; fail explicitly if its MTU contract is broken.
    if (header->getFragmentOffset() != 0 || header->getMoreFragments())
        throw cRuntimeError("K-path TCP routing requires unfragmented packets; reduce TCP MSS");
    const auto& tcpHeader = packet->peekDataAt<tcp::TcpHeader>(B(header->getHeaderLength()));
    const int forwardRank = tcpHeader->getSrcPort() - kPathTcpClientPort;
    const int reverseRank = tcpHeader->getDestPort() - kPathTcpClientPort;
    int rank = -1;
    if (forwardRank >= 0 && forwardRank <= kPathTcpSubflows &&
            tcpHeader->getDestPort() == kPathTcpServerPort + forwardRank)
        rank = forwardRank;
    else if (reverseRank >= 0 && reverseRank <= kPathTcpSubflows &&
            tcpHeader->getSrcPort() == kPathTcpServerPort + reverseRank)
        rank = reverseRank;
    if (rank < 0)
        throw cRuntimeError("TCP ports for the selected K-path endpoint pair do not match its configured port mapping");
    pathGroup = selectedGroup;
    const int slot = std::max(1, rank);
    pathIndex = kPathTcpRankMap.empty() ? slot : kPathTcpRankMap[slot - 1];
    return true;
}

void LeoIpv4::setNodeId(int id)
{
    nodeId = id;
}
void LeoIpv4::addKNextHop(int k, int destNode, int nextInterfaceID)
{
    if (k == 1) {
        if (destNode >= static_cast<int>(primaryNextHopInterfaces.size()))
            primaryNextHopInterfaces.resize(destNode + 1, 0);
        primaryNextHopInterfaces[destNode] = nextInterfaceID;
    }
    else {
        kNextHops[k][destNode] = nextInterfaceID;
    }
}

void LeoIpv4::addNextHop(uint32_t destinationAddr, uint32_t nextInterfaceID)
{
    nextHops[destinationAddr] = nextInterfaceID;
}

void LeoIpv4::clearNextHops(){
    nextHops.clear();
    kNextHops.clear();
    std::fill(primaryNextHopInterfaces.begin(), primaryNextHopInterfaces.end(), 0);
}

void LeoIpv4::replacePrimaryNextHopInterfaces(std::vector<int>& nextInterfaces)
{
    // The active forwarding path uses this dense table. Swapping also lets the
    // configurator reuse the previous table's allocation on the next update.
    primaryNextHopInterfaces.swap(nextInterfaces);
    nextHops.clear();
    kNextHops.clear();
}

void LeoIpv4::setPrimaryNextHopInterface(int destinationNode, int nextInterfaceID)
{
    if (destinationNode < 0)
        throw cRuntimeError("Negative destination node in primary next-hop update: %d", destinationNode);
    if (destinationNode >= static_cast<int>(primaryNextHopInterfaces.size()))
        primaryNextHopInterfaces.resize(destinationNode + 1, 0);
    primaryNextHopInterfaces[destinationNode] = nextInterfaceID;
}

void LeoIpv4::routeUnicastPacket(Packet *packet)
{
    //std::cout << "Routing Unicast Packet: " << packet->str() << endl;
    const NetworkInterface *fromIE = getSourceInterface(packet);
    const NetworkInterface *destIE = getDestInterface(packet);
    bool hopFound = false;
    // Initial Syn packet does not have either source or dest interface set
    Ipv4Address nextHopAddress = getNextHop(packet);

    const auto& ipv4Header = packet->peekAtFront<Ipv4Header>();
    Ipv4Address destAddr = ipv4Header->getDestAddress();
    EV_INFO << "Routing " << packet << " with destination = " << destAddr << ", ";
    //std::cout << "Routing " << packet << " with destination = " << destAddr << ", ";
    // if output port was explicitly requested, use that, otherwise use Ipv4 routing
    //if (destIE) {
        if (destIE != nullptr)
            EV_DETAIL << "using manually specified output interface " << destIE->getInterfaceName() << "\n";
        // and nextHopAddr remains unspecified
        //if (!nextHopAddress.isUnspecified()) {
            // do nothing, next hop address already specified
        //}
//        // special case ICMP reply
//        else if (destIE->isBroadcast()) {
//            // if the interface is broadcast we must search the next hop
//            const Ipv4Route *re = rt->findBestMatchingRoute(destAddr);
//            int interfaceID = nextHops[destAddr.getInt()];
//            if (interfaceID && interfaceID == destIE->getInterfaceId()) {
//                packet->addTagIfAbsent<NextHopAddressReq>()->setNextHopAddress(re->getGateway());
//            }
//        }
    //}
    //else {
        // use Ipv4 routing (lookup in routing table)
    const auto pinned = ipv4Header->findTag<LeoKPathRouteTag>();
    int modId = pinned ? pinned->destinationNodeId :
        configurator->getModuleIdFromIpAddress(destAddr.getInt());

    const int currentNodeType = configurator->getNodeTypeCode(nodeId);
    const int destinationNodeType = configurator->getNodeTypeCode(modId);
    int pathGroup = -1;
    int pathIndex = -1;
    const bool useKPath = pinned || getKPathTcpSelection(packet, ipv4Header, modId, pathGroup, pathIndex) ||
        (configurator->isKPathPingRoutingEnabled() &&
         getKPathPingSelection(packet, ipv4Header, pathGroup, pathIndex));
    int interfaceID = 0;
    if (useKPath) {
        if (pinned && ipv4Header->getProtocolId() == IP_PROT_TCP &&
                (ipv4Header->getFragmentOffset() != 0 || ipv4Header->getMoreFragments()))
            throw cRuntimeError("K-path TCP routing requires unfragmented packets; reduce TCP MSS");
        // Transit packets must follow the route chosen at ingress, even after a catalog update.
        auto nodes = pinned ? pinned->nodes : nullptr;
        if (!pinned && fromIE == nullptr)
            nodes = configurator->pinKPath(nodeId, modId, pathGroup, pathIndex);
        if (nodes)
            interfaceID = configurator->getPinnedKPathNextHopInterface(nodeId, modId, *nodes);
        if (interfaceID > 0 && !pinned) {
            auto header = removeNetworkProtocolHeader<Ipv4Header>(packet);
            auto tag = header->addTag<LeoKPathRouteTag>();
            tag->nodes = std::move(nodes);
            tag->destinationNodeId = modId;
            insertNetworkProtocolHeader(packet, Protocol::ipv4, header);
        }
    }
    else if (modId >= 0 && modId < static_cast<int>(primaryNextHopInterfaces.size()))
        interfaceID = primaryNextHopInterfaces[modId];
    int attachedNodeId = -1;
    int routeToAttachedNodeInterfaceId = -1;
    int endpointAttachmentInterfaceId = -1;
    int currentEndpointUplinkInterfaceId = currentNodeType == 2 ? configurator->getEndpointUplinkInterfaceId(nodeId) : -1;

    if (!useKPath && destinationNodeType == 2 && modId >= 0) {
        attachedNodeId = configurator->getGroundStationFromEndPoint(modId);
        endpointAttachmentInterfaceId = configurator->getEndpointAttachmentInterfaceId(modId);
        routeToAttachedNodeInterfaceId = (attachedNodeId >= 0 && attachedNodeId < static_cast<int>(primaryNextHopInterfaces.size())) ? primaryNextHopInterfaces[attachedNodeId] : 0;
        if (nodeId == attachedNodeId) {
            interfaceID = endpointAttachmentInterfaceId;
        }
        else if (currentNodeType == 2) {
            interfaceID = currentEndpointUplinkInterfaceId;
        }
        else {
            interfaceID = routeToAttachedNodeInterfaceId;
        }
    }
    else if (!useKPath && interfaceID <= 0 && currentNodeType == 2) {
        interfaceID = currentEndpointUplinkInterfaceId;
    }

    if (interfaceID > 0) {
        packet->addTagIfAbsent<InterfaceReq>()->setInterfaceId(interfaceID);
        hopFound = true;
    }
    else if (!useKPath) {
        EV_WARN << "\nInterface ID not found!: ID " << interfaceID << " at time: " << simTime() << endl;
        std::cout << "\nInterface ID not found!: Dest Addr " << destAddr.getInt() << " Mod ID " << modId << " ID " << interfaceID << " at time: " << simTime() << endl;
    }
    //}

    if (!hopFound) {    // no route found
        if (useKPath)
            EV_DETAIL << "selected K path is unavailable, dropping packet\n";
        else {
            EV_WARN << "unroutable, sending ICMP_DESTINATION_UNREACHABLE, dropping packet\n";
            std::cout << "unroutable, sending ICMP_DESTINATION_UNREACHABLE, dropping packet\n";
        }
        numUnroutable++;
        PacketDropDetails details;
        details.setReason(NO_ROUTE_FOUND);
        emit(packetDroppedSignal, packet, &details);
        if (useKPath)
            delete packet;
        else
            sendIcmpError(packet, fromIE ? fromIE->getInterfaceId() : -1, ICMP_DESTINATION_UNREACHABLE, 0);
    }
    else {    // fragment and send
        //std::cout << "\n Packet being routed!!" << endl;
        if (fromIE != nullptr) {
            if (datagramForwardHook(packet) != INetfilter::IHook::ACCEPT)
                return;
        }

        routeUnicastPacketFinish(packet);
    }
}

void LeoIpv4::stop()
{
    Ipv4::stop();
    nextHops.clear();
    std::fill(primaryNextHopInterfaces.begin(), primaryNextHopInterfaces.end(), 0);
}
}
