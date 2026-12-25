#pragma once
// Release renderer features are fixed at compile time.
enum { CITY_GROUP=1, CITY_TEXTURE64=2, CITY_BIND=4, CITY_OVERLAP=8,
       CITY_AUDIO=16, CITY_LOD=32, CITY_PREPARE=64, CITY_RESIDENCY=128, CITY_DENSE=256, CITY_ATLAS=512, CITY_BAKED=1024, CITY_CELLS=2048, CITY_CELL_SPLIT=4096, CITY_ALL=8191 };
// Keep changed poses out of the Moscow static cache.
#define CITY_TEST(x) ((x) == CITY_GROUP || (x) == CITY_RESIDENCY)
