# Nebula Tide X built-in loops

The 10 loops that ship inside Nebula Tide X. They are compiled into the app
(see `NEBULA_BUILD_X` in CMakeLists.txt), so nothing is downloaded.

The files here now are **stand-ins** synthesised for the first build. Replace
them with the real 10 by dropping new files in and updating `manifest.json`.
A file named like `Name - 124 BPM - 4-4.ogg` needs no manifest entry: the
tempo and time signature are read from the name.

Manifest fields: `file`, `name`, `bpm`, `bars`, `timeSig` ("4/4", "6/8"),
`key` (optional, e.g. "G").
