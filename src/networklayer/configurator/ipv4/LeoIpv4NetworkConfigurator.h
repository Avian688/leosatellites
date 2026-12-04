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

#ifndef NETWORKLAYER_CONFIGURATOR_IPV4_LEOIPV4NETWORKCONFIGURATOR_H_
#define NETWORKLAYER_CONFIGURATOR_IPV4_LEOIPV4NETWORKCONFIGURATOR_H_

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <igraph.h>
#include <memory>
#include <queue>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>
#include <inet/common/Topology.h>
#include "inet/networklayer/configurator/base/L3NetworkConfiguratorBase.h"
#include <inet/networklayer/ipv4/Ipv4InterfaceData.h>

#include "../../ipv4/LeoIpv4.h"
#include "../../ipv4/LeoIpv4RoutingTable.h"
#include "LeoKShortestPaths.h"
#include "LeoKPathSnapshot.h"
#include "LeoRouteSnapshot.h"
#include "../../../mobility/SatelliteMobility.h"
#include "../../../mobility/GroundStationMobility.h"

#include <chrono> //TODO remove if not using analysing runtime

namespace inet {
class INET_API LeoIpv4NetworkConfigurator : public L3NetworkConfiguratorBase {
  private:
    enum class KPathSnapshotMode {
        Disabled,
        Generate,
        Load,
    };

protected:
    //typedef igraph_error_type_t igraph_error_t;
    virtual int numInitStages() const override { return NUM_INIT_STAGES; }
    virtual void handleMessage(cMessage *msg) override { throw cRuntimeError("this module doesn't handle messages, it runs only in initialize()"); }
    virtual void initialize(int stage) override;
    virtual void finish() override;

    virtual double computeLinkWeight(Link *link, const char *metric, cXMLElement *parameters=nullptr) override;
    virtual double computeWiredLinkWeight(Link *link, const char *metric, cXMLElement *parameters=nullptr) override;
    virtual int getNextHopInterfaceID(cModule* sourceSatellite, cModule* nextHopSatellite);
    virtual void assignIDtoModules();
    simtime_t replayStart = SIMTIME_ZERO;
    simtime_t lastEndpointChange = SIMTIME_ZERO;
    simtime_t replayLastEndpointChange = SIMTIME_ZERO;
    void restoreReplayRoutes();
    virtual bool loadConfiguration(simtime_t currentInterval);
    virtual ~LeoIpv4NetworkConfigurator();

    virtual void writeModuleIDMappingsToFile(const std::string& filename);
    virtual void verifyModuleIDMappingsFromFile(const std::string& filePath);
    virtual void updateModuleIDMappingsClientServer();
    void rebuildCurrentPathTopology();
    const leoRouting::KShortestPathFinder& getCurrentPathTopology() const { return currentPathTopology; }
    double getEndpointAccessOneWayDelayMs(int nodeId) const;
protected:
    //internal state
    Topology topology;
    bool loadFiles;
    std::vector<cModule*> nodeModules;
    std::vector<LeoIpv4*> ipv4Modules;
    leoRouting::StableRouteState stableRouteState;
    leoRouting::StableRouteState generatedRouteState;
    leoRouting::NextHopInterfaceTable nextHopInterfaces;
    bool hasGeneratedRouteSnapshot = false;
    bool allowRouteSnapshotOverwrite = false;
    bool logRouteSnapshotStats = false;
    std::uint64_t routeSnapshotFilesRead = 0;
    std::uint64_t routeSnapshotBytesRead = 0;
    std::uint64_t routeRecordsDecoded = 0;
    std::uint64_t routeOperationsApplied = 0;
    std::uint64_t routeSourceRowsRebuilt = 0;
    std::uint64_t routeEntriesResolved = 0;
    std::uint64_t kPathSnapshotFilesRead = 0;
    std::uint64_t kPathSnapshotBytesRead = 0;
    std::uint64_t kPathGroupsLoaded = 0;
    std::uint64_t kPathsLoaded = 0;
    std::uint64_t kPathNodeIdsLoaded = 0;
    std::unordered_map<cModule*, int> moduleGraphIdByModule;

    std::vector<std::pair<SatelliteMobility*, SatelliteMobility*>> satelliteISLMobilityEdges;
    std::string networkName;
    std::string configLocation;
    std::string filePrefix;
    unsigned int numOfSats;
    unsigned int numOfGS;
    unsigned int numOfClients;
    unsigned int numOfUserTerminals;
    unsigned int numOfPlanes;
    unsigned int satPerPlane;
    unsigned int numOfISLs;
    const char* linkMetric;
    std::queue<std::tuple<int, int, double>> groundStationLinks;
    int numOfKPaths;
    bool kPathsEdgeDisjoint = false;
    int kPathMaxSharedLinks = -1;
    double kPathMaxRttSpreadMs = 5;
    KPathSnapshotMode kPathSnapshotMode = KPathSnapshotMode::Disabled;
    std::string kPathSnapshotSet;
    std::string kPathCoreSnapshotProfile;
    std::vector<leoRouting::KShortestPathGroup> savedCoreKPathGroups;
    std::string kPathEndpointPairsSpec;
    bool kPathPingRouting = false;
    std::vector<std::pair<int32_t, int32_t>> configuredKPathEndpointPairs;
    using KPathCatalog = std::unordered_map<uint64_t, leoRouting::KShortestPathGroup>;
    std::shared_ptr<const KPathCatalog> currentKPathGroups = std::make_shared<const KPathCatalog>();
    int32_t nextKPathSnapshotSequence = 0;
    leoRouting::KShortestPathFinder currentPathTopology;
    std::uint64_t pathTopologyGeneration = 0;
    std::uint64_t endpointAttachmentGeneration = 0;

    std::filesystem::path getRoutingDirectory() const;
    std::filesystem::path getKPathSnapshotDirectory() const;
    std::filesystem::path getKPathSnapshotPath(simtime_t interval, bool reconnect = false) const;
    LeoIpv4 *getIpv4Module(int nodeId);
    void initializeKPathSnapshotConfiguration();
    void initializeKPathEndpointPairs();
    std::vector<leoRouting::KPathEndpointState> getConfiguredKPathEndpointStates() const;
    leoRouting::KShortestPathGroup computeCanonicalKShortestPathGroup(
        int32_t sourceEndpoint, int32_t destinationEndpoint) const;
    void generateKPathSnapshot(simtime_t interval, const leoRouting::StableRouteState& routeState,
                               bool reconnect = false);
    void loadKPathSnapshot(simtime_t interval, const leoRouting::StableRouteState& routeState,
                           bool reconnect = false);
    void extendSavedCoreKPathGroups(bool onlyMissing = false);
    void applyFullRouteState(leoRouting::StableRouteState&& candidateState);
    void applyDeltaRouteState(const leoRouting::ParsedSnapshot& snapshot);
    void writeGeneratedRouteSnapshot(const leoRouting::StableRouteState& currentState,
                                     simtime_t currentInterval);

    simtime_t currentInterval;
    igraph_vector_int_t islVec;

    std::unordered_map<std::string, int> moduleIDMap;

    std::unordered_map<int, int> routerIdMap;

    std::unordered_map<std::string, int> moduleGraphIDMap;

    std::unordered_map<int, int> endpointToNodeMap; // endPointModID → attached satellite or ground station ID
    std::unordered_map<int, int> nodeNumEndpointsMap; // attached node ID → numOfEndPoints
    std::unordered_map<int, int> endpointAttachmentInterfaceIds; // endPointModID → interface ID on attached node
    std::unordered_map<int, int> endpointUplinkInterfaceIds; // endPointModID → interface ID on endpoint

public:
    simtime_t getLastEndpointChangeTime() const { return lastEndpointChange; }
    void setReplayLastEndpointChangeTime(simtime_t originalTime) { replayLastEndpointChange = originalTime; }
    virtual void establishInitialISLs();
    virtual void updateForwardingStates(simtime_t currentInterval);
    void refreshKPathsAfterReconnect();
    virtual void generateTopologyGraph(simtime_t currentInterval);
    virtual void clearGroundStationLinks();
    virtual void addNextHopInterface(cModule* source, cModule* destination, int interfaceID);
    virtual void removeNextHopInterface(cModule* source, cModule* destination);
    virtual void addGSLinktoTopologyGraph(int gsNum, int destNum, double weight);
    virtual void fillNextHopInterfaceMap();

    virtual int getModuleIdFromIpAddress(int address);
    virtual void addIpAddressMap(int address, std::string modName);
    virtual void eraseIpAddressMap(int address);

    virtual cModule* getNodeModule(int nodeNumber);
    virtual cModule* getClientServerModule(bool client, int nodeNumber);

    virtual int getNodeModuleGraphId(std::string nodeStr);

    virtual void addIpv4NextHop(cModule* mod, int destAddr, int nextHopId);

    virtual int getGroundStationFromEndPoint(int endPointModID);

    virtual int getNodeTypeCode(int modId);

    virtual void setIpv4NodeIds();

    virtual void setGroundStationsWithEndpoints();

    virtual int getTotalEndpoints(int nodeId);

    virtual int getEndpointAttachmentInterfaceId(int nodeId);
    virtual int getEndpointUplinkInterfaceId(int nodeId);

    virtual leoRouting::KShortestPathGroup getKShortestPathGroup(
        int sourceNodeId, int destinationNodeId, int requestedPathCount = -1) const;
    virtual leoRouting::KShortestPathGroup getKShortestPathGroupForAddresses(
        int sourceAddress, int destinationAddress, int requestedPathCount = -1) const;
    virtual leoRouting::KShortestPathGroup getKPathPingPathGroup(
        int pathGroup, int sourceNodeId, int destinationNodeId, int requestedPathCount) const;
    virtual bool tryGetKPathPingPathGroup(
        int pathGroup, int sourceNodeId, int destinationNodeId, int requestedPathCount,
        leoRouting::KShortestPathGroup& result) const;
    virtual int getKPathPingPeerNodeId(int pathGroup, int endpointNodeId) const;
    int getKPathPingGroupCount() const { return static_cast<int>(configuredKPathEndpointPairs.size()); }
    std::shared_ptr<const std::vector<int32_t>> pinKPath(
        int sourceNodeId, int destinationNodeId, int pathGroup, int pathIndex) const;
    std::shared_ptr<const std::vector<int32_t>> pinKPath(int pathGroup, int pathIndex) const;
    int getPinnedKPathNextHopInterface(int currentNodeId, int destinationNodeId,
                                     const std::vector<int32_t>& nodes);
    bool isKPathPingRoutingEnabled() const { return kPathPingRouting; }
};
}
#endif /* NETWORKLAYER_CONFIGURATOR_IPV4_LEOIPV4NETWORKCONFIGURATOR_H_ */
