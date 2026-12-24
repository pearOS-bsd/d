/* SPDX-License-Identifier: BSD-2-Clause */
/* getifaddrs(3) of Libc (the structure of BSD) */
#ifndef PEAR_IFADDRS_H
#define PEAR_IFADDRS_H
struct ifaddrs {
	struct ifaddrs *ifa_next;
	char *ifa_name;
	unsigned int ifa_flags;
	struct sockaddr *ifa_addr, *ifa_netmask, *ifa_dstaddr;
	void *ifa_data;
};
#define ifa_broadaddr ifa_dstaddr
int getifaddrs(struct ifaddrs **);
void freeifaddrs(struct ifaddrs *);
#endif
