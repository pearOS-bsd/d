/* SPDX-License-Identifier: BSD-2-Clause.  What FreeBSD libcrypt (upstream/freebsd-libcrypt) needs from a system header, on libSystem. */
#pragma once
/* CommonCrypto's CC_SHA512 (libSystem) under the names of FreeBSD's libmd */
typedef struct { unsigned long long count[2]; unsigned long long hash[8]; unsigned long long wbuf[16]; } SHA512_CTX;	/* CC_SHA512_CTX */
extern int CC_SHA512_Init(SHA512_CTX *);
extern int CC_SHA512_Update(SHA512_CTX *, const void *, unsigned int);
extern int CC_SHA512_Final(unsigned char *, SHA512_CTX *);
#define SHA512_Init(c) CC_SHA512_Init(c)
#define SHA512_Update(c, d, n) CC_SHA512_Update(c, d, (unsigned int)(n))
#define SHA512_Final(o, c) CC_SHA512_Final(o, c)
