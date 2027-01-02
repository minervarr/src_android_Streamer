#include "downloads_view.hh"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>

#include "selection_summary.hh"
#include "text_compat.hh"
#include "text_util.hh"
#include "theme.hh"
#include "ui_text.hh"

namespace gui {

namespace {

theme::ButtonState btnState(int hovered, int action, bool down, bool disabled = false) {
    const bool h = hovered == action;
    return {h, h && down, disabled};
}

std::string job_heading(const presenter::QueueItem& item) {
    std::string s = item.title;
    if (!item.artist.empty()) s += " \xE2\x80\x94 " + item.artist;
    return s;
}

std::string track_line(const dl::Progress& p) {
    if (p.total_tracks <= 1) return {};
    int current = p.current_track;
    if (current <= 0) current = std::min(p.total_tracks, p.done_tracks + 1);
    if (current < 1) current = 1;
    std::string s = ui::fmt(ui::Text::TrackNofM, current, p.total_tracks);
    if (!p.current_track_title.empty()) s += " \xC2\xB7 " + p.current_track_title;
    return s;
}

std::string fmt_speed(double bytes_per_second) {
    char buf[32];
    if (bytes_per_second >= 1048576.0)
        std::snprintf(buf, sizeof buf, "%.1f MB/s", bytes_per_second / 1048576.0);
    else
        std::snprintf(buf, sizeof buf, "%.0f KB/s", bytes_per_second / 1024.0);
    return buf;
}

std::string fmt_eta(double seconds) {
    int total = static_cast<int>(seconds + 0.5);
    if (total < 0) total = 0;
    char buf[32];
    std::snprintf(buf, sizeof buf, "ETA %02d:%02d", total / 60, total % 60);
    return buf;
}

double progress_fraction(const dl::Progress& p) {
    if (p.total_bytes > 0)
        return std::clamp(static_cast<double>(p.bytes) / static_cast<double>(p.total_bytes), 0.0, 1.0);
    if (p.total_tracks > 0)
        return std::clamp(static_cast<double>(p.done_tracks) / static_cast<double>(p.total_tracks), 0.0, 1.0);
    return 0.0;
}

std::string progress_stats(const dl::Progress& p) {
    char pct[16];
    std::snprintf(pct, sizeof pct, "%d%%", static_cast<int>(progress_fraction(p) * 100.0 + 0.5));
    std::string s = pct;
    if (p.bytes > 0) {
        s += " \xC2\xB7 " + presenter::format_bytes(p.bytes);
        if (p.total_bytes > p.bytes)
            s += " / ~" + presenter::format_bytes(p.total_bytes);
    }
    if (p.speed_bps > 0.0) s += " \xC2\xB7 " + fmt_speed(p.speed_bps);
    if (p.eta_seconds >= 0.0) s += " \xC2\xB7 " + fmt_eta(p.eta_seconds);
    return s;
}

std::string item_meta(const presenter::QueueItem& item) {
    std::string s;
    if (!item.type.empty()) {
        s = item.type;
        if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    }
    if (item.tracks > 0 && !(item.type == "track" && item.tracks == 1)) {
        if (!s.empty()) s += " \xC2\xB7 ";
        s += std::to_string(item.tracks) + (item.tracks == 1 ? " track" : " tracks");
    }
    if (item.est_bytes > 0) {
        if (!s.empty()) s += " \xC2\xB7 ";
        s += "~" + presenter::format_bytes(item.est_bytes);
    }
    return s;
}

int running_job_index(const presenter::QueueSnapshot& snap) {
    for (size_t i = 0; i < snap.jobs.size(); ++i)
        if (snap.jobs[i].status == presenter::JobStatus::Running) return static_cast<int>(i);
    return -1;
}

float fitButtonWidth(Canvas& c, std::string_view label, float rowH) {
    const float bh = rowH * 1.0f;
    const float ts = std::min(bh * 0.38f, 40.0f);
    return std::max(rowH * 3.2f, textOf(c).textWidth(label, ts) + theme::pad(rowH) * 2.0f);
}

} // namespace

float downloadStripHeight(float rowH) {
    return rowH * 1.65f;
}

void draw_download_strip(Canvas& c, float x, float y, float w, float h,
                         const presenter::QueueSnapshot& snap, float rowH,
                         bool hovered, bool pointerDown, int action, bool clickable,
                         std::vector<Hit>& hits) {
    const Color bg = hovered && clickable ? theme::kTrack : theme::kPanel;
    c.rect(x, y, w, h, bg, theme::radius(rowH));

    // Whole-queue aggregate, never the current job alone: an album ending does
    // not reset the bar before the next single starts.
    const float frac = static_cast<float>(snap.fraction());
    const float barH = std::max(2.0f, h * 0.10f);
    c.rect(x, y + h - barH, w, barH, theme::kTrack);
    const Color fill = (snap.failed > 0 && !snap.active) ? theme::kDanger : theme::kAccent;
    if (frac > 0.0f) c.rect(x, y + h - barH, w * frac, barH, fill);

    const float padX = theme::pad(rowH);
    const float gap = theme::gap(rowH);
    const float small = theme::textSmall(rowH);
    const float body = theme::textBody(rowH);
    const bool active = snap.active;
    const int totalJobs = static_cast<int>(snap.jobs.size());
    const int at = std::min(totalJobs, snap.done + snap.failed + (snap.running > 0 ? 1 : 0));

    const std::string detailsLabel = ui::text(ui::Text::OpenDetails);
    const float detailsW = clickable ? textOf(c).textWidth(detailsLabel, small) + gap : 0.0f;
    char pct[16];
    std::snprintf(pct, sizeof pct, "%d%%", static_cast<int>(snap.fraction() * 100.0 + 0.5));

    // Line 1: queue state, aggregate percentage and speed; "Details" on the right.
    std::string line1;
    if (active)
        line1 = ui::fmt(ui::Text::DownloadingNofM, std::max(1, at), std::max(1, totalJobs));
    else if (snap.failed > 0)
        line1 = std::to_string(snap.done) + " " + ui::text(ui::Text::Done) + " \xC2\xB7 " +
                std::to_string(snap.failed) + " " + ui::text(ui::Text::FailedLabel);
    else if (!snap.jobs.empty())
        line1 = ui::text(ui::Text::Done);
    if (snap.tracks_total > 0) {
        if (!line1.empty()) line1 += " \xC2\xB7 ";
        line1 += ui::fmt(ui::Text::TracksNofM, snap.tracks_done, snap.tracks_total);
    }
    if (active && snap.failed > 0) {
        if (!line1.empty()) line1 += " \xC2\xB7 ";
        line1 += std::to_string(snap.failed) + " " + ui::text(ui::Text::FailedLabel);
    }
    if (active && snap.progress.speed_bps > 0.0) {
        if (!line1.empty()) line1 += " \xC2\xB7 ";
        line1 += fmt_speed(snap.progress.speed_bps);
    }

    const float line1Y = y + h * 0.10f;
    // The percentage is drawn at body size, not small size: measure it that
    // way or the left text overlaps it on a narrow phone strip.
    const float rightW = textOf(c).textWidth(pct, body) + gap * 2.5f + (clickable ? detailsW : 0.0f);
    const float leftW = std::max(0.0f, w - padX * 2.0f - rightW);
    textOf(c).text(truncateToWidth(c, line1, leftW, body, FontStyle::Roman),
                   x + padX, line1Y, body, theme::kText);
    textOf(c).textRight(pct, x + w - padX - (clickable ? detailsW + gap * 1.5f : 0.0f),
                        line1Y, body, fill);
    if (clickable)
        textOf(c).text(detailsLabel, x + w - padX - detailsW, line1Y + (body - small) * 0.5f,
                       small, hovered ? theme::kAccent : theme::kDim);

    // Line 2: the active item and, for an album/EP, which track is being fetched.
    std::string line2;
    Color line2Color = theme::kDim;
    const int runIdx = running_job_index(snap);
    if (active && runIdx >= 0) {
        line2 = job_heading(snap.jobs[static_cast<size_t>(runIdx)].item);
        const std::string tr = track_line(snap.progress);
        if (!tr.empty()) line2 += " \xC2\xB7 " + tr;
        line2Color = theme::kText;
    } else if (!active && snap.failed > 0) {
        line2 = !snap.note.empty()
            ? snap.note
            : std::to_string(snap.failed) + " " + ui::text(ui::Text::FailedLabel);
        line2Color = theme::kDanger;
    } else if (!active && snap.est_bytes_total > 0) {
        line2 = std::string(ui::text(ui::Text::Overall)) + " \xC2\xB7 ~" +
                presenter::format_bytes(snap.est_bytes_total);
    }
    if (!line2.empty())
        textOf(c).text(truncateToWidth(c, line2, w - padX * 2.0f, small, FontStyle::Roman),
                       x + padX, y + h * 0.44f, small, line2Color);

    if (pointerDown) c.rect(x, y, w, h, {1.0f, 1.0f, 1.0f, 0.06f}, theme::radius(rowH));
    if (clickable) hits.push_back({{x, y, w, h}, action});
}

float draw_downloads(Canvas& c, const Rect& area, const presenter::QueueSnapshot& snap, float rowH,
                     float scrollPx, int hoveredAction, bool pointerDown, std::vector<Hit>& hits) {
    using presenter::JobStatus;
    const float pad = theme::pad(rowH);
    const float gap = theme::gap(rowH);
    const float body = theme::textBody(rowH);
    const float small = theme::textSmall(rowH);
    const float rule = std::max(1.0f, rowH * 0.035f);

    textOf(c).text(ui::text(ui::Text::NavDownloads), area.x, area.y, rowH * 0.7f, theme::kText);
    const float bh = rowH * 1.0f;
    const float openW = fitButtonWidth(c, ui::text(ui::Text::OpenFolder), rowH);
    const float clrW = fitButtonWidth(c, ui::text(ui::Text::ClearFinished), rowH);
    Rect clr = {area.x + area.w - clrW, area.y, clrW, bh};
    Rect opn = {clr.x - openW - gap, area.y, openW, bh};
    theme::button(c, opn.x, opn.y, opn.w, opn.h, ui::text(ui::Text::OpenFolder), theme::ButtonKind::Secondary,
                  btnState(hoveredAction, ActDlOpenFolder, pointerDown), bh * 0.2f);
    theme::button(c, clr.x, clr.y, clr.w, clr.h, ui::text(ui::Text::ClearFinished), theme::ButtonKind::Secondary,
                  btnState(hoveredAction, ActDlClearFinished, pointerDown), bh * 0.2f);
    hits.push_back({opn, ActDlOpenFolder});
    hits.push_back({clr, ActDlClearFinished});

    float y = area.y + rowH * 1.5f;
    if (snap.jobs.empty()) {
        textOf(c).text(ui::text(ui::Text::NothingDownloading), area.x, y, rowH * 0.42f, theme::kDim);
        return rowH * 2.0f;
    }

    const int runIdx = running_job_index(snap);
    const bool active = runIdx >= 0;
    const std::string currentTrack = active ? track_line(snap.progress) : std::string();
    const bool showNote = !active && !snap.note.empty();

    // ── Overview panel: aggregate queue, total tracks, current item/track ────
    const float ovX = area.x, ovY = y, ovW = area.w;
    const float line1H = rowH * 0.45f;
    const float barH = rowH * 0.18f;
    const float line2H = rowH * 0.36f;
    float ovH = gap + line1H + rowH * 0.14f + barH + rowH * 0.16f + line2H;
    if (active) {
        ovH += rowH * 0.14f + rowH * 0.45f;
        if (!currentTrack.empty()) ovH += rowH * 0.40f;
        ovH += rowH * 0.40f;
    }
    if (showNote) ovH += rowH * 0.14f + rowH * 0.40f;
    ovH += gap;

    c.rect(ovX, ovY, ovW, ovH, theme::kPanel, theme::radius(rowH));
    const float ix = ovX + pad, iw = std::max(0.0f, ovW - pad * 2.0f);
    float oy = ovY + gap;

    std::string counts;
    auto addCount = [&](int n, const char* label) {
        if (!counts.empty()) counts += " \xC2\xB7 ";
        counts += std::to_string(n) + " " + label;
    };
    addCount(snap.running, ui::text(ui::Text::Downloading));
    addCount(snap.waiting, ui::text(ui::Text::WaitingLabel));
    addCount(snap.done, ui::text(ui::Text::Done));
    addCount(snap.failed, ui::text(ui::Text::FailedLabel));
    char pct[16];
    std::snprintf(pct, sizeof pct, "%d%%", static_cast<int>(snap.fraction() * 100.0 + 0.5));
    const float pctW = textOf(c).textWidth(pct, body);
    textOf(c).text(truncateToWidth(c, counts, std::max(0.0f, iw - pctW - gap), body, FontStyle::Roman),
                   ix, oy, body, theme::kText);
    textOf(c).textRight(pct, ix + iw, oy, body,
                        (snap.failed > 0 && !active) ? theme::kDanger : theme::kAccent);
    oy += line1H + rowH * 0.14f;

    const float frac = static_cast<float>(snap.fraction());
    c.rect(ix, oy, iw, barH, theme::kTrack, barH * 0.5f);
    const Color barColor = (snap.failed > 0 && !active) ? theme::kDanger : theme::kAccent;
    if (frac > 0.0f) c.rect(ix, oy, iw * frac, barH, barColor, barH * 0.5f);
    oy += barH + rowH * 0.16f;

    std::string aggregates;
    if (snap.tracks_total > 0)
        aggregates = ui::fmt(ui::Text::TracksNofM, snap.tracks_done, snap.tracks_total);
    else
        aggregates = ui::count_kind("item", static_cast<int>(snap.jobs.size()));
    if (snap.est_bytes_total > 0)
        aggregates += " \xC2\xB7 ~" + presenter::format_bytes(snap.est_bytes_total);
    textOf(c).text(truncateToWidth(c, aggregates, iw, small, FontStyle::Roman),
                   ix, oy, small, theme::kDim);
    oy += line2H;

    if (active) {
        oy += rowH * 0.14f;
        const std::string head = std::string(ui::text(ui::Text::NowDownloading)) + ": " +
                                 job_heading(snap.jobs[static_cast<size_t>(runIdx)].item);
        textOf(c).text(truncateToWidth(c, head, iw, body, FontStyle::Bold), ix, oy, body, theme::kText);
        oy += rowH * 0.45f;
        if (!currentTrack.empty()) {
            textOf(c).text(truncateToWidth(c, currentTrack, iw, small, FontStyle::Roman),
                           ix, oy, small, theme::kAccent);
            oy += rowH * 0.40f;
        }
        textOf(c).text(truncateToWidth(c, progress_stats(snap.progress), iw, small, FontStyle::Roman),
                       ix, oy, small, theme::kDim);
        oy += rowH * 0.40f;
    }
    if (showNote) {
        oy += rowH * 0.14f;
        textOf(c).text(truncateToWidth(c, snap.note, iw, small, FontStyle::Roman),
                       ix, oy, small, theme::kDanger);
        oy += rowH * 0.40f;
    }
    y = ovY + ovH + gap;

    // ── Scrollable job list ─────────────────────────────────────────────────
    const float hh = rowH * 0.9f;
    const float headerY = y;
    c.rect(area.x, headerY, area.w, rule * 1.5f, theme::kText);
    textOf(c).textStyled(ui::text(ui::Text::ColTitle), area.x + rowH * 3.4f,
                         headerY + (hh - body) * 0.5f, body, theme::kText, FontStyle::Bold);
    textOf(c).textStyled("Status", area.x + theme::textSmall(rowH),
                         headerY + (hh - body) * 0.5f, body, theme::kText, FontStyle::Bold);
    c.rect(area.x, headerY + hh - rule, area.w, rule, theme::kText);
    const float bodyY = headerY + hh;
    const float bodyH = std::max(0.0f, area.y + area.h - bodyY);

    c.setClip(area.x, bodyY, area.w, bodyH);
    const float tx = area.x + rowH * 3.4f;
    float ry = bodyY - scrollPx;
    for (size_t i = 0; i < snap.jobs.size(); ++i) {
        const auto& j = snap.jobs[i];
        const bool isRunning = j.status == JobStatus::Running;
        const bool hasTrack = isRunning && !currentTrack.empty();
        const bool isFailed = j.status == JobStatus::Failed;
        const bool hasError = isFailed && !j.error.empty();
        const bool hasButton = isFailed || j.status == JobStatus::Done;
        const float rh = isRunning ? rowH * (hasTrack ? 1.90f : 1.55f)
                        : hasError ? rowH * 1.42f
                                   : rowH * 1.22f;
        const float btnW = hasButton
            ? fitButtonWidth(c, isFailed ? ui::text(ui::Text::Retry) : ui::text(ui::Text::OpenFolder), rowH)
            : 0.0f;
        const float textMaxW = std::max(rowH * 1.5f,
            area.x + area.w - pad - (hasButton ? btnW + gap : 0.0f) - tx);
        if (ry + rh >= bodyY && ry <= bodyY + bodyH) {
            const char* st = isRunning ? ui::text(ui::Text::Downloading)
                           : j.status == JobStatus::Waiting ? ui::text(ui::Text::WaitingLabel)
                           : j.status == JobStatus::Done    ? ui::text(ui::Text::Done)
                                                            : ui::text(ui::Text::FailedLabel);
            const Color col = isFailed ? theme::kDanger
                            : j.status == JobStatus::Done ? theme::kAccent : theme::kText;
            textOf(c).text(st, area.x + theme::textSmall(rowH), ry + rowH * 0.14f, body, col);
            textOf(c).text(truncateToWidth(c, job_heading(j.item), textMaxW, body, FontStyle::Roman),
                           tx, ry + rowH * 0.12f, body, theme::kText);

            if (isRunning) {
                const float barY = ry + rowH * (hasTrack ? 1.08f : 0.72f);
                const float statsY = ry + rowH * (hasTrack ? 1.32f : 0.98f);
                if (hasTrack)
                    textOf(c).text(truncateToWidth(c, currentTrack, textMaxW, small, FontStyle::Roman),
                                   tx, ry + rowH * 0.58f, small, theme::kText);
                const float bf = static_cast<float>(progress_fraction(snap.progress));
                c.rect(tx, barY, textMaxW, rowH * 0.14f, theme::kTrack, rowH * 0.07f);
                if (bf > 0.0f)
                    c.rect(tx, barY, textMaxW * bf, rowH * 0.14f, theme::kAccent, rowH * 0.07f);
                textOf(c).text(truncateToWidth(c, progress_stats(snap.progress), textMaxW, small, FontStyle::Roman),
                               tx, statsY, small, theme::kDim);
            } else if (hasError) {
                textOf(c).text(truncateToWidth(c, j.error, textMaxW, small, FontStyle::Roman),
                               tx, ry + rowH * 0.62f, small, theme::kDanger);
            } else {
                const std::string meta = item_meta(j.item);
                if (!meta.empty())
                    textOf(c).text(truncateToWidth(c, meta, textMaxW, small, FontStyle::Roman),
                                   tx, ry + rowH * 0.60f, small, theme::kDim);
            }

            if (hasButton) {
                const bool retry = isFailed;
                const int action = retry ? ActDlRetryBase + static_cast<int>(i)
                                         : ActDlOpenJobBase + static_cast<int>(i);
                Rect b = {area.x + area.w - pad - btnW, ry + rowH * 0.15f,
                          btnW, std::min(rh - rowH * 0.25f, rowH * 0.95f)};
                theme::button(c, b.x, b.y, b.w, b.h, retry ? ui::text(ui::Text::Retry) : ui::text(ui::Text::OpenFolder),
                              theme::ButtonKind::Secondary,
                              btnState(hoveredAction, action, pointerDown), b.h * 0.2f);
                if (b.y >= bodyY && b.y + b.h <= bodyY + bodyH) hits.push_back({b, action});
            }
            c.rect(area.x, ry + rh - rule * 0.5f, area.w, rule, theme::kTrack);
        }
        ry += rh;
    }
    c.rect(area.x, ry, area.w, rule * 1.5f, theme::kText);
    c.clearClip();

    return std::max(0.0f, (ry - bodyY) - bodyH);
}

} // namespace gui
