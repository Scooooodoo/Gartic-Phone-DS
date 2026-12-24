# Building from source

Use Linux (or WSL2), GNU Make, Python 3, native GCC/G++ with AddressSanitizer
and UndefinedBehaviorSanitizer, and a Wonderful/BlocksDS toolchain. The tested
versions are BlocksDS 1.24.0 and Wonderful ARM GCC 16.2.0 with picolibc.
Exact package filenames, versions and hashes are in [toolchain-lock.json](toolchain-lock.json).
Install from the upstream projects, not an unofficial BIOS or ROM collection:

- https://blocksds.skylyrac.net/docs/setup/
- https://wonderful.asie.pl/

The default prefix is /opt/wonderful; use the actual installation prefix if
different. The source trees of the paired, modified ARM7 and ARM9 DSWiFi
libraries are included; both are built automatically. Never replace just one
with a stock library. No proprietary BIOS, firmware or retail program is needed
to build, execute the portable tests or run the installed Local Play application.

```sh
make clean
make -j4 WONDERFUL_TOOLCHAIN=/opt/wonderful DOWNLOAD_STATION= DOWNLOAD_BUNDLE=
make test WONDERFUL_TOOLCHAIN=/opt/wonderful
```

On a new checkout, start with the clean build above. The test suite uses real
compiler-built guest code and synthetic startup fixtures. The synthetic
startup is not authentic or bootable by stock firmware. Test outputs go into
build/ or tests/ and are ignored by git.

## Private optional integration

The supplied build is resource-free; the firmware download path needs
a compatible, lawfully obtained **local** signed startup file from a user's
own compatible station or a locally prepared bundle. No such file or BIOS,
firmware or signing key is included. Use external absolute paths, outside
the repository. Do not upload the resulting embedded host binary, its bundle,
or private inputs. The packer checks structural bounds and CRC, not legal
provenance or cryptographic authenticity. Do not treat synthetic fixtures as
stock firmware verification.

```sh
make DOWNLOAD_STATION="/absolute/private/path/to/own-station.nds"
# Or, for a compatible bundle matching the newly built guest:
make DOWNLOAD_BUNDLE="/absolute/private/path/to/bundle.bin"
```

Use the resource-free build command again before distributing a ROM.
The public release check requires build/download_resource.bin to be empty.
A normal ndstool-generated platform header is present in the homebrew ROMs.

A generated release archive is not a flashcart firmware or emulator BIOS.
For emulator boot testing, use compatible user-owned BIOS and firmware dumps
in the emulator's settings, if required; never commit them.

## Public release verification

After a resource-free build, run `python3 tools/check_public_release.py`.
This checks empty build resource metadata and valid ARM9/ARM7 file ranges,
and prints SHA-256 for each ROM. Review the staged source manifest and
third-party license notices before publication. This check is structural,
not a physical console boot test or proof of all asset provenance.

For a previous compatible private bundle, refresh it locally to match the
new guest using `python3 tools/refresh_download_play.py --help`.
Keep the refreshed output outside the checkout. Public tags and releases
must always be made from a resource-free build.
