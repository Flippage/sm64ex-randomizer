#ifndef _FPS_LOG_H
#define _FPS_LOG_H

// With --fps-log, prints once a second how many frames were drawn, how many game
// steps ran, and the longest wait between two drawn frames.
void fps_log_step(void);
void fps_log_drawn(void);

#endif // _FPS_LOG_H
