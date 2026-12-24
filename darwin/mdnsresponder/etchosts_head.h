/* SPDX-License-Identifier: BSD-2-Clause */
/* build.sh puts this in front of the /etc/hosts code it cuts out of Apple's mDNSMacOSX.c */
#include <fcntl.h>
#include <netdb.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include "mDNSEmbeddedAPI.h"
#include "DNSCommon.h"
#include "uDNS.h"
#include "mdns_strict.h"
extern mDNS mDNSStorage;
#undef __DISPATCH_GROUP__	/* dnssd_front.c watches the file from the daemon's loop */
#define KQueueLock()
#define KQueueUnlock(s)
