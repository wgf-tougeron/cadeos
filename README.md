# Cadeos

Cadeos is a B-Rep CAD desktop application for Linux, built with
[Qt 6](https://www.qt.io/) and [Open CASCADE Technology](https://dev.opencascade.org/).

It is in early development: the interface and the study file format may still change.

![Cadeos: a bracket, a cone, a torus and a sphere, in two 3D views](screenshot.png)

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

## Building (Ubuntu 24.04+, Linux Mint 22+)

```sh
git clone https://github.com/wgf-tougeron/cadeos.git
cd cadeos
sudo ./install-deps.sh   # 1. the dependencies (an administrator, once)
./build.sh               # 2. build, in build/ (no administrator rights)
./run.sh                 # 3. start Cadeos
```

1. `install-deps.sh` installs the packages listed in [`dependencies.txt`](dependencies.txt) with `apt-get`.
   It is the only step that needs administrator rights.
2. `build.sh` builds Cadeos (Release) in `build/`, next to the script, and installs nothing. It first checks
   that the dependencies are there and that the folder is writable, and says what to do if not. Several
   copies of the sources (several versions) can live side by side, each with its own `build/`.
3. `run.sh` starts `build/cadeos` (building it first if needed); `./run.sh study.cdos` opens that study.
   `build/cadeos study.cdos` does the same.

The application icon, [`cadeos.png`](cadeos.png) (256 x 256), is there for launchers made by hand.

Optional: `./install.sh` installs the built Cadeos for the current user: `~/.local/bin/cadeos`, its icon and
a menu entry (`--prefix DIR`: into `DIR/bin`; `--uninstall` removes them). It builds nothing: run
`./build.sh` first.

Other distributions: install CMake, a C++17 compiler, Qt 6 (Widgets, Sql with its SQLite driver), X11 and
Open CASCADE 7.6 or later, with their development files (see `dependencies.txt`), then run `./build.sh`.

## License

Cadeos is free software, released under the GNU General Public License, version 3 or (at your option)
any later version: see [LICENSE](LICENSE).

Qt and Open CASCADE are used as shared libraries under their own licenses (LGPL).
