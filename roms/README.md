# Private input files (do not upload)

Supply your own legally obtained copies. No ROMs or IPS patches are distributed or downloaded here.

| Local filename | Required input | SHA-1 |
|---|---|---|
| `sml_rev1.gb` | Super Mario Land (World) (Rev 1), v1.1 | `418203621b887caa090215d97e3f509b79affd3e` |
| `sml_v1.0.gb` | Super Mario Land (World), v1.0 (DX base) | `3a4ddb39b234a67ffb361ee7abc3d23e0a8b1c89` |
| `smldx.gbc` | Optional already-patched DX 2.0 instead of the base and IPS | `e33874064bba13f8871a8bfe8e5c695ab2e49580` |
| `sml2.gb` | Super Mario Land 2: 6 Golden Coins USA/Europe v1.0 (filename without Rev 1 or Rev 2) | `bba408539ecbf8d322324956d859bc86e2a9977b` |

For DX, supply `smldx.ips` (Toruzz's DX 2.0 IPS for v1.0), SHA-256 `0eea0525561e43caafbaf8d565dad5972fba25d1a1eb026114648c3d13edf5a0`, together with `sml_v1.0.gb`, or supply the verified `smldx.gbc` alone. The v1.1 ROM is not supported as the DX base. The GUI can copy files here on request. If you select the wrong file, remove or replace it locally and try again. Do not commit these files, even if you own a cartridge.

DX project: https://github.com/toruzz/SuperMarioLandDX .

## Super Mario Land 2 DX

Use the same USA/Europe v1.0 `sml2.gb` as the monochrome edition. Rename Toruzz's **SML2DXv181.ips** to `sml2dx.ips` (SHA-256 `f4188e49044517db6f006528d64cbca02c7711ec3b85b179b89541c2c52f259a`). The Japanese IPS and later base revisions are incompatible with this target.

Alternatively place an already-patched **sml2dx.gbc** in this folder (SHA-256 `1dd604a91b9ee99ef381cc795da3ae28c72d04ba9de78b355df829e56ce49c46`). Both input routes check this output hash. The result is a 1 MiB CGB-only MBC5 cartridge with 8 KiB battery RAM.

[Toruzz's release notes](https://toruzz.com/unofficial-work/sml2/) · [DX image identification](https://github.com/mstan/SuperMarioLand2Recomp/blob/master/DX.md)

## Import from a local ZIP or folder

From the project root, run `python importar_roms.py "C:\\path\\to\\private-inputs.zip"` (or pass a folder or individual files). The importer detects compatible revisions by their hashes, assigns the expected local filenames and ignores unsupported revisions. Use `--dry-run` to preview or `--replace` to explicitly replace conflicting local inputs. It never extracts arbitrary ZIP paths or uploads anything. This step does not compile games; run the builder afterwards.
