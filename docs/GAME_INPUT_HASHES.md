# Game files this port was built and tested with

A version string (`APP_VER 01.00`) is not an identity, so here are the hashes. SHA-256 is the one to check.

## Source disc

The game came from the Redump dump of **Best of PlayStation Network Vol. 1 (USA)**. No ISO was used directly:
the copy used was a PS3 game folder made from that ISO with PS3 Disc Dumper. Redump publishes CRC, MD5 and
SHA-1 for the ISO, not SHA-256:

| Redump ISO | Value |
|---|---|
| Name | `Best of PlayStation Network Vol. 1 (USA).iso` |
| CRC32 | `b30adaa1` |
| MD5 | `fff76b4b34a67166c84297a34cfaa289` |
| SHA-1 | `fdf804def4770be721e737c5cdf501ea3a9186a0` |

Tokyo Jungle is the package in `PS3_EXTRA/D002` of that disc. PARAM.SFO: `TITLE_ID NPUA80523`,
`APP_VER 01.00`, `VERSION 01.00`, `PS3_SYSTEM_VER 03.7000`. No game update applied.

## Files

| File | Bytes | SHA-256 |
|---|---:|---|
| `PS3_EXTRA/D002/DATA000.PKG` (the Tokyo Jungle package) | 2,577,268,768 | `f3b75c548079f75165e7a43f6478d0cc7f86502b782728c38b2cc1975b9ae07c` |
| `USRDIR/EBOOT.BIN` (encrypted) | 3,879,392 | `a37e53c916d1320e0ef7c74dab5d83ca8828bab4c20d5c2fc131b256220172fd` |
| `EBOOT.ELF` (decrypted; the binary that was recompiled) | 3,876,648 | `6d253f6429485b43b816fd6884611377626ee95db5dd9200ea58395c93a0812d` |
| `PARAM.SFO` | 1,040 | `ef125c5e6f49b51f9f33ca9a7050c4ff9622e6d90e8132da9c45b4ffe56af97b` |

More hashes for the same files (SHA-1 / MD5 / CRC32):

| File | SHA-1 | MD5 | CRC32 |
|---|---|---|---|
| `DATA000.PKG` | `6254ff1db5d6948dbde19303cc26799ad0e08a29` | `e23c699f9a624377d578521132a1208a` | `5FD5E02C` |
| `EBOOT.BIN` | `8d4639de5a177796aba0440f3c1ec30a3be675f1` | `904605afc0853849a31d3c395709812b` | `5187DEC6` |
| `EBOOT.ELF` | `78bdfaecc1c27f831ef990e1b6e10dfb8bf978d7` | `69e7337fc2b006a5b9c2f20395ab034c` | `4164D2B1` |
| `PARAM.SFO` | `37a5ec2980dce48aef5930396044ff5966c120e1` | `5ea5a8ce0ab35de1e71556f2509477c7` | `24535EC8` |

## Redump reference dump: Asian disc (used by `recomplauncher.json` `dumps`)

Redump disc #87385 (`http://redump.org/disc/87385/`): **Tokyo Jungle** Asian BD-25 release, serials
`BCAS 20233` / `BCKS 10217` (internal serial `BCAS20233`), version `01.00`, Edition Original,
languages Chinese (Traditional) and Korean, status green `[!]` (2+ dumps from original media).
`dumps` in `recomplauncher.json` uses the single-track whole-image size and CRC-32 below, which is
what RecompLauncher compares against the player's `.iso` bytes to show the verified-copy badge.

| Redump entry | Sectors | Size (bytes) | CRC-32 | MD5 | SHA-1 |
|---|---:|---:|---|---|---|
| Track 1 (`BCAS20233.iso`) | `1143808` | `2342518784` | `f6765a66` | `a5ffc5fff6225bcf253f49b44080da63` | `981e2f18128dc3df15b6bab23bb22c14bec530b6` |

## Whole game folder

[GAME_INPUT_usa-extracted.sha256](GAME_INPUT_usa-extracted.sha256) lists the SHA-256 of all 1,118 files in
the extracted game folder (the one passed as `-GameData`). Check your copy from inside that folder:

```bash
sha256sum -c path/to/docs/GAME_INPUT_usa-extracted.sha256
```

The list file itself has SHA-256 `5da0aa53192ffa401593385ab8bcc415d6215c384fe659b65934ade811fa256f`.

## Asian release (`NPHA80203` PSN / `BCAS20233` disc, `APP_VER 01.00`)

The Asian release (`TJ_REGION=AS`) has `lang/CH` (Traditional Chinese) and `lang/KO` (Korean)
data under `USRDIR/DATA` (`region/ASIA`), and **no `tj.edat`**. Its `EBOOT.BIN` is a disc SELF
(`c7624ac8…`) that RPCS3 decrypts **without a `.rap`**; the PSN data folder's `TITLE_ID` is
`NPHA80203` while disc media is `BCAS20233`, and both share the same decrypted `EBOOT.ELF`
and the embedded save directory prefix `BCAS20233-AUTO-`.

Verified from the local disc ISO `Tokyo Jungle (Asia) (Zh,Ko).iso`:

Note: measured whole-file CRC32 of this ISO is `93124031` — it has Redump #87385's exact byte size
(`2,342,518,784`) and clean ISO9660 root (`PS3_DISC.SFB`, `PS3_GAME`, `PS3_UPDATE`) and original
`EBOOT.BIN`/`PARAM.SFO`, but is **not** a bit-exact Redump dump (Redump CRC32 `f6765a66`), so
RecompLauncher's `dumps` check will not award the verified-copy badge for it. It builds the exact
supported game binary.

| File | Bytes | SHA-256 |
|---|---:|---|
| `Tokyo Jungle (Asia) (Zh,Ko).iso` (source disc ISO, CRC32 `93124031`) | 2,342,518,784 | `111b0fa64431d944f4fd02c7983f666a9adb8d2d01f66d5d0e5803997e13f3d2` |
| `PS3_GAME/USRDIR/EBOOT.BIN` (encrypted disc SELF) | 3,878,904 | `c7624ac80a1f9301c951f637bb95e87aac69e9c523003428b656607269e591d9` |
| `EBOOT.ELF` (decrypted; the binary that is recompiled) | 3,876,472 | `3bd39981ea90e504e29276855c3abc8a0dbf697ba4d7d3cd49547c70b44236c3` |
| `PS3_GAME/PARAM.SFO` (`BCAS20233`, `APP_VER 01.00`) | 1,040 | `91fd535a57725376b5940c022533cd2b8580cdef74b461f1d52a50d909ffa706` |

Also verified from the second Asian disc image `NPHA80203.iso` (Chinese title `港版-東京叢林[動作類]`,
2,088,239,104 bytes, ISO SHA-256 `cd56c3b24cdd9b8c30c71b2f468fa02b24a54282732e7230fd641ca2e3f4ece4`):

- `PS3_GAME/USRDIR/EBOOT.BIN`: same `c7624ac80a1f9301c951f637bb95e87aac69e9c523003428b656607269e591d9` (decrypts to the same `3bd39981…` `EBOOT.ELF`).
- `PS3_GAME/PARAM.SFO` (`TITLE_ID BCAS20233`, `APP_VER 01.00`, 1,040 bytes): `fd2ff36d89a369c93f9060e2d4eae045085942131fc0097427f9b0be3c1ae8a6`.

Despite the `NPHA80203.iso` file name, its `PS3_GAME/PARAM.SFO` carries `TITLE_ID BCAS20233`;
both Asian Title IDs are accepted and map to `TJ_REGION=AS`. Other Asia `PARAM.SFO` layouts
(`TITLE_ID NPHA80203`) are accepted too as long as the decrypted `EBOOT.ELF` matches the SHA-256 above. The 18 embedded SPU images are byte-identical
to the NA release and sit `0x580` bytes earlier in the file.

To extract `PS3_GAME` from the ISO without third-party tools (Python 3.10+, stdlib only):

```bash
python -I scripts/extract_iso.py "Tokyo Jungle (Asia) (Zh,Ko).iso" gamedata/Asia
```
