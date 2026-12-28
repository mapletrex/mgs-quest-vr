/* The night sky. The game paints only the part its camera looks at; here is all of it, once around. */
#ifndef VR_SKY_H
#define VR_SKY_H
#include "../vr_shared.h"
int SkyIs(const void *prim);                                 /* is this the piece the game painted? */
int Sky(VrEffect *out, int most, const float *eye);          /* the whole of it instead, around your eyes. Returns how many faces */
#endif
