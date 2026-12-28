#pragma once
enum { PANEL_NONE, PANEL_CHOOSING, PANEL_GOING };
int PanelState(void); unsigned PanelTick(const VrInput *in, unsigned buttons, unsigned *ask);      /* returns what the pad should say */
