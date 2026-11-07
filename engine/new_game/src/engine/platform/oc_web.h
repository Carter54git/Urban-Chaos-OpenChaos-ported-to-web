#pragma once

// Browser glue implemented in web/oc_web_lib.js (Emscripten JS library).
#ifdef __EMSCRIPTEN__
extern "C" {
// Suspends (via Asyncify) until the next requestAnimationFrame.
void oc_web_wait_frame(void);
// Maps a game-data path to its real-case path from the asset manifest and
// makes sure the file is present in the in-memory FS (fetched on first use).
// Returns 1 and writes the resolved path to `out` if the file exists.
int oc_web_fetch_asset(const char* path, char* out, int out_size);
// Plays a video fullscreen over the canvas (the MP4 transcode of a .bik under
// bink_web/). Suspends until it ends or is skipped; returns 0 if unavailable.
int oc_web_play_video(const char* path, int allow_skip);
// Persists the save folder (IDBFS) to IndexedDB.
void oc_web_sync_saves(void);
}
#endif
