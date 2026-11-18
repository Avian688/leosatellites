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

#ifndef NETWORKLAYER_IPV4_LEOIPV4_H_
#define NETWORKLAYER_IPV4_LEOIPV4_H_

#include <inet/networklayer/ipv4/Ipv4.h>
#include <inet/networklayer/common/NextHopAddressTag_m.h>
#include <inet/linklayer/common/InterfaceTag_m.h>

#include <unordered_map>
#include <vector>

namespace inet {

class LeoIpv4NetworkConfigurator;

class INET_API LeoIpv4 : public Ipv4{
protected:
    virtual void initialize(int stage) override;
    virtual void routeUnicastPacket(Packet *packet) override;
    virtual void stop() override;
    bool getKPathTcpSelection(const Packet *packet, const Ptr<const Ipv4Header>& header,
                              int destinationNodeId, int& pathGroup, int& pathIndex) const;
    int kPathTcpPathGroup = -1;
    std::vector<int> kPathTcpPathGroups;
    int kPathTcpClientPort = 4000;
    int kPathTcpServerPort = 1000;
    int kPathTcpSubflows = 1;
    std::vector<int> kPathTcpRankMap;
    int nodeId;
    std::unordered_map<uint32_t,uint32_t> nextHops;   //Destination Address (int format) -> Interface ID
    std::vector<int> primaryNextHopInterfaces;
    std::unordered_map<int, std::unordered_map<int, int>> kNextHops;
public:
    void setNodeId(int id);
    void addKNextHop(int k, int destinationNode, int nextInterfaceID);
    void addNextHop(uint32_t destinationAddr, uint32_t nextInterfaceID);
    void clearNextHops();
    void replacePrimaryNextHopInterfaces(std::vector<int>& nextInterfaces);
    void setPrimaryNextHopInterface(int destinationNode, int nextInterfaceID);
    LeoIpv4();
    virtual ~LeoIpv4();

protected:
    LeoIpv4NetworkConfigurator* configurator;
};
}
#endif
