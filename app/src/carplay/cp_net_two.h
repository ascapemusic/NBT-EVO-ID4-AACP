/* nbt-carplay on iDrive 4 has both cp_net parts: gives the functions of the file that includes this (before cp.h) a name
 * of its own, CP_NET_NAME(f).
 * SPDX-License-Identifier: GPL-3.0-only
 */
#define net_init CP_NET_NAME(net_init)
#define net_tcp_listen CP_NET_NAME(net_tcp_listen)
#define net_accept CP_NET_NAME(net_accept)
#define net_listen_stop CP_NET_NAME(net_listen_stop)
#define net_listen_only CP_NET_NAME(net_listen_only)
#define net_listen_kind CP_NET_NAME(net_listen_kind)
#define net_recv CP_NET_NAME(net_recv)
#define net_recv_all CP_NET_NAME(net_recv_all)
#define net_send CP_NET_NAME(net_send)
#define net_set_send_timeout CP_NET_NAME(net_set_send_timeout)
#define net_udp CP_NET_NAME(net_udp)
#define net_udp_in CP_NET_NAME(net_udp_in)
#define net_udp_claim CP_NET_NAME(net_udp_claim)
#define net_recvfrom CP_NET_NAME(net_recvfrom)
#define net_sendto CP_NET_NAME(net_sendto)
#define net_peer CP_NET_NAME(net_peer)
#define net_close CP_NET_NAME(net_close)
#define net_text CP_NET_NAME(net_text)
