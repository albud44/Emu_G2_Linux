/*
 * capture.h - the Screen capture window, in place of HPPrime.exe's
 * ScreenCaptureWindow (opened by 0x353f0, see docs/CARTOGRAPHIE.md).
 *
 * A second SDL window: the captured screen, Border and Size sliders, and
 * Refresh, Copy to clipboard and Save as buttons.
 */
#ifndef CAPTURE_H
#define CAPTURE_H

#include <SDL.h>

/* Capture the calculator screen and show the window (raised if it is
   already open); its texts are drawn at font_px pixels. */
void capture_open(int font_px);

/* An event of the main loop: 1 if it belongs to the capture window. */
int capture_event(const SDL_Event *e);

/* Redraw the window if anything changed. */
void capture_draw(void);

void capture_close(void);

#endif
