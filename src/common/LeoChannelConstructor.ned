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

package leosatellites.common;

simple LeoChannelConstructor
{
    parameters:
	   @class("inet::LeoChannelConstructor");
	   string addressBase = default("10.0.0.0");    // start of address range from which to automatically assign an address to the autoassignInterfaces
       string netmask = default("255.0.0.0"); 
       double replayStart @unit(s) = default(0s); // Single orbit/topology/route offset; positive starts require a captured state.
       double captureReplayAt @unit(s) = default(-1s); // Capture just before this original time; -1 disables capture.
       string replayStateFile = default(""); // Capture output or replay input (.leoreplay).
       double dataRate @unit(bps) = default(10Mbps);
       double userTerminalDataRate @unit(bps) = default(dataRate);
       bool userTerminalDropTail = default(false); // Use DropTail at both ends of terminal access links.
       double sharedIslBudget @unit(bps) = default(0bps);
       string sharedIslRanks = default(""); // One-based saved ranks sharing the budget.
       string sharedIslPathGroups = default(""); // Zero-based groups, in canonical endpoint order.
       int queueSize = default(1000); // Default packet capacity; explicit ppp[*].queue.packetCapacity takes precedence. -1 means unlimited.
       string interfaceType = default("leosatellites.linklayer.ppp.PppInterfaceMutable"); // Select queues with ppp[*].queue.typename; no custom interface is needed.
       string handoverOracleModule = default("^.handoverOracle"); // Optional UserTerminalHandoverOracle module.
       double userTerminalUpdateInterval @unit(s) = default(15s);
       double userTerminalSampleInterval @unit(s) = default(1s);
       double userTerminalHandoverDowntime @unit(s) = default(50ms); // Fallback if RTT-based handover downtime cannot be computed.
}
