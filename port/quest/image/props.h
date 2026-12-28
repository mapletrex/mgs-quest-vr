#pragma once
void PropsLight(const VrPart *parts, const VrQuad *quads, int n, int fore);
void Props(VrScene *s, const VrInput *in, VrPart *parts, VrQuad *quads, int max_parts, int max_quads);
int VrMagazineFace(const SVECTOR *const *corners, int gun);
