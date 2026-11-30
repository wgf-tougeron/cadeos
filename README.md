# Cadeos

Cadeos is a B-Rep CAD desktop application for Linux, built with
[Qt 6](https://www.qt.io/) and [Open CASCADE Technology](https://dev.opencascade.org/).

It is in early development: the interface and the study file format may still change.

## Features

- Primitives (box, cylinder, sphere, cone, torus, rectangle, disk...), and shapes built from others:
  points, vectors, edges, wires, faces (planar or not), shells, solids, compsolids, compounds.
- Extrusion, revolution, filling, block; booleans (fuse, common, cut), split, scale; adding, removing and
  detaching sub-shapes; translation, rotation, "move to".
- Selection of whole objects or of their vertices, edges, faces and solids; four independent selection
  channels; box, polygon and circle (brush) selection; shortest path between sub-shapes.
- Several 3D views, each with its own visibility of objects and folders, and views that move together.
- Measures (distances, angles, radii), display modes, colors, transparency, display precision.
- Import / export: BREP, STEP (assemblies with names and colors), IGES.
- Studies saved as SQLite files (`*.cdos`); undo / redo of everything, the selection included.

## Installation (Ubuntu 24.04+, Linux Mint 22+)

```sh
git clone https://github.com/wgf-tougeron/cadeos.git
cd cadeos
./install.sh
```

`install.sh` installs the build dependencies (with `sudo apt-get`), builds Cadeos in Release mode and
installs it for the current user: `~/.local/bin/cadeos`, its icon and a menu entry.

Options: `--no-deps` (dependencies already installed), `--prefix DIR` (install into `DIR/bin`),
`--uninstall`.

The application icon is also in the repository, [`cadeos.png`](cadeos.png) (256 x 256), for a launcher made by hand.

Other distributions: install CMake, a C++17 compiler, Qt 6 (Widgets, Sql with its SQLite driver), X11 and
Open CASCADE 7.6 or later (with their development files), then run `./install.sh --no-deps`.

## Running from the source tree

```sh
./run.sh               # build if needed (Release, in build-release/), then launch Cadeos
./run.sh study.cdos    # ... and open that study
./run.sh --build-only  # build without launching
```

Installed, `cadeos study.cdos` opens a study too.

## Development

```sh
./dev.sh               # configure (first time), build (fast "Dev" build, in build/), launch
./dev.sh --build-only  # build without launching
./dev.sh --clean       # rebuild from scratch, then launch
```

`dev.sh` starts Cadeos in development mode: the session is saved to `../dev.cdos` (outside the
repository) on close and restored on the next start.

## License

Cadeos is free software, released under the GNU General Public License, version 3 or (at your option)
any later version: see [LICENSE](LICENSE).

Qt and Open CASCADE are used as shared libraries under their own licenses (LGPL).
