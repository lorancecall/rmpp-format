# Installing rmpp-format

The usual way is **rmpp setup** from [rmpp-packages](https://github.com/lorancecall/rmpp-packages#install), as the
desktop app or the script: tick **Bold, italic, highlight**. This page covers the rest. Steps that are the same for every rmpp
add-on live in rmpp-packages and are linked here, not repeated.

## Packages

| Package | Installs with it |
|---|---|
| `rmpp-format` | `rmpp-preload` |

Dependencies are installed automatically, in rmpp setup and with `vellum add`. All packages and what needs what:
[packages.md](https://github.com/lorancecall/rmpp-packages/blob/main/docs/packages.md).

## Without rmpp setup

Follow [manual-install.md](https://github.com/lorancecall/rmpp-packages/blob/main/docs/manual-install.md) (Vellum and the rmpp package repository), then on the Paper Pro:

```sh
vellum add rmpp-format
```

## Uninstall

- **Just this add-on:** untick it in rmpp setup and press **Remove unticked installed**, or `vellum del rmpp-format`.
- **What stays:** nothing (it has no settings). Delete it by hand to start fresh, or use step 3 of
  [uninstall.md](https://github.com/lorancecall/rmpp-packages/blob/main/docs/uninstall.md).
- **Everything rmpp, and before a factory reset:** [uninstall.md](https://github.com/lorancecall/rmpp-packages/blob/main/docs/uninstall.md).

## Next to other mods

It runs next to xovi and other Vellum packages: [how-it-works.md](https://github.com/lorancecall/rmpp-packages/blob/main/docs/how-it-works.md#next-to-other-mods).

## Build and install by hand

For development. Cross-compiled with the Arm GNU aarch64 toolchain against Qt 6.10 headers and the Paper Pro's Qt
libraries (`SDK=../sdk` by default: `bin/aarch64-none-linux-gnu-g++`, `qt/usr/include/qt6`, `devlibs/`):

```sh
./build.sh     # -> build/ (`librmpp-format.so`)
```

Install the package first (above, or rmpp setup): it sets up everything around the library (preload link).
Then replace the library with your build and restart xochitl (`deploy.sh` does the steps below over ssh):

```sh
sh deploy.sh rmpp     # ssh host alias of the Paper Pro
```

### Probes

`probes/` holds the experiments that found xochitl's calls and its `Line` layout (see [NOTES.md](../NOTES.md)).
They run inside the running xochitl without a restart, through a loader that only development builds have:

```sh
DEV=1 ./build.sh && sh deploy.sh rmpp          # a build with the probe loader
./build.sh probes/hl.cpp                       # -> build/hl.so
sh deploy.sh rmpp --probe build/hl.so [ARG]    # runs it and prints its log lines
```

Put the release build back afterwards (`./build.sh && sh deploy.sh rmpp`, or reinstall the package).

The package recipe (VELBUILD) is in
[packaging/](../packaging/) (rmpp-packages builds and publishes the package from there); the next
`vellum upgrade` or reinstall puts the released files back.

On the Paper Pro, never run `systemctl stop xochitl` (it powers the Paper Pro off); run `systemctl reset-failed xochitl`
before `systemctl restart xochitl` (repeated restarts otherwise hit systemd's limit). The root file system is
read-only: `mount -o remount,rw /` before changing files under `/usr/lib/rmpp`, `mount -o remount,ro /` after.
