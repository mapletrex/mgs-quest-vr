#pragma once
void GearTick(const VrInput *in, int active);      /* before the game's objects take their turn */
void GearScene(VrScene *s); int GearEmpty(void); void GearTurn(const VrInput *in, int *yaw, int *pitch);
