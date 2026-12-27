#pragma once
#include <sys/types.h>
struct AAssetManager; struct AAsset; enum { AASSET_MODE_STREAMING = 2 }; extern "C" { AAsset *AAssetManager_open(AAssetManager *, const char *, int); off_t AAsset_getLength(AAsset *); int AAsset_read(AAsset *, void *, size_t); void AAsset_close(AAsset *); }
