/* SPDX-License-Identifier: BSD-2-Clause.  What FreeBSD libcrypt (upstream/freebsd-libcrypt) needs from a system header, on libSystem. */
#pragma once
/* CommonCrypto's CC_SHA256 (libSystem) under the names of FreeBSD's libmd */
typedef struct { unsigned int count[2]; unsigned int hash[8]; unsigned int wbuf[16]; } SHA256_CTX;	/* CC_SHA256_CTX */
extern int CC_SHA256_Init(SHA256_CTX *);
extern int CC_SHA256_Update(SHA256_CTX *, const void *, unsigned int);
extern int CC_SHA256_Final(unsigned char *, SHA256_CTX *);
#define SHA256_Init(c) CC_SHA256_Init(c)
#define SHA256_Update(c, d, n) CC_SHA256_Update(c, d, (unsigned int)(n))
#define SHA256_Final(o, c) CC_SHA256_Final(o, c)
