# OpenGW H700 companion fork

This tree is the companion engine repository for the Geometry Wars native
PortMaster project. It is derived from OpenGW commit
aaee6c2cac391ffcbd01b697d939db15869eaea4 and contains the working SDL2,
ARM64/H700, BAF-audio, controller, exit-chord, metrics, and performance
adaptation.

It intentionally does not contain PortMaster shell launchers, port.json,
muOS filesystem paths, user-supplied game data, or the vendored GL4ES source.
The PortMaster repository consumes a pinned source snapshot of this tree while
the reusable platform boundary is refined.

## Build

The host build uses the system SDL2/OpenGL development packages:

    make

The H700 build uses an external GL4ES checkout and target sysroot:

    make TARGET=opengw-arm64 GL4ES=1 \
      GL4ES_SOURCE=/path/to/gl4es \
      CXX=aarch64-linux-gnu-g++ \
      GL4ES_C=aarch64-linux-gnu-gcc \
      SDL2_LIBS=/path/to/target/libSDL2-2.0.so.0.2800.5 \
      TARGET_SYSROOT=/path/to/target-sysroot

Users must provide their own GW2.baf and GW2_Music.baf files at runtime.
See UPSTREAM.txt and LICENSE.OpenGW.txt for provenance and licensing.
