/* SPDX-License-Identifier: BSD-2-Clause */
/* usernoted's user notification service (NSXPC), see unservice.m. */
#ifndef USERNOTED_UNSERVICE_H
#define USERNOTED_UNSERVICE_H
/* Starts the listeners of the service names the Mac's UserNotifications.framework connects to (both, see unservice.m).
 * Needs an NSXPC-capable Foundation.  Returns at once; the listeners run on their own queues. */
void un_service_start(void);
#endif
