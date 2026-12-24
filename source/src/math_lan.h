// Select the same physical LAN for the receiver ID and UxPlay's IPv4 responder.
// Include after winsock2.h and iphlpapi.h.
#pragma once
#include <netioapi.h>

typedef struct {
    ULONG index;
    ULONG address;
    BYTE mac[6];
} MathLan;

static inline MathLan math_lan(void) {
    MathLan lan = {0};
    ULONG size = 16384, best = ~0UL;
    IP_ADAPTER_ADDRESSES *list = NULL;
    for (int attempt = 0; attempt < 3; ++attempt) {
        list = (IP_ADAPTER_ADDRESSES *)malloc(size);
        if (!list) return lan;
        DWORD err = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, NULL, list, &size);
        if (err == ERROR_BUFFER_OVERFLOW) { free(list); continue; }
        if (err == NO_ERROR) {
            for (IP_ADAPTER_ADDRESSES *a = list; a; a = a->Next) {
                if (a->OperStatus != IfOperStatusUp || !a->FirstGatewayAddress ||
                    a->PhysicalAddressLength != 6 || (a->Flags & IP_ADAPTER_NO_MULTICAST) ||
                    (a->IfType != IF_TYPE_ETHERNET_CSMACD && a->IfType != IF_TYPE_IEEE80211) ||
                    a->Ipv4Metric >= best) continue;
                MIB_IF_ROW2 row = {0};
                row.InterfaceIndex = a->IfIndex;
                if (GetIfEntry2(&row) || !row.InterfaceAndOperStatusFlags.HardwareInterface) continue;
                for (IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u; u = u->Next) {
                    if (u->DadState != IpDadStatePreferred || !u->Address.lpSockaddr ||
                        u->Address.lpSockaddr->sa_family != AF_INET) continue;
                    lan.address = ((struct sockaddr_in *)u->Address.lpSockaddr)->sin_addr.s_addr;
                    lan.index = a->IfIndex;
                    memcpy(lan.mac, a->PhysicalAddress, sizeof(lan.mac));
                    best = a->Ipv4Metric;
                    break;
                }
            }
        }
        free(list);
        break;
    }
    return lan;
}
