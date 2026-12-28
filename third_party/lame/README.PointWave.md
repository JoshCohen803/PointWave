# LAME 3.100 (MP3 encoder) for PointWave

The encoder library only (`libmp3lame` and `include/lame.h`) from the official LAME 3.100
release, unchanged: https://downloads.sourceforge.net/project/lame/lame/3.100/lame-3.100.tar.gz
(SHA-256 ddfe36cab873794038ae2c1210557ad34857a4b6bdc515785d1da9e175b1da1e).

`config.h` is LAME's own `configMS.h` for Microsoft compilers. LAME is LGPL (see COPYING);
PointWave links it statically and is itself AGPLv3 with its source published, which LGPL allows.
PointWave uses it in `src/audio/Mp3Lame.cpp`.
