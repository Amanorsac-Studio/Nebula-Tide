# Nebula Tide X built-in loops

The loops that ship inside Nebula Tide X. They are compiled into the app
(see `NEBULA_BUILD_X` in CMakeLists.txt), so nothing is downloaded.

The files here are the 72 JM Loops (WAV). A file named like
`Name - 124 BPM - 4-4.wav` needs no manifest entry: the tempo and time
signature are read from the name.

Note: the app shows only the first `builtInLoopCount` loops (sorted by file
name). That constant is in `src/x/XProcessor.h` and is currently 72; raise it when adding more loops.

Manifest fields: `file`, `name`, `bpm`, `bars`, `timeSig` ("4/4", "6/8"),
`key` (optional, e.g. "G").
