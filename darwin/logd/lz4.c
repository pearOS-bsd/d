// SPDX-License-Identifier: BSD-2-Clause
// LZ4 block compression (greedy, one hash table), for the "bv41" blocks of tracev3 chunksets.
#include "logd.h"

static size_t length(uint8_t *o, size_t v) { size_t n = 0; for (; v >= 255; v -= 255) o[n++] = 255; o[n++] = (uint8_t)v; return n; }

// out must hold n + n / 255 + 16 bytes
size_t lz4_compress(const uint8_t *in, size_t n, uint8_t *out)
{
	static uint32_t table[1 << 13];
	memset(table, 0, sizeof table);
	size_t i = 0, anchor = 0, o = 0;
	while (n >= 13 && i + 12 < n) {		// the last match starts 12 bytes before the end, the last 5 bytes are literals
		uint32_t v; memcpy(&v, in + i, 4);
		uint32_t h = (v * 2654435761u) >> 19;
		size_t c = table[h];
		table[h] = (uint32_t)i + 1;
		if (!c || i - (c - 1) > 0xffff || memcmp(in + c - 1, in + i, 4)) { i++; continue; }
		size_t m = c - 1, len = 4, lit = i - anchor;
		while (i + len < n - 5 && in[m + len] == in[i + len]) len++;
		uint8_t *token = out + o++;
		*token = (uint8_t)((lit < 15 ? lit : 15) << 4 | (len - 4 < 15 ? len - 4 : 15));
		if (lit >= 15) o += length(out + o, lit - 15);
		memcpy(out + o, in + anchor, lit); o += lit;
		uint16_t dist = (uint16_t)(i - m);
		memcpy(out + o, &dist, 2); o += 2;
		if (len - 4 >= 15) o += length(out + o, len - 4 - 15);
		i += len; anchor = i;
	}
	size_t lit = n - anchor;
	out[o++] = (uint8_t)((lit < 15 ? lit : 15) << 4);
	if (lit >= 15) o += length(out + o, lit - 15);
	memcpy(out + o, in + anchor, lit);
	return o + lit;
}
