# MEFISTO2 (2D triangulation by Alain Perronnet)

Planar triangulation of a domain bounded by closed lines (`aptrte`), used by Cadeos's "Mefisto" mesher
(`src/MeshView.cpp`), face by face in the faces' parametric planes.

Origin: SALOME's SMESH module (CEA/DEN, EDF R&D, OPEN CASCADE; author Alain Perronnet, Laboratoire J.-L. Lions,
UPMC), as kept in FreeCAD's repository (`src/3rdParty/salomesmesh`): `trte.c` is FreeCAD's f2c translation of the
original Fortran `trte.f` (no Fortran compiler or libf2c needed), `aptrte.cpp`, `aptrte.h`, `Rn.h` unchanged.
`utilities.h` is Cadeos's stand-in for SALOME's trace macros.

License: GNU Lesser General Public License 2.1 or later (`LICENSE-LGPL-2.1.txt`), compatible with Cadeos's GPL 3.

Change made by Cadeos (trte.c, `trp1st_`, marked "Cadeos"): in FreeCAD's translation the line `nt0 = abs(nosoar(4,
nar))` was commented out, so the turn around a vertex never ran and every search of the triangles around a vertex
scanned all the triangles (seconds for a few thousand triangles). The original Fortran with that turn hangs or fails
on simple squares, FreeCAD's version does not: the line is restored, and the triangles found by the turn are returned
exactly as the full scan returns them (ascending numbers, negative count), so the meshes are bit-identical to
FreeCAD's (checked on squares up to 8000 triangles), about 150 times faster.
