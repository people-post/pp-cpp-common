# This repository's fuzz targets

One file per target (`*_fuzz.cpp`), built by `pp_fuzz_target()` in `CMakeLists.txt` ([docs/FUZZ.md](../../docs/FUZZ.md)).
Each directory holds seeds, one input per file, and every input kept after a fault. Files are bytes (`-text` in
`.gitattributes`).

| Directory | Targets | Where the seeds came from |
|-----------|---------|---------------------------|
| `json/` | `json_value`, `json_object` | hand-written documents covering each JSON form (numbers at the edges, escapes, surrogate pairs, nesting, a duplicate key, a card-shaped object) |
| `ext_area/` | `ext_area`, `ext_entries` | pp-specs `vectors/ext_area_vectors.json`: each case's `area_hex` (`<case>.area`) and `entries_hex` (`<case>.entries`), and each area case (`area-<case>`) |
| `binary_pack/` | `binary_pack` | `binaryPack` of the target's own record: empty, with every field set, and the hashed containers |
| `log_address/` | `log_address` | the address forms `LogAddress` reads: IPv4, IPv6 with a zone and a port, an IPv4-mapped address, a host name, multiaddrs with a relay hop and a certhash |

A kept input is named for what it found (`crash-<sha1>` as libFuzzer writes it is fine) and stays for good.
