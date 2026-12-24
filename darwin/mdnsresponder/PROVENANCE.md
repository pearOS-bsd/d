# Provenance

| folder | origin | tag | licence |
|---|---|---|---|
| `upstream/mDNSResponder` | github.com/apple-oss-distributions/mDNSResponder | `mDNSResponder-2600.140.3` (fetched 2026-12-24) | Apache-2.0 (`LICENSE`; some files of mDNSShared are BSD-3-Clause, per their headers) |

Unmodified files; only a part of the tree is kept: `mDNSCore`, `mDNSShared` (without its subfolders except `utilities` and `dns_objects`),
`mDNSPosix` (the files that are built), `DSO`, the headers of `ServiceRegistration`, and of `mDNSMacOSX` only `mDNSMacOSX.c` and
`secure_coding`.  2600 is the last tag that publishes `mDNSMacOSX`.
