#pragma once
// Downloads screen and the compact download strip — pure drawing of presenter::QueueSnapshot
// (the queue itself lives in src_Streamer).
#include <vector>

#include "canvas.hh"
#include "download_queue.hh"
#include "views.hh"   // Hit

namespace gui {

enum DownloadsAction : int {
    ActDlClearFinished = 1,
    ActDlOpenFolder,
    ActDlRetryBase = 100,      // + job index
    ActDlOpenJobBase = 1000,   // + job index
};

// Height of the clickable compact strip (not counting the gap above it).
float downloadStripHeight(float rowH);

// Compact strip shown above the content on screens other than Downloads: whole-queue
// aggregate progress, the current track inside multi-track jobs, and a click target to
// open the detailed Downloads screen. Fills `hits` with the whole-strip rect when clickable.
void draw_download_strip(Canvas& c, float x, float y, float w, float h,
                         const presenter::QueueSnapshot& snap, float rowH,
                         bool hovered, bool pointerDown, int action, bool clickable,
                         std::vector<Hit>& hits);

// Detailed Downloads screen. Returns the maximum scroll offset of the job list
// so the caller can clamp its wheel scroll offset.
float draw_downloads(Canvas& c, const Rect& area, const presenter::QueueSnapshot& snap, float rowH,
                     float scrollPx, int hoveredAction, bool pointerDown, std::vector<Hit>& hits);

} // namespace gui
