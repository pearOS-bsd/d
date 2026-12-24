/* SPDX-License-Identifier: BSD-2-Clause.  What FreeBSD libcrypt (upstream/freebsd-libcrypt) needs from a system header, on libSystem. */
#pragma once
/* CommonCrypto's CC_SHA512 under the names of FreeBSD's libmd, through pointers that od_api.c fills with dlsym at the first password check:
 * opendirectoryd links only libSystem, and a root without CommonCrypto keeps its accounts (no password is accepted there) */
typedef struct { unsigned long long count[2]; unsigned long long hash[8]; unsigned long long wbuf[16]; } SHA512_CTX;	/* CC_SHA512_CTX */
extern int (*pear_SHA512_Init)(SHA512_CTX *);
extern int (*pear_SHA512_Update)(SHA512_CTX *, const void *, unsigned int);
extern int (*pear_SHA512_Final)(unsigned char *, SHA512_CTX *);
#define SHA512_Init(c) pear_SHA512_Init(c)
#define SHA512_Update(c, d, n) pear_SHA512_Update(c, d, (unsigned int)(n))
#define SHA512_Final(o, c) pear_SHA512_Final(o, c)
