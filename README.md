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
- A journal of every operation with its inputs and values, and the lineage of each object (its parents).
- AI agents running on the same computer can look at the study and work in it (see below).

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

After an update that changed the buttons: `./reset-buttons.sh` (Cadeos closed) puts the buttons, their tabs and
their labels back to the new defaults, keeping every other setting (keyboard shortcuts, colors, preferences).

Other distributions: install CMake, a C++17 compiler, Qt 6 (Widgets, Sql with its SQLite driver), X11 and
Open CASCADE 7.6 or later, with their development files (see `dependencies.txt`), then run `./build.sh`.

## AI agents

Cadeos can let an AI agent running on the same computer (Claude Code, Mistral Vibe...) see the study and work in
it: what is selected, the objects' geometry and history, an image of the view, and the operations themselves.

**From the command line, nothing to set up**: `cadeos -h` tells the agent everything (or give it the path of the
executable if Cadeos is not in the PATH):

```sh
cadeos --agent-guide                       # how to act on Cadeos (tools, references, examples)
cadeos --list                              # the Cadeos open here: cadeos-1, cadeos-2... and their studies
cadeos --read study.cdos [--uid 12]        # a study file read without opening it (objects, journal, history)
cadeos --call cadeos-1 get_selection       # a tool run live in that open Cadeos (Ctrl+Z undoes it)
cadeos --call cadeos-1 get_view_image '{"width": 800}' --out view.png
cadeos --call part.cdos run_operation '{"op": "Fillet", ...}'   # a study file, no window (Xvfb), saved after
cadeos --batch part.cdos calls.json        # several calls: [{"tool": "run_operation", "arguments": {...}}]
```

An open Cadeos takes agents when Edit > Preferences > AI agents allows it (or with `--agent-port 8765`).

### MCP

Agents that speak the [Model Context Protocol](https://modelcontextprotocol.io/) can also connect directly:

1. In Cadeos: Edit > Preferences > AI agents, check "Let AI agents connect" (or start it with
   `--agent-port 8765`). The status bar shows the server's name, "MCP cadeos-1". Only this computer can connect.
   Each Cadeos open at the same time takes the next free port (8765, 8766, 8767...): cadeos-1, cadeos-2, cadeos-3...
2. Tell the agent where Cadeos is, once (the AI agents tab, or a click on "MCP cadeos-1" in the status bar, gives
   the line with a Copy button), e.g. for Claude Code:
   ```sh
   claude mcp add --scope user --transport http cadeos-1 http://127.0.0.1:8765/mcp
   claude mcp add --scope user --transport http cadeos-2 http://127.0.0.1:8766/mcp
   claude mcp add --scope user --transport http cadeos-3 http://127.0.0.1:8767/mcp
   ```
3. Ask it, e.g. "In Cadeos, look at the selected object and make the same with 160 mm instead of 120 mm", or
   "Look how the bracket was made in ~/work/bracket.cdos and do the same here" (it can read study files), or
   "Draw an L profile 120 x 80, 10 thick, on the top face and extrude it by 50" (it can make sketches).

While an agent works, Cadeos shows it in the status bar with a Stop button and holds your clicks and keys
(the camera stays free); everything it did is then one step you can undo.

## License

Cadeos is free software, released under the GNU General Public License, version 3 or (at your option)
any later version: see [LICENSE](LICENSE).

Qt and Open CASCADE are used as shared libraries under their own licenses (LGPL).
