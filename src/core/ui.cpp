#include "ui.h"

#include "hud.h"

#include <algorithm>

#include <cstdio>
#include <cstdlib>

#include <cmath>

#include "game.h"

namespace ui {
namespace {

constexpr float kFont = 18, kLine = 24, kPad = 10, kMargin = 16;  // pixels

// RydeMe's colours, from the phone app.
constexpr unsigned kMidnight = 0x111936F2;   // title bar and background
constexpr unsigned kPink = 0xFF478EFF;       // accents
constexpr unsigned kWhite = 0xFAFAFAFF;      // primary text
constexpr unsigned kMuted = 0x929DB5FF;      // secondary text
constexpr unsigned kField = 0xFAFAFA22;

// While the phone's screen is being drawn (phoneScreen): the canvas is its 512 x 1024 picture, not the window.
bool g_onPhone = false;
constexpr float kPhoneW = 512, kPhoneH = 1024;

struct Screen {
    float w, h;          // the canvas drawn on, pixels
    float winW, winH;    // the window, pixels: text is measured in it
    Screen() {
        int iw, ih;
        game::screenSize(iw, ih);
        winW = static_cast<float>(iw);
        winH = static_cast<float>(ih);
        w = g_onPhone ? kPhoneW : winW;
        h = g_onPhone ? kPhoneH : winH;
    }
    void box(float x, float y, float bw, float bh, unsigned rgba) const { game::drawBox(x / w, y / h, bw / w, bh / h, rgba); }
    void text(const std::string& s, float x, float y, unsigned rgba) const {
        game::drawText(s.c_str(), x / w, y / h, kFont / h, rgba, false);
    }
};

}  // namespace

namespace {

// The panel's own colours (from the RydeMe app).
// Backgrounds at 75% opacity (0xC0), the least any panel has; text, markers and the progress bar fully opaque.
constexpr unsigned kTrack = 0x3B4464C0, kBar = 0xFF4E9BFF;
constexpr unsigned kCardText = 0xF4F5FAFF, kCardMuted = 0xB3BAD2FF, kCardCyan = 0x5FE0EEFF, kCardWarning = 0xFF5A5AFF;

float g_hudScale = 1;  // HudSize in the ini, the Settings page (ui::setHudScale): the panels, not the phone's screen

// Design units are pixels of a 1080-line screen, times the HUD size. The gap to the screen's corner stays the same.
struct Card {
    Screen s;
    float k = g_onPhone ? 1 : s.h / 1080 * g_hudScale;  // phone: 1 unit = 1 px
    float x0 = g_onPhone ? 0 : 24 * s.h / 1080, y0 = x0;
    bool dry = false;  // a measuring pass: nothing is drawn (the panel's height is needed before its background)
    void box(float x, float y, float w, float h, unsigned rgba) const {
        if (!dry) s.box(x0 + x * k, y0 + y * k, w * k, h * k, rgba);
    }
    // Measured in the window (text of the same pixel height is as wide on the phone's picture).
    float width(const std::string& t, float size) const { return game::textWidth(t, size * k / s.winH) * s.winW / k; }
    // ViceHook's font, measured in game: capitals start 0.37 of the size below the y given and are 0.68 of it tall.
    static constexpr float kCapOffset = 0.37f, kCap = 0.68f;
    // Text placed by the top of its capitals (what the layout measures), SIZE in design pixels.
    void text(const std::string& t, float x, float capTop, float size, unsigned rgba, bool right, bool bold = false) const {
        if (dry) return;
        const float y = capTop - kCapOffset * size;
        game::drawText(t.c_str(), (x0 + x * k) / s.w, (y0 + y * k) / s.h, size * k / s.h, rgba, right);
        if (bold)  // the overlay has one weight: a second pass a fraction to the side
            game::drawText(t.c_str(), (x0 + (x + 0.045f * size) * k) / s.w, (y0 + y * k) / s.h, size * k / s.h, rgba, right);
    }
    // T cut with "..." to fit in MAX design pixels.
    std::string fit(const std::string& t, float size, float max) const {
        if (width(t, size) <= max) return t;
        std::string cut = t;
        while (!cut.empty()) {
            cut.pop_back();
            while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80) cut.pop_back();
            if (width(cut + "...", size) <= max) return cut + "...";
        }
        return "...";
    }
};

constexpr game::Icon kArrows[8] = {game::Icon::ArrowAhead,  game::Icon::ArrowAheadRight, game::Icon::ArrowRight,
                                   game::Icon::ArrowBehindRight, game::Icon::ArrowBehind, game::Icon::ArrowBehindLeft,
                                   game::Icon::ArrowLeft,   game::Icon::ArrowAheadLeft};
const char* const kArrowText[8] = {"\xE2\x86\x91", "\xE2\x86\x97", "\xE2\x86\x92", "\xE2\x86\x98",
                                   "\xE2\x86\x93", "\xE2\x86\x99", "\xE2\x86\x90", "\xE2\x86\x96"};

}  // namespace

// The panels: rounded sheets of frosted glass (the game blurred behind
// them, a navy tint, a hairline edge), the logo as the title, cyan for good and pink for bad.
constexpr float kRadius = 18;
constexpr unsigned kRule = 0xFFFFFF14;       // hairlines between sections
bool g_frosted = true;                       // FrostedPanels in the ini (ui::setFrosted)
void rounded(const Card& c, float x, float y, float w, float h, unsigned from, unsigned to, float radius, float line = 0);

// The glass behind a panel W x H at the card's corner: the game blurred (ViceHook drawBlur, in_frame=1) in a cross
// that leaves the round corners out, then the tint, then a hairline edge.
void glass(const Card& c, float W, float H) {
    if (c.dry) return;
    if (g_frosted) {
        const float r = kRadius, strength = 42.0f / 1080;  // ViceHook blurs with a deviation of a third of it: 14 px at 1080p
        const auto blur = [&](float x, float y, float w, float h) {
            game::drawBlur((c.x0 + x * c.k) / c.s.w, (c.y0 + y * c.k) / c.s.h, w * c.k / c.s.w, h * c.k / c.s.h, strength);
        };
        blur(0, r, W, H - 2 * r);
        blur(r, 0, W - 2 * r, r);
        blur(r, H - r, W - 2 * r, r);
    }
    const unsigned tint = g_frosted ? 0x141A328C : 0x141A32C8;  // without the blur, more of it, to stay readable
    rounded(c, 0, 0, W, H, tint, tint, kRadius);
    rounded(c, 0, 0, W, H, 0xFFFFFF1A, 0xFFFFFF1A, kRadius, 1);
}

void setFrosted(bool on) { g_frosted = on; }
void setHudScale(float scale) { g_hudScale = scale; }

// The animations' clocks: how far MS is through LASTING milliseconds that start at FROM, 0..1.
float through(std::uint64_t ms, float from, float lasting) {
    return std::clamp((static_cast<float>(ms) - from) / lasting, 0.0f, 1.0f);
}
float easeOut(float t) { return 1 - (1 - t) * (1 - t) * (1 - t); }
float smooth(float t) { return t * t * (3 - 2 * t); }
float bump(float t) { return std::sin(t * 3.1415926f); }  // up and back down
unsigned mixed(unsigned a, unsigned z, float t) {  // from one colour to another, channel by channel
    unsigned out = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        const float x = static_cast<float>((a >> sh) & 0xFF), y = static_cast<float>((z >> sh) & 0xFF);
        out |= static_cast<unsigned>(x + (y - x) * t) << sh;
    }
    return out;
}

// The figure in S ("$1,234", "6", "2.3 mi") on its way up from 0, T 0..1 of the way: written as the whole one is.
std::string counted(const std::string& s, float t) {
    const std::size_t from = s.find_first_of("0123456789");
    if (t >= 1 || from == std::string::npos) return s;
    std::size_t to = s.find_first_not_of("0123456789,.", from);
    if (to == std::string::npos) to = s.size();
    std::string digits = s.substr(from, to - from);
    digits.erase(std::remove(digits.begin(), digits.end(), ','), digits.end());
    const std::size_t dot = digits.find('.');
    const int decimals = dot == std::string::npos ? 0 : static_cast<int>(digits.size() - dot - 1);
    char text[48];
    std::snprintf(text, sizeof text, "%.*f", decimals, std::strtod(digits.c_str(), nullptr) * static_cast<double>(t));
    std::string now = text;
    for (int i = static_cast<int>(std::min(now.find('.'), now.size())) - 3; i > 0; i -= 3) now.insert(static_cast<std::size_t>(i), ",");
    return s.substr(0, from) + now + s.substr(to);
}

// The brand's scale for a score 0..1: cyan when good (1), violet at 0.75, pink from 0.5 (the score chart, the rating
// panel's bars).
unsigned brandColour(float score) {
    const float t = std::clamp((1 - score) * 4, 0.0f, 2.0f);
    struct Rgb {
        float r, g, b;
    };
    constexpr Rgb cyan{0x5F, 0xE0, 0xEE}, violet{0xC0, 0x6C, 0xF0}, pink{0xFF, 0x4E, 0x9B};
    const Rgb& a = t <= 1 ? cyan : violet;
    const Rgb& b = t <= 1 ? violet : pink;
    const float f = t <= 1 ? t : t - 1;
    const auto mix = [&](float x, float y) { return static_cast<unsigned>(std::lround(x + (y - x) * f)); };
    return mix(a.r, b.r) << 24 | mix(a.g, b.g) << 16 | mix(a.b, b.b) << 8 | 0xFFu;
}

// The estimated fare under the route: "Estimated fare" and the total; with more than one charge, a small line under it
// listing them ("Fare $52 + Surge $16 + Airport fee $5", surge in pink), wrapped onto more lines if it is too long.
// Returns the height it takes (0 without a fare).
unsigned scoreColour(float score);
unsigned faded(unsigned rgba, float opacity);
void statsPage(const Card& c, const AppCard& app);
void onboarding(const Card& c, const AppCard& app);
void mailPage(const Card& c, const AppCard& app);
void senderBadge(const Card& c, const std::string& from, float x, float y, float size, bool bright);
void hotZonesTab(const Card& c, const AppCard& app);
void settingsPage(const Card& c, const AppCard& app);
void earningsPage(const Card& c, const AppCard& app);
void ratingsPage(const Card& c, const AppCard& app);
void historyPage(const Card& c, const AppCard& app);
void receiptPage(const Card& c, const AppCard& app);
void tabBar(const Card& c, const AppCard& app);
void homeTab(const Card& c, const AppCard& app);
void otherTab(const Card& c, const AppCard& app);
void promoBack(const Card& c, float x, float y, float w, float h);
void promoFace(const Card& c, const AppCard::Promo& p, float x, float y, float w, float dx, float alpha);
void promotionsTab(const Card& c, const AppCard& app);

// The ryde score, between the route and the fare: "Ryde score", what it just lost points for and the score now, then the
// last 30 s as a line over a soft fill, in the rating panel's colours, with a faint guide at 85 (five stars from there).
float scoreSection(const Card& c, const Panel& panel, float top, float W, float pad) {
    if (panel.score.empty()) return 0;
    constexpr float headRow = 22, plot = 40, axis = 15, gap = 6, bottomPad = 6;
    const float height = 1 + 8 + headRow + gap + plot + axis + bottomPad;
    c.box(0, top, W, 1, kRule);  // a hairline above, like the fare's
    const float now = panel.score.back();
    const unsigned nowColour = brandColour(now / 100);
    const float mid = top + 1 + 8 + headRow / 2;
    c.text("Ryde score", pad, mid - Card::kCap * 13 / 2, 13, kCardMuted, false);
    if (!panel.scoreNote.empty()) {  // pops in (from a little large), and fades out in its last half second
        const float in = easeOut(through(panel.scoreNoteMs, 0, 220));
        const float out = through(panel.scoreNoteMs, static_cast<float>(kScoreNoteMs) - 500, 500), size = 13 * (1.3f - 0.3f * in);
        c.text(panel.scoreNote, pad + c.width("Ryde score", 13) + 10, mid - Card::kCap * size / 2, size,
               faded(kBar, (0.35f + 0.65f * in) * (1 - out)), false);
    }
    char text[16];
    std::snprintf(text, sizeof(text), "%.0f", now);
    c.text(text, W - pad, mid - Card::kCap * 18 / 2, 18, now >= 90 ? kCardText : nowColour, true, true);
    const float plotTop = top + 1 + 8 + headRow + gap, left = pad, width = W - 2 * pad;
    const auto yOf = [&](float v) { return plotTop + plot * (1 - std::clamp(v, 0.0f, 100.0f) / 100); };
    for (float gx = left; gx < left + width; gx += 7) c.box(gx, yOf(85), 3, 1, 0xF4F5FA30);  // a dashed guide at 85: five stars
    const std::size_t n = panel.score.size(), slots = std::max(panel.scoreSlots, n);
    const float step = width / static_cast<float>(slots > 1 ? slots - 1 : 1);
    for (std::size_t i = 0; i < n; i++) {
        const float x = left + width - step * static_cast<float>(n - 1 - i);
        const float a = yOf(panel.score[i]), b = i ? yOf(panel.score[i - 1]) : a;
        const unsigned colour = brandColour(panel.score[i] / 100);
        // Columns snapped to whole screen pixels, side by side: no seams, no overlaps (the fill is see-through).
        const auto snap = [&](float v) { return std::round(v * c.k) / c.k; };
        const float x0 = snap(x - (i ? step : 1.5f)), w = snap(x) - x0;
        if (x0 < left - 0.01f || w <= 0) continue;
        c.box(x0, a, w, plotTop + plot - a, 0xFF4E9B2Eu);  // a soft pink fill under the line
        const float lineTop = std::min(a, b) - 1, lineBottom = std::max(a, b) + 1;
        c.box(x0, lineTop, w, lineBottom - lineTop, colour);  // the line: joined-up steps, 2 px thick
    }
    c.box(left + width - 2.5f, yOf(now) - 2.5f, 5, 5, nowColour);  // the latest point
    const float axisTop = plotTop + plot + 5;
    c.text("30 s ago", left, axisTop, 10.5f, kCardMuted, false);
    c.text("now", left + width, axisTop, 10.5f, kCardMuted, true);
    return height;
}

float fareSection(const Card& c, const Panel& panel, float top, float W, float pad) {
    if (panel.charges.empty()) return 0;
    constexpr float row = 26, small = 11.5f, smallRow = 17, total = 20;
    std::vector<std::vector<std::pair<std::string, unsigned>>> lines;  // pieces of text and their colours, a line each
    if (panel.charges.size() > 1) {
        lines.emplace_back();
        float x = 0;
        for (std::size_t i = 0; i < panel.charges.size(); i++) {
            const Charge& ch = panel.charges[i];
            const std::string piece = ch.label + " " + ch.amount, join = i ? " + " : "";
            const float w = c.width(join + piece, small);
            if (i && x + w > W - 2 * pad) {  // onto the next line, starting with the "+"
                lines.emplace_back();
                x = 0;
            }
            if (!join.empty()) lines.back().push_back({join, kCardMuted});
            lines.back().push_back({piece, ch.accent ? kBar : kCardText});
            x += w;
        }
    }
    const float height = 1 + 8 + row + smallRow * static_cast<float>(lines.size()) + 4;
    c.box(0, top, W, 1, kRule);  // a hairline between the route and the fare
    const float mid = top + 1 + 8 + row / 2;
    c.text("Estimated fare", pad, mid - Card::kCap * 13 / 2, 13, kCardMuted, false);
    c.text(panel.total, W - pad, mid - Card::kCap * total / 2, total, kCardText, true, true);
    float y = top + 1 + 8 + row + 1;
    for (const auto& line : lines) {
        float x = pad;
        for (const auto& [text, colour] : line) {
            c.text(text, x, y, small, colour, false);
            x += c.width(text, small);
        }
        y += smallRow;
    }
    return height;
}

float missionPanelPass(const Panel& panel, bool dry);

float missionPanel(const Panel& panel) {
    const float height = missionPanelPass(panel, true);  // measured first: the glass goes under it all
    Card c;
    glass(c, 360, height);
    return missionPanelPass(panel, false);
}

float missionPanelPass(const Panel& panel, bool dry) {
    Card c;
    c.dry = dry;
    constexpr float W = 360, pad = 15, head = 40, track = 7;
    const float bodyTop = head + (panel.progressBar ? track : 0);
    // Each stop's area line, under its name, adds a row to the route (only when there is one to show).
    const bool areas = std::any_of(panel.stops.begin(), panel.stops.end(), [](const Stop& s) { return !s.area.empty(); });
    constexpr float kAreaRow = 18;
    const float sub = areas ? kAreaRow : 0;
    const float bodyHeight = panel.stops.empty() ? 49 : 105 + 2 * sub;

    // Title: the logo (the title's text if it can't be drawn), and the time of day at the right.
    constexpr float logoH = 22, logoW = logoH * 515 / 80;
    if (!dry && !game::drawIcon(game::Icon::PhoneLogo, (c.x0 + pad * c.k) / c.s.w, (c.y0 + (head / 2 - logoH / 2 + 1) * c.k) / c.s.h,
                                logoW * c.k / c.s.w, logoH * c.k / c.s.h))
        c.text(panel.title, pad, head / 2 - Card::kCap * 14 / 2, 14, kCardText, false, true);
    if (!panel.clock.empty()) c.text(panel.clock, W - pad, head / 2 - Card::kCap * 13 / 2, 13, kCardMuted, true);
    const float scoreHeight = scoreSection(c, panel, bodyTop + bodyHeight, W, pad);
    const float height = bodyTop + bodyHeight + scoreHeight + fareSection(c, panel, bodyTop + bodyHeight + scoreHeight, W, pad);
    // Progress: the share of the trip driven, a thin pink line over a faint track, inset like the text.
    if (panel.progressBar && !dry) {
        rounded(c, pad, head, W - 2 * pad, 3, 0xFFFFFF14, 0xFFFFFF14, 1.5f);
        const float done = panel.progress < 0 ? 0 : panel.progress > 1 ? 1 : panel.progress;
        if (done > 0) {
            const float X = (c.x0 + pad * c.k) / c.s.w, Y = (c.y0 + head * c.k) / c.s.h;
            if (!game::drawRounded(X, Y, (W - 2 * pad) * done * c.k / c.s.w, 3 * c.k / c.s.h, kBar, 0xFF8AB8FF, true, 1.5f * c.k / c.s.h))
                c.box(pad, head, (W - 2 * pad) * done, 3, kBar);
        }
    }

    // Headline: an arrow or the stop chevrons, the big text, a note after it, and the trip length at the right.
    const float capTop = bodyTop + 17;
    // The big headline (mostly lower case, with descenders) looks low when its capitals are centred on the small
    // trip text: in game it needed raising. Its icon moves with it.
    constexpr float kHeadlineLift = 2.5f;
    const float middle = capTop + Card::kCap * 24 / 2;
    const float tripWidth = (panel.trip.empty() ? 0 : c.width(panel.trip, 13) + 12) + (panel.spinner ? 30 : 0);
    const auto headline = [&](const Headline& h, float opacity) {
        if (opacity <= 0) return;
        float x = pad;
        if (h.glyph != Glyph::None) {
            const bool arrow = h.glyph == Glyph::Arrow;
            const int dir = ((h.arrow % 8) + 8) % 8;
            const float size = arrow ? 21 : 19.5f, top = bodyTop + (arrow ? 15 : 16.5f) - kHeadlineLift, left = pad + (arrow ? 0.5f : 2);
            const game::Icon icon = arrow ? kArrows[dir] : game::Icon::Chevrons;
            if (!dry && !game::drawIcon(icon, (c.x0 + left * c.k) / c.s.w, (c.y0 + top * c.k) / c.s.h, size * c.k / c.s.w, size * c.k / c.s.h, opacity))
                c.text(arrow ? kArrowText[dir] : "\xE2\x8C\x84", left, capTop, 24, faded(arrow ? kBar : kCardCyan, opacity), false, true);
            x = pad + 35.5f;
        }
        float bigSize = 24;
        const float room = W - pad - tripWidth - x - (h.note.empty() ? 0 : c.width(h.note, 14) + 8);
        while (bigSize > 18 && c.width(h.text, bigSize) > room) bigSize -= 1;
        const std::string big = c.fit(h.text, bigSize, room);
        // The headline and the trip length share a centre line (the middle of their capitals); the note sits on the
        // headline's baseline.
        const float bigTop = middle - Card::kCap * bigSize / 2 - kHeadlineLift;
        c.text(big, x, bigTop, bigSize, faded(h.warning ? kCardWarning : kCardText, opacity), false, true);
        if (!h.note.empty())
            c.text(h.note, x + c.width(big, bigSize) + 8, bigTop + Card::kCap * (bigSize - 14), 14, faded(kCardMuted, opacity), false);
    };
    // One headline gives way to the next: the old one is nearly gone before the new one is readable (never two at once).
    headline(panel.headlineBefore, 1 - through(static_cast<std::uint64_t>(panel.headlineSwap * 1000), 0, 500));
    headline(panel.headline, through(static_cast<std::uint64_t>(panel.headlineSwap * 1000), 350, 650));
    if (!panel.trip.empty()) c.text(panel.trip, W - pad, middle - Card::kCap * 13 / 2, 13, kCardMuted, true);
    if (panel.spinner) {  // 8 dots on a ring; the lit one goes round, the ones behind it fade
        constexpr float kPi = 3.14159265f, radius = 9, dot = 5.5f;
        const float cx = W - pad - radius - dot / 2, cy = middle;
        const int lit = static_cast<int>(panel.spinnerTurn * 8) % 8;
        for (int i = 0; i < 8; i++) {
            const float a = 2 * kPi * static_cast<float>(i) / 8 - kPi / 2;
            const float x = cx + radius * std::cos(a) - dot / 2, y = cy + radius * std::sin(a) - dot / 2;
            const int behind = (lit - i + 8) % 8;
            const float opacity = 1.0f - 0.11f * static_cast<float>(behind);
            if (!dry && !game::drawIcon(game::Icon::Dot, (c.x0 + x * c.k) / c.s.w, (c.y0 + y * c.k) / c.s.h, dot * c.k / c.s.w,
                                dot * c.k / c.s.h, opacity))
                c.box(x, y, dot, dot, (kBar & 0xFFFFFF00u) | static_cast<unsigned>(255 * opacity));
        }
    }

    // The route: a round badge per stop (its picture says what happens there; filled for the leg being driven), joined by
    // a cyan line, then the name and, under it, the area. The names line up with the headline.
    if (panel.stops.empty()) return height;
    const float rowTop[2] = {bodyTop + 53, bodyTop + 79 + sub}, textLeft = pad + 35.5f, middleX = pad + 11;
    const float badge = areas ? 26.0f : 20.0f;  // the rows are closer together without the area lines
    const float down = Card::kCap * 14.5f / 2 + (areas ? 8 : 0);  // to a badge's middle: between name and area, or the name's
    if (panel.stops.size() > 1)
        c.box(middleX - 1, rowTop[0] + down + badge / 2, 2, rowTop[1] - rowTop[0] - badge, kCardCyan);  // between the badges
    for (std::size_t i = 0; i < panel.stops.size() && i < 2; i++) {
        const Stop& st = panel.stops[i];
        const float left = middleX - badge / 2, top = rowTop[i] + down - badge / 2;
        // Without pictures (an older ViceHook): a plain disc or ring.
        if (!dry && !game::drawIcon(st.badge, (c.x0 + left * c.k) / c.s.w, (c.y0 + top * c.k) / c.s.h, badge * c.k / c.s.w,
                                    badge * c.k / c.s.h))
            rounded(c, left, top, badge, badge, kCardCyan, kCardCyan, badge / 2, st.active ? 0 : 1.5f);
        const float room = W - pad - textLeft;
        c.text(c.fit(st.name, 14.5f, room - (st.active ? 1 : 0)), textLeft, rowTop[i], 14.5f, st.active ? kCardText : kCardMuted, false, st.active);
        if (!st.area.empty()) c.text(c.fit(st.area, 12.5f, room), textLeft, rowTop[i] + kAreaRow, 12.5f, kCardMuted, false);
    }
    return height;
}

// Green at 1, yellow at 0.75, red from 0.5 (the score chart's colours).
unsigned scoreColour(float score) {
    const float t = std::clamp((1 - score) * 4, 0.0f, 2.0f);
    struct Rgb {
        float r, g, b;
    };
    constexpr Rgb green{0x4C, 0xD9, 0x64}, yellow{0xFF, 0xD6, 0x0A}, red{0xFF, 0x3B, 0x30};
    const Rgb& a = t <= 1 ? green : yellow;
    const Rgb& b = t <= 1 ? yellow : red;
    const float f = t <= 1 ? t : t - 1;
    const auto mix = [&](float x, float y) { return static_cast<unsigned>(std::lround(x + (y - x) * f)); };
    return mix(a.r, b.r) << 24 | mix(a.g, b.g) << 16 | mix(a.b, b.b) << 8 | 0xFFu;
}

float requestPanel(const RequestPanel& r, float top) {
    Card c;
    c.y0 += top * c.k;
    constexpr float W = 360, pad = 15, head = 36, barTop = head + 2, routeTop = barTop + 16, row = 40;
    const float chargesTop = routeTop + 2 * row + 12, line = 18;
    const std::size_t rows = r.charges.size() > 1 ? r.charges.size() : 0;  // the fare alone is just the total
    const float totalTop = chargesTop + static_cast<float>(rows) * line + 6, pillTop = totalTop + 40, pill = 34;
    const float H = pillTop + pill + pad;
    const float o = std::clamp(r.open, 0.0f, 1.0f), grow = o * o * (3 - 2 * o);  // smooth
    const float shown = std::max(1.0f, H * grow);
    glass(c, W, shown);
    const float alpha = std::clamp((o - 0.8f) / 0.2f, 0.0f, 1.0f);  // the words come once the glass is (nearly) full, go before it shrinks
    if (alpha <= 0.01f) return shown;
    const auto a = [&](unsigned rgba) { return faded(rgba, alpha); };
    // The title and the seconds left (pink in the last five).
    c.text("Ryde Escort request", pad, head / 2 - Card::kCap * 15 / 2 + 2, 15, a(kCardText), false, true);
    const std::string secs = std::to_string(r.seconds) + " s";
    // Each of the last five seconds starts with a gentle pulse, of the figure and the bar.
    const float beat = r.seconds > 5 || r.accepted || r.declined ? 0
                       : r.tick < 0.12f ? smooth(r.tick / 0.12f) : 1 - smooth(std::clamp((r.tick - 0.12f) / 0.5f, 0.0f, 1.0f));
    const float secsSize = 15 * (1 + 0.2f * beat);
    c.text(secs, W - pad, head / 2 - Card::kCap * secsSize / 2 + 2, secsSize, a(r.seconds <= 5 ? kBar : kCardCyan), true, true);
    // The countdown: a bar shrinking to the left, cyan going pink as time runs out.
    const float bw = W - 2 * pad;
    rounded(c, pad, barTop, bw, 4, a(0xFFFFFF1A), a(0xFFFFFF1A), 2);
    const float left = std::clamp(r.left, 0.0f, 1.0f);
    if (left > 0.005f) {
        const unsigned colour = brandColour(0.5f + 0.5f * left);
        const float thick = 4 + 2 * beat;
        rounded(c, pad, barTop + 2 - thick / 2, std::max(4.0f, bw * left), thick, a(colour), a(colour), thick / 2);
    }
    // The route: pickup and drop-off, markers joined as on the driver panel.
    const float mark = 11, markLeft = pad, textLeft = pad + mark + 12;
    c.box(markLeft + mark / 2 - 1, routeTop + 4 + mark, 2, row - mark, a(kCardCyan));  // from one marker to the next, as on the driver panel
    for (int i = 0; i < 2; i++) {
        const float y = routeTop + static_cast<float>(i) * row;
        rounded(c, markLeft, y + 4, mark, mark, a(kCardCyan), a(kCardCyan), 3, i == 0 ? 0 : 1.5f);
        const std::string& name = i == 0 ? r.pickup : r.dropoff;
        const std::string& area = i == 0 ? r.pickupArea : r.dropoffArea;
        const std::string& right = i == 0 ? r.away : r.trip;
        const float rw = right.empty() ? 0 : c.width(right, 12.5f) + 10;
        c.text(c.fit(name, 15, W - pad - textLeft - rw), textLeft, y + 3, 15, a(kCardText), false, i == 0);
        if (!right.empty()) c.text(right, W - pad, y + 5, 12.5f, a(kCardMuted), true);
        const std::string riders = i == 0 && r.riders > 1 ? std::to_string(r.riders) + " Ryders" : "";
        const float ridersW = riders.empty() ? 0 : c.width(riders, 12.5f) + 10;  // the only thing on the area's own row
        if (!area.empty()) c.text(c.fit(area, 12.5f, W - pad - textLeft - ridersW), textLeft, y + 21, 12.5f, a(kCardMuted), false);
        if (!riders.empty()) c.text(riders, W - pad, y + 21, 12.5f, a(kCardMuted), true);
    }
    // The fare: its parts (when there is more than one), then the total.
    c.box(pad, chargesTop - 6, bw, 1, a(kRule));
    float y = chargesTop + 2;
    for (std::size_t i = 0; i < rows; i++) {
        const Charge& ch = r.charges[i];
        c.text(ch.label, pad, y, 12.5f, a(ch.accent ? kBar : kCardMuted), false);
        c.text(ch.amount, W - pad, y, 12.5f, a(ch.accent ? kBar : kCardText), true);
        y += line;
    }
    c.text("Estimated fare", pad, totalTop + 10, 13, a(kCardMuted), false);
    c.text(r.total, W - pad, totalTop + 2, 24, a(kCardText), true, true);
    // The keys to press: accept in a pink pill, decline in a grey one beside it. As it closes, one pill over the whole
    // width: a cyan "✓ Accepted" or a grey "Declined".
    const auto button = [&](const std::string& label, float x, float w, unsigned from, unsigned to, unsigned ink, float pop = 0) {
        const float gw = 12 * pop, gh = 5 * pop;  // POP 0..1: a little larger all round
        rounded(c, x - gw / 2, pillTop - gh / 2, w + gw, pill + gh, a(from), a(to), (pill + gh) / 2);
        const float room = w - 24, full = c.width(label, 15), size = (full > room ? 15 * room / full : 15) * (1 + 0.16f * pop);  // long key names (Numpad0) shrink
        c.text(label, x + (w - c.width(label, size)) / 2, pillTop + pill / 2 - Card::kCap * size / 2, size, a(ink), false, true);
    };
    constexpr unsigned kGrey = 0xFFFFFF24, kGreyEnd = 0xFFFFFF1A;
    if (r.accepted) button("\xE2\x9C\x93  Accepted", pad, bw, kCardCyan, 0x3FC4D6FF, 0x161D36FF, bump(through(r.closedMs, 0, 280)));
    else if (r.declined) button("Declined", pad, bw, kGrey, kGreyEnd, kCardText);
    else {
        const bool both = !r.key.empty() && !r.declineKey.empty();
        constexpr float gap = 8;
        const float w = both ? (bw - gap) / 2 : bw;
        if (!r.key.empty()) button("Press " + r.key + " to accept", pad, w, kBar, 0xE0397FFF, kCardText);
        if (!r.declineKey.empty()) button("Press " + r.declineKey + " to decline", W - pad - w, w, kGrey, kGreyEnd, kCardText);
    }
    return shown;
}

float bonusPanel(const BonusPanel& b, float top) {
    Card c;
    c.y0 += top * c.k;
    constexpr float W = 360, H = 76, pad = 15, tile = 46;
    const float t = static_cast<float>(b.ms);
    glass(c, W, H);
    // The trophy tile, pink to violet.
    const float ty = (H - tile) / 2;
    rounded(c, pad, ty, tile, tile, kBar, 0xC06CF0FF, 13);
    if (!game::drawIcon(game::Icon::BonusTrophy, (c.x0 + (pad + 10) * c.k) / c.s.w, (c.y0 + (ty + 10) * c.k) / c.s.h,
                        26 * c.k / c.s.w, 26 * c.k / c.s.h))
        c.text("$", pad + 15, ty + 14, 20, kCardText, false, true);
    // The bonus: counts up from $0 (0.25 to 0.95 s, easing out), then lands with a pop, cyan turning pink.
    const float count = std::clamp((t - 250) / 700, 0.0f, 1.0f), eased = 1 - (1 - count) * (1 - count) * (1 - count);
    const long long shown = count >= 1 ? b.dollars : static_cast<long long>(std::lround(static_cast<double>(b.dollars) * eased));
    const float land = std::clamp((t - 950) / 320, 0.0f, 1.0f);
    const float pop = 1 + 0.16f * std::sin(land * 3.1416f), size = 26 * pop;
    const unsigned ink = mixed(kCardCyan, kBar, land);
    const std::string amount = "+" + hud::money(shown);
    const float amountMid = 30;
    c.text(amount, W - pad, amountMid - Card::kCap * size / 2, size, ink, true, true);
    c.text("to BuckMe", W - pad, 52, 11.5f, kCardMuted, true);
    // What was earned.
    const float tx = pad + tile + 14, room = W - pad - c.width("+" + hud::money(b.dollars), 26) - 12 - tx;
    c.text("BONUS EARNED", tx, 20, 11, kBar, false, true);
    c.text(c.fit(b.title, 17, room), tx, 39, 17, kCardText, false, true);
    return H;
}

float ratingPanel(const RatingPanel& r, float top) {
    Card c;
    c.y0 += top * c.k;
    constexpr float W = 360, pad = 15, head = 36;
    constexpr float starsTop = head + 14, star = 22, starGap = 5, reviewTop = starsTop + star + 12, review = 15;
    constexpr float gridTop = reviewTop + 26, cell = 34, colGap = 16, tileTop = gridTop + 3 * cell + 4, tile = 50;
    constexpr float H = tileTop + tile + pad;
    // It eases open like the request panel, the words last. Then, one after another: the stars, the points with the
    // bars, the tip.
    constexpr float kOpen = 400, kHalf = 80, kLand = 160, kGrow = 460, kStagger = 40;
    const float open = through(r.ms, 0, kOpen), shown = std::max(1.0f, H * smooth(open));
    const float starsDone = kOpen + kHalf * static_cast<float>(2 * r.stars - 1) + kLand;
    const float tipAt = starsDone + kGrow + 5 * kStagger, tipLands = tipAt + 500;
    glass(c, W, shown);
    const float alpha = std::clamp((open - 0.8f) / 0.2f, 0.0f, 1.0f);
    if (alpha <= 0.01f) return shown;
    const auto a = [&](unsigned rgba) { return faded(rgba, alpha); };
    // Title: "Ryde rating", and the trip's duration at the right (labelled, not to be taken for the clock).
    c.text("Ryde rating", pad, head / 2 - Card::kCap * 15 / 2 + 2, 15, a(kCardText), false, true);
    c.text(r.tripDuration, W - pad, head / 2 - Card::kCap * 12.5f / 2, 12.5f, a(kCardText), true);
    c.text("Trip duration", W - pad - c.width(r.tripDuration, 12.5f) - 6, head / 2 - Card::kCap * 12.5f / 2, 12.5f,
           a(kCardMuted), true);
    // Stars: lit in pink, the rest dimmed (a pink "*" if the icon can't be drawn). Each lit one comes in by halves, the
    // left (the half-star picture) growing into place, the right with a small pop; five of them glint once, in a wave.
    for (int i = 0; i < 5; i++) {
        const float x = pad + static_cast<float>(i) * (star + starGap);
        const auto picture = [&](game::Icon icon, float scale, float opacity) {
            if (opacity <= 0) return true;
            const float size = star * scale, off = (star - size) / 2;
            return game::drawIcon(icon, (c.x0 + (x + off) * c.k) / c.s.w, (c.y0 + (starsTop + off) * c.k) / c.s.h, size * c.k / c.s.w,
                                  size * c.k / c.s.h, opacity * alpha);
        };
        const float at = kOpen + 2 * kHalf * static_cast<float>(i);
        const float left = i < r.stars ? easeOut(through(r.ms, at, kLand)) : 0, right = i < r.stars ? through(r.ms, at + kHalf, kLand) : 0;
        const float glint = r.stars == 5 ? through(r.ms, starsDone + 60 * static_cast<float>(i), 300) : 0;
        const float scale = 1 + 0.2f * bump(right) + 0.12f * bump(glint);
        bool drawn = picture(game::Icon::Star, 1, 0.25f * (1 - left));
        if (right < 1) drawn = picture(game::Icon::StarHalf, right > 0 ? scale : 0.5f + 0.5f * left, left) && drawn;
        drawn = picture(game::Icon::Star, scale, right) && drawn;
        if (!drawn) c.text("*", x + 4, starsTop + 2, 22, a(right > 0 ? kBar : kTrack), false, true);
        if (glint > 0 && glint < 1) {  // a glint at its upper right: a point of light with thin rays, there and gone
            const float len = 15 * bump(glint), core = 3.4f * bump(glint), cx = x + star * 0.78f, cy = starsTop + star * 0.22f;
            const unsigned light = faded(0xFFFFFFFF, bump(glint));
            const unsigned ray = faded(light, 0.55f);
            rounded(c, cx - len / 2, cy - 0.45f, len, 0.9f, ray, ray, 0.45f);
            rounded(c, cx - 0.45f, cy - len / 2, 0.9f, len, ray, ray, 0.45f);
            rounded(c, cx - core / 2, cy - core / 2, core, core, light, light, core / 2);
        }
    }
    if (!r.from.empty())
        c.text("from " + r.from, W - pad, starsTop + star / 2 - Card::kCap * 12.5f / 2, 12.5f, a(kCardMuted), true);
    c.text("\"" + r.review + "\"", pad, reviewTop, review, a(kCardText), false);
    if (const float t = through(r.ms, starsDone, kGrow + 5 * kStagger); t > 0)
        c.text(counted(std::to_string(r.score), easeOut(t)) + " points", pad + 5 * star + 4 * starGap + 12,
               starsTop + star / 2 - Card::kCap * 12.5f / 2, 12.5f, faded(kCardText, std::min(1.0f, t * 4)), false);
    // The parts, two by two: label and figure over a bar.
    for (int i = 0; i < 6; i++) {
        const RatingPanel::Part& p = r.parts[i];
        const float colW = (W - 2 * pad - colGap) / 2;
        const float x = pad + static_cast<float>(i % 2) * (colW + colGap), y = gridTop + static_cast<float>(i / 2) * cell;
        const unsigned colour = brandColour(p.score);
        c.text(p.label, x, y, 12, a(kCardMuted), false);
        c.text(p.figure, x + colW, y, 12, a(p.score >= 0.9f ? kCardText : colour), true);
        const float barTop = y + 14;
        rounded(c, x, barTop, colW, 4, a(0xFFFFFF1A), a(0xFFFFFF1A), 2);
        const float full = std::clamp(p.score, 0.0f, 1.0f) * easeOut(through(r.ms, starsDone + kStagger * static_cast<float>(i), kGrow));
        if (full > 0.01f) rounded(c, x, barTop, colW * full, 4, colour, colour, std::min(2.0f, colW * full / 2));
    }
    // The tip, the whole width, in three sections: the amount, its share of the fare, how it was paid.
    const float tileW = W - 2 * pad, third = tileW / 3, labelTop = tileTop + 9, valueTop = tileTop + 25;
    rounded(c, pad, tileTop, tileW, tile, a(0xFFFFFF12), a(0xFFFFFF12), 12);
    c.text("Tip", pad + 10, labelTop, 11.5f, a(kCardMuted), false);
    const float count = through(r.ms, tipAt, tipLands - tipAt), land = through(r.ms, tipLands, 320);
    if (!r.tipped) {
        c.text(r.tip, pad + 10, valueTop, 19, a(kCardMuted), false, true);
    } else if (count > 0) {  // counts up, then lands with a pop, cyan turning white
        const float size = 19 * (1 + 0.18f * bump(land));
        c.text(counted(r.tip, easeOut(count)), pad + 10, valueTop + Card::kCap * (19 - size) / 2, size,
               faded(mixed(kCardCyan, kCardText, land), std::min(1.0f, count * 4)), false, true);
    }
    if (r.tipped) {
        for (int i = 1; i < 3; i++)  // hairlines between the sections
            c.box(pad + third * static_cast<float>(i), tileTop + 9, 1, tile - 18, a(kRule));
        c.text("Share of fare", pad + third + 10, labelTop, 11.5f, a(kCardMuted), false);
        c.text("Paid by", pad + 2 * third + 10, labelTop, 11.5f, a(kCardMuted), false);
        if (land > 0) {
            c.text(r.tipShare, pad + third + 10, valueTop, 16, faded(kCardText, land), false, true);
            c.text(r.tipPaidBy, pad + 2 * third + 10, valueTop, 16, faded(kCardText, land), false, true);
        }
    } else {
        c.text(r.tipNote, W - pad - 10, tileTop + tile / 2 - Card::kCap * 12.5f / 2, 12.5f, a(kCardMuted), true);
    }
    return shown;
}

// Star I (0..4) of a rating out of 5, to the nearest half: 2 full, 1 half, 0 empty (4.3 -> 4.5, 4.8 -> 5).
int starOf(float rating, int i) {
    const float r = std::round(rating * 2) / 2;
    return r >= static_cast<float>(i) + 1 ? 2 : r >= static_cast<float>(i) + 0.5f ? 1 : 0;
}

// A star of a rating at X, Y (fractions of the canvas), W x H: full, half (the half-star picture) or empty (the full
// star faint). False when the pictures can't be drawn.
bool drawStar(int kind, float x, float y, float w, float h) {
    if (kind == 1) return game::drawIcon(game::Icon::StarHalf, x, y, w, h);
    return game::drawIcon(game::Icon::Star, x, y, w, h, kind == 2 ? 1.0f : 0.25f);
}

// A rounded box on the current canvas (design units), or a plain one when this ViceHook can't round.
void rounded(const Card& c, float x, float y, float w, float h, unsigned from, unsigned to, float radius, float line) {
    if (c.dry) return;
    const float X = (c.x0 + x * c.k) / c.s.w, Y = (c.y0 + y * c.k) / c.s.h, Wd = w * c.k / c.s.w, Hd = h * c.k / c.s.h;
    if (game::drawRounded(X, Y, Wd, Hd, from, to, false, radius * c.k / c.s.h, line * c.k / c.s.h)) return;
    if (line <= 0) {
        c.box(x, y, w, h, from);
    } else {
        c.box(x, y, w, line, from);
        c.box(x, y + h - line, w, line, from);
        c.box(x, y + line, line, h - 2 * line, from);
        c.box(x + w - line, y + line, line, h - 2 * line, from);
    }
}

// The rating as it slides from the shift's start to its end, once the figures have counted up.
constexpr float kCountMs = 800, kSlideFrom = 950, kSlideMs = 700;
float slidRating(const AppCard::Summary& s) {
    return s.ratingBefore + (s.ratingAfter - s.ratingBefore) * smooth(through(s.ms, kSlideFrom, kSlideMs));
}

// The shift's summary on the phone, from Y (under the rating) to the bottom: "SHIFT SUMMARY" and the time online, the
// shift's earnings large, four tiles (fares, tips, rydes, distance), how the rating moved this shift (a pink banner
// with confetti when it went up, a quiet one when it held or fell; the five-star rydes), and how to go on.
void shiftSummary(const Card& c, const AppCard::Summary& s, float y) {
    constexpr float W = kPhoneW, pad = 32;
    y += 8;
    c.text("SHIFT SUMMARY", pad, y, 20, kBar, false, true);
    c.text(s.online + " online", W - pad, y, 20, kCardMuted, true);
    y += 40;
    const float count = easeOut(through(s.ms, 0, kCountMs));
    const std::string earned = counted(s.earned, count);
    c.text(earned, (W - c.width(earned, 64)) / 2, y, 64, kCardText, false, true);
    y += 64 * Card::kCap + 14;
    const std::string earnedLabel = "earned this shift";
    c.text(earnedLabel, (W - c.width(earnedLabel, 21)) / 2, y, 21, kCardMuted, false);
    y += 42;
    // Four tiles, two by two, smaller than the lifetime ones.
    const float gap = 14, tw = (W - 2 * pad - gap) / 2, th = 84;
    for (std::size_t i = 0; i < s.tiles.size() && i < 4; i++) {
        const float tx = pad + static_cast<float>(i % 2) * (tw + gap), ty = y + static_cast<float>(i / 2) * (th + gap);
        rounded(c, tx, ty, tw, th, 0xFFFFFF0F, 0xFFFFFF0A, 18);
        const std::string value = counted(s.tiles[i].second, count);
        float size = 30;
        while (size > 18 && c.width(s.tiles[i].second, size) > tw - 24) size -= 1;  // (the whole figure's size all along)
        c.text(value, tx + (tw - c.width(value, size)) / 2, ty + 20 + (30 - size) * Card::kCap / 2, size, kCardText, false, true);
        c.text(s.tiles[i].first, tx + (tw - c.width(s.tiles[i].first, 18)) / 2, ty + 58, 18, kCardMuted, false);
    }
    y += 2 * th + gap + 20;
    // The rating this shift.
    const float bh = 98;
    char from[8], to[8], delta[16];
    std::snprintf(from, sizeof from, "%.2f", s.ratingBefore);
    std::snprintf(to, sizeof to, "%.2f", slidRating(s));
    const float d = std::round((s.ratingAfter - s.ratingBefore) * 100) / 100;
    std::snprintf(delta, sizeof delta, "%+.2f", d);
    const bool rated = s.ratedThisShift > 0, up = rated && d > 0, down = rated && d < 0;
    if (up) {  // a pink banner, and confetti over its corners
        rounded(c, pad, y, W - 2 * pad, bh, 0xFF4E9BFF, 0xA8378FFF, 24);
        const float bits[][4] = {{pad + 14, -10, 10, 0}, {pad + 40, -18, 7, 1}, {pad + 70, -8, 8, 2},
                                 {W - pad - 20, -12, 10, 1}, {W - pad - 52, -20, 7, 3}, {W - pad - 86, -9, 8, 0},
                                 {pad + 6, bh - 2, 8, 3}, {W - pad - 10, bh - 4, 9, 2}};  // x, y from the banner's top, size, colour
        const unsigned colours[] = {0xFFD36EFF, kCardCyan, 0xFFFFFFFF, kBar};
        for (const auto& b : bits) {
            const unsigned colour = colours[static_cast<int>(b[3])];
            rounded(c, b[0], y + b[1], b[2], b[2], colour, colour, b[2] / 2);
        }
    } else {
        rounded(c, pad, y, W - 2 * pad, bh, 0xFFFFFF14, 0xFFFFFF0C, 24);
    }
    const unsigned main = kCardText, sub = up ? 0xFFFFFFD0 : kCardMuted;
    const std::string title = !rated ? "No rated rydes this shift" : up ? "Your rating went up!" : down ? "Your rating slipped" : "Rating held steady";
    c.text(title, pad + 22, y + 20, 23, main, false, true);
    std::string line = rated ? std::string(from) + "  to  " + to : std::string("Still ") + to;
    if (s.fiveStars > 0) line += "   \xC2\xB7   " + std::to_string(s.fiveStars) + " five-star ryde" + (s.fiveStars == 1 ? "" : "s");
    c.text(line, pad + 22, y + 60, 20, sub, false);
    if (const float in = through(s.ms, kSlideFrom + kSlideMs, 200); rated && d != 0 && in > 0) {  // the change in a chip at the right, once it has slid
        const float cw = c.width(delta, 24) + 28, ch = 40, cx = W - pad - 18 - cw, cy = y + 16;
        const unsigned chip = faded(up ? 0xFFFFFF33 : 0xFF5A5A30, in);
        rounded(c, cx, cy, cw, ch, chip, chip, ch / 2);
        c.text(delta, cx + 14, cy + ch / 2 - Card::kCap * 24 / 2, 24, faded(up ? kCardText : kCardWarning, in), false, true);
    }
    // Its time: a thin bar that runs down, then the app is back.
    y += bh + 30;
    const float barW = W - 2 * pad, left = std::clamp(s.left, 0.0f, 1.0f);
    rounded(c, pad, y, barW, 6, 0xFFFFFF1A, 0xFFFFFF1A, 3);
    if (left > 0.01f) rounded(c, pad, y, barW * left, 6, kBar, kBar, 3);
}

// A picture (tools/make-name-pill.py) that copies the game's own pill, as measured in a screenshot of it; text in a
// plain pill if it can't be drawn.
void phoneName(const std::string& name) {
    constexpr float picW = 226, h = 64, top = 853, size = 28, side = 24;
    if (game::drawIcon(game::Icon::NamePill, (kPhoneW - picW) / 2 / kPhoneW, top / kPhoneH, picW / kPhoneW, h / kPhoneH)) return;
    g_onPhone = true;
    {
        const Card c;
        const float text = c.width(name, size), w = text + 2 * side;
        rounded(c, (kPhoneW - w) / 2, top, w, h, 0x212126D1, 0x212126D1, h / 2);
        c.text(name, (kPhoneW - text) / 2, top + (h - Card::kCap * size) / 2, size, 0xFFFFFFFF, false);
    }
    g_onPhone = false;
}

// Home: the glow background (a picture), RYDEME and the game's weekday and
// time, the driver's round picture with its pink ring and a status dot, name and rating, where it is surging now, the Log On / Log Off pill,
// then the lifetime stats in a 2 x 2 grid of tiles.
void phoneScreen(const AppCard& app) {
    g_onPhone = true;
    const Card c;
    constexpr float W = kPhoneW, H = kPhoneH, pad = 32;
    if (!game::drawIcon(game::Icon::PhoneBackground, 0, 0, 1, 1)) c.box(0, 0, W, H, 0x161D36FF);
    // Header: the RydeMe logo (text if the picture can't be drawn), and the weekday and time.
    // The logo with its cyan ESCORT pill (assets/icons/phone_logo.png, 515 x 80, made by tools/make-phone-art.py).
    constexpr float logoH = 40, logoW = logoH * 515 / 80;
    if (!game::drawIcon(game::Icon::PhoneLogo, pad / W, (73 - logoH / 2) / H, logoW / W, logoH / H))
        c.text("rydeme Escort", pad, 62, 30, kBar, false, true);
    if (app.page >= 2 && app.page <= 4) {  // onboarding: a "New" pill
        const std::string state = "New";
        const float pillH = 46, pillW = c.width(state, 22) + 54, pillX = W - pad - pillW, pillY = 50;
        rounded(c, pillX, pillY, pillW, pillH, 0xB3BAD226, 0xB3BAD226, pillH / 2);
        rounded(c, pillX + 18, pillY + pillH / 2 - 6, 12, 12, kCardMuted, kCardMuted, 6);
        c.text(state, pillX + 38, pillY + pillH / 2 - Card::kCap * 22 / 2, 22, kCardMuted, false, true);
    } else {  // the game's weekday and time, right-aligned on the logo's middle line
        constexpr float size = 20, top = 73 - Card::kCap * size / 2;
        const float timeX = W - pad - c.width(app.time, size);
        c.text(app.time, timeX, top, size, kCardText, false, true);
        c.text(app.day, timeX - 8 - c.width(app.day, size), top, size, kCardMuted, false);
    }
    if (app.page == 1) {
        statsPage(c, app);
        g_onPhone = false;
        return;
    }
    if (app.page == 5) {
        earningsPage(c, app);
        g_onPhone = false;
        return;
    }
    if (app.page == 6) {
        mailPage(c, app);
        g_onPhone = false;
        return;
    }
    if (app.page == 7) {
        settingsPage(c, app);
        g_onPhone = false;
        return;
    }
    if (app.page >= 8) {
        if (app.page == 8) ratingsPage(c, app);
        else if (app.page == 9) historyPage(c, app);
        else receiptPage(c, app);
        g_onPhone = false;
        return;
    }
    if (app.page >= 2) {
        onboarding(c, app);
        g_onPhone = false;
        return;
    }
    if (app.tab != 0) {
        otherTab(c, app);
    } else {
        homeTab(c, app);
    }
    tabBar(c, app);
    g_onPhone = false;
}



// ---- Onboarding: three pages the first time a new escort opens the app ----------------------------

namespace {
int g_agreementMax = 0;

std::vector<std::string> wrap(const Card& c, const std::string& text, float size, float width) {
    std::vector<std::string> lines;
    std::string line, word;
    for (std::size_t i = 0; i <= text.size(); i++) {
        if (i < text.size() && text[i] != ' ') {
            word += text[i];
            continue;
        }
        const std::string next = line.empty() ? word : line + " " + word;
        if (!line.empty() && c.width(next, size) > width) {
            lines.push_back(line);
            line = word;
        } else {
            line = next;
        }
        word.clear();
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

void centred(const Card& c, const std::string& t, float y, float size, unsigned rgba, bool bold = false) {
    c.text(t, (kPhoneW - c.width(t, size)) / 2, y, size, rgba, false, bold);
}

// The pink pill button, BH tall at Y; dimmed when not ready, a cyan ring when RING.
void pinkButton(const Card& c, const std::string& label, float y, bool ready, bool ring, float size = 38) {
    constexpr float pad = 32, bh = 100;
    const float bw = kPhoneW - 2 * pad;
    if (ring) rounded(c, pad - 7, y - 7, bw + 14, bh + 14, kCardCyan, kCardCyan, (bh + 14) / 2, 3);
    const unsigned top = ready ? kBar : faded(kBar, 0.3f), bottom = ready ? 0xE0397FFF : faded(kBar, 0.3f);
    rounded(c, pad, y, bw, bh, top, bottom, bh / 2);
    c.text(label, (kPhoneW - c.width(label, size)) / 2, y + bh / 2 - Card::kCap * size / 2, size,
           ready ? kCardText : faded(kCardText, 0.45f), false, true);
}

// A small pseudo-random number in 0..1 from an index (the confetti's own, the same each frame).
float hash01(unsigned i) {
    i = (i ^ 61u) ^ (i >> 16);
    i *= 9u;
    i ^= i >> 4;
    i *= 0x27D4EB2Du;
    i ^= i >> 15;
    return static_cast<float>(i & 0xFFFF) / 65535.0f;
}

// Confetti falling down the whole screen, behind the words: ribbons that flip (their width follows a cosine) and
// dots, swaying as they fall, a burst at first that settles to a steady drizzle.
void confetti(const Card& c, std::uint64_t ms) {
    static const unsigned kColours[] = {0xFF4E9BE6, 0x5FE0EEE6, 0xC06CF0E6, 0xFFD166E6, 0xFFFFFFD0};
    const float t = static_cast<float>(ms) / 1000.0f;
    for (unsigned i = 0; i < 46; i++) {
        const float speed = 70 + 110 * hash01(i * 7 + 1);                  // px a second
        const float start = -40 - 1100 * hash01(i * 7 + 2);                // where it starts, above the screen
        const float burst = 380 * std::exp(-t * 1.6f) * hash01(i * 7 + 6);  // the first second: a quicker fall
        float y = start + speed * t + burst * t;
        y = std::fmod(y + 40, kPhoneH + 80);                                 // round again from the top
        if (y < 0) y += kPhoneH + 80;
        y -= 40;
        if (y < 112) continue;  // under the header: the logo and the pill stay clear
        const float sway = 18 * std::sin(t * (1.2f + hash01(i * 7 + 3)) + 6.28f * hash01(i * 7 + 4));
        const float x = 12 + (kPhoneW - 24) * hash01(i * 7 + 5) + sway;
        const unsigned colour = kColours[i % 5];
        if (i % 3 == 0) {  // a dot
            rounded(c, x, y, 9, 9, colour, colour, 4.5f);
        } else {           // a ribbon, flipping
            const float flip = std::fabs(std::cos(t * (3 + 3 * hash01(i * 7 + 6)) + 6.28f * hash01(i)));
            const float w = 2 + 10 * flip;
            rounded(c, x + (12 - w) / 2, y, w, 20, colour, colour, std::min(3.0f, w / 2));
        }
    }
}

// Page 1: confetti, the escort's picture, "you're officially an Escort", Let's ryde.
void welcomePage(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32;
    confetti(c, app.onboardMs);
    constexpr float face = 190, faceTop = 140;
    if (!game::drawIcon(app.avatar, (W - face) / 2 / W, faceTop / kPhoneH, face / W, face / kPhoneH))
        rounded(c, (W - face) / 2, faceTop, face, face, kBar, kBar, face / 2);
    const std::string congrats = "C O N G R A T U L A T I O N S";
    centred(c, congrats, 364, 20, kCardCyan, true);
    const std::string who = app.firstName.empty() ? "You're" : app.firstName + ", you're";
    centred(c, who, 412, 50, kCardText, true);
    centred(c, "officially an", 470, 50, kCardText, true);
    centred(c, "Escort.", 528, 50, kBar, true);
    float y = 620;
    for (const std::string& l : wrap(c, "Leonida's favourite way to get a stranger from A to B. And, if the tip is right, C.", 23, W - 2 * pad - 20)) {
        centred(c, l, y, 23, 0xD7DBEAFF);
        y += 34;
    }
    pinkButton(c, "Let's ryde", 800, true, true);  // highlighted: the page's one choice
    centred(c, "RydeMe Escort is a transportation service.", 932, 16, 0x8C93ADFF);
    centred(c, "What you do with the rest of the night is your business.", 956, 16, 0x8C93ADFF);
}

// Page 2: a checklist whose boxes tick themselves one by one; I'm ready once all four are.
void checklistPage(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32;
    c.text("Fresh meat,", pad, 150, 44, kCardText, false, true);
    c.text("fresh start.", pad, 204, 44, kBar, false, true);
    float y = 280;
    for (const std::string& l : wrap(c, "Every great escort started exactly where you are: clueless, hopeful, and parked illegally.", 21, W - 2 * pad)) {
        c.text(l, pad, y, 21, 0xD7DBEAFF, false);
        y += 31;
    }
    struct Item {
        const char* title;
        const char* note;
    };
    static const Item kItems[] = {
        {"A car with a roomy back seat", "Three passengers. Use your imagination for something else."},
        {"Hands at ten and two", "Where they belong. Ratings depend on it."},
        {"Never ask what's in the bag", "Or why it's moving."},
        {"Finish what you start", "Ditch a ryde halfway and it counts against you."},
    };
    const float listTop = 400, rowH = 104;
    rounded(c, pad, listTop, W - 2 * pad, rowH * 4 + 12, 0xFFFFFF10, 0xFFFFFF0A, 22);
    for (int i = 0; i < 4; i++) {
        const float ry = listTop + 12 + static_cast<float>(i) * rowH;
        const float at = 700.0f + 650.0f * static_cast<float>(i);  // when this one ticks (ms into the page)
        const float k = std::clamp((static_cast<float>(app.onboardMs) - at) / 350.0f, 0.0f, 1.0f);
        const float e = k * k * (3 - 2 * k);
        const float bx = pad + 22, by = ry + 12, bs = 34;
        rounded(c, bx, by, bs, bs, kCardCyan, kCardCyan, 10, 3);  // the empty box
        if (e > 0) {
            const unsigned fill = (kCardCyan & 0xFFFFFF00u) | static_cast<unsigned>(255 * e);
            rounded(c, bx, by, bs, bs, fill, fill, 10);
            const float pop = 1 + 0.25f * std::sin(e * 3.1416f);  // a little pop as it ticks
            const float cs = 28 * pop;
            c.text("\xE2\x9C\x93", bx + (bs - c.width("\xE2\x9C\x93", cs)) / 2, by + bs / 2 - Card::kCap * cs / 2, cs,
                   (0x161D3600u) | static_cast<unsigned>(255 * e), false, true);  // ✓
        }
        const unsigned titleColour = e > 0.5f ? kCardText : 0xC9CEDFFF;
        c.text(kItems[i].title, bx + bs + 20, ry + 14, 22, titleColour, false, e > 0.5f);
        float ny = ry + 46;
        for (const std::string& l : wrap(c, kItems[i].note, 17, W - 2 * pad - 22 - bs - 20 - 18)) {
            c.text(l, bx + bs + 20, ny, 17, 0x8C93ADFF, false);
            ny += 23;
        }
    }
    pinkButton(c, "I'm ready", 860, app.onboardMs >= kChecklistDoneMs, app.onboardMs >= kChecklistDoneMs);
}

// The partner agreement: a long one, every clause an eye-roll at real terms and conditions.
const char* const kAgreement[] = {
    "#RydeMe Escort Partner Agreement",
    "~Abridged, out of pity. Last updated: whenever we felt like it.",
    "1. You are an independent contractor. That means no benefits, no sick days and a whole lot of personal responsibility.",
    "2. RydeMe takes a cut of everything. Yes, everything.",
    "3. What happens in the back seat stays in the back seat, except the 1-star review.",
    "4. Tips are between you, the Ryder and their conscience. Mostly their conscience.",
    "5. Ditching a Ryder halfway counts as a cancellation and a lifelong grudge.",
    "6. Hands stay at ten and two at all times. Ryders who want something else can call a different service.",
    "7. Surge pricing is not price gouging. It is \"dynamic demand appreciation\".",
    "8. RydeMe may change these terms at any time, for any reason, including boredom.",
    "9. Your rating is calculated by a proprietary algorithm we call \"vibes\".",
    "10. Ryders may vomit, cry, sing or propose. None of these releases you from finishing the ryde.",
    "11. You consent to being called \"my guy\", \"boss\" and \"hey, you\" by total strangers.",
    "12. RydeMe is not responsible for anything said, done or left in your vehicle. Especially left.",
    "13. If a Ryder says \"follow that car\", you may. RydeMe does not reimburse bail.",
    "14. A five-star ryde is smooth, punctual and discreet. Like a good alibi.",
    "15. Unlimited earnings are limited by time, gas, traffic and the heat death of the universe.",
    "16. Your data is safe with us, and with our 1,400 trusted partners.",
    "17. Name-dropping RydeMe to impress anyone at a party is prohibited. It won't work anyway.",
    "18. \"Getting in\" and \"getting out\" refer to vehicles. Get your mind out of the gutter. Then put it back: Ryders tip better that way.",
    "19. Disputes are settled by binding arbitration in a strip mall in Leonida, by whoever is still awake.",
    "20. Escorts must be at least 18, and at most \"pretty tired\".",
    "21. You hereby waive the right to waive anything.",
    "22. If any part of this agreement is found unenforceable, the rest of it will try harder.",
    "23. By reading this far you have shown more commitment than 99% of our partners. That is not a compliment.",
    "24. These terms are governed by the laws of the State of Leonida, such as they are.",
    "~Thank you for scrolling. Nobody has ever done that before.",
};

struct AgreementLine {
    std::string text;
    float size;
    unsigned colour;
    bool bold;
    float gapBefore;
};

// Page 3: the agreement, a line at a time with Up / Down; I agree once scrolled to the end.
void agreementPage(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32;
    c.text("One last thing before", pad, 146, 30, kCardText, false, true);
    c.text("we get intimate.", pad, 186, 30, kCardText, false, true);
    // Every clause wrapped into lines (measured each draw: cheap, and right for the game's font).
    const float boxTop = 244, boxH = 500, inner = W - 2 * pad - 52;
    std::vector<AgreementLine> lines;
    for (const char* clause : kAgreement) {
        std::string t = clause;
        const bool title = t[0] == '#', note = t[0] == '~';
        if (title || note) t.erase(0, 1);
        const float size = title ? 21 : note ? 17 : 19;
        const unsigned colour = title ? kCardText : note ? 0x8C93ADFF : 0xC9CEDFFF;
        bool first = true;
        for (const std::string& l : wrap(c, t, size, inner)) {
            lines.push_back({l, size, colour, title, first && !lines.empty() ? 12.0f : 0.0f});
            first = false;
        }
    }
    const float lineH = 28;
    const auto height = [&](std::size_t i) { return lineH + lines[i].gapBefore; };
    // How many fit from each start: the most the first line can be is where the last line just fits.
    const float viewH = boxH - 44;
    int most = 0;
    {
        float h = 0;
        int i = static_cast<int>(lines.size()) - 1;
        for (; i >= 0; i--) {
            h += height(static_cast<std::size_t>(i));
            if (h > viewH) break;
        }
        most = std::max(0, i + 1);
    }
    g_agreementMax = most;
    const int top = std::clamp(app.agreementTop, 0, most);
    const bool atEnd = top >= most;
    rounded(c, pad, boxTop, W - 2 * pad, boxH, 0xFFFFFF10, 0xFFFFFF0A, 22);
    float y = boxTop + 26;
    for (int i = top; i < static_cast<int>(lines.size()); i++) {
        const AgreementLine& l = lines[static_cast<std::size_t>(i)];
        if (i > top) y += l.gapBefore;
        if (y + lineH > boxTop + 26 + viewH + 1) break;
        // The last two lines shown fade, while there is more below.
        float fade = 1;
        if (!atEnd) fade = std::clamp((boxTop + 26 + viewH - y) / (2.2f * lineH), 0.15f, 1.0f);
        const unsigned colour = (l.colour & 0xFFFFFF00u) | static_cast<unsigned>(static_cast<float>(l.colour & 0xFF) * fade);
        c.text(l.text, pad + 24, y, l.size, colour, false, l.bold);
        y += lineH;
    }
    if (most > 0) {  // where in it: a thin bar at the box's right edge
        const float trackTop = boxTop + 20, trackH = boxH - 40;
        const float barH = std::max(36.0f, trackH * viewH / (viewH + static_cast<float>(most) * lineH));
        const float barY = trackTop + (trackH - barH) * static_cast<float>(top) / static_cast<float>(most);
        rounded(c, W - pad - 14, trackTop, 4, trackH, 0xFFFFFF14, 0xFFFFFF14, 2);
        rounded(c, W - pad - 14, barY, 4, barH, kCardCyan, kCardCyan, 2);
    }
    if (!atEnd) centred(c, "Scroll down: it's legally binding", boxTop + boxH + 20, 18, kCardCyan);
    pinkButton(c, atEnd ? "I agree (didn't read)" : "I agree", 800, atEnd, atEnd, atEnd ? 34 : 38);
    centred(c, "Welcome to the gig economy" + std::string(app.firstName.empty() ? "." : ", " + app.firstName + "."), 934, 16, 0x8C93ADFF);
    centred(c, "You'll love it here. Legally, you have to.", 958, 16, 0x8C93ADFF);
}
}  // namespace

int agreementScrollMax() { return g_agreementMax; }

int g_mailMax = 0;
int mailScrollMax() { return g_mailMax; }

// An open email (page 6): the subject, who sent it, and the text in a card, a line at a time with Up / Down when it is
// longer than the card.
void mailPage(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32, size = 19, lineH = 27, paraGap = 14;
    g_mailMax = 0;
    if (app.mails.empty()) return;
    const AppCard::Mail& m = app.mails.front();
    c.text("\xE2\x80\xB9", pad, 144, 34, kBar, false, true);  // ‹
    c.text("Inbox", pad + 22, 146, 24, kCardMuted, false, true);
    float y = 196;
    std::vector<std::string> subject = wrap(c, m.subject, 26, W - 2 * pad - 10);
    if (subject.size() > 2) subject.resize(2), subject[1] = c.fit(subject[1] + " ...", 26, W - 2 * pad - 10);
    for (const std::string& l : subject) {
        c.text(l, pad, y, 26, kCardText, false, true);
        y += 34;
    }
    y += 10;
    senderBadge(c, m.from, pad, y, 48, true);
    c.text(c.fit(m.from, 19, W - 2 * pad - 62), pad + 62, y + 6, 19, kCardText, false, true);
    c.text(app.firstName.empty() ? m.when : "to " + app.firstName + " \xC2\xB7 " + m.when, pad + 62, y + 32, 16, 0x8C93ADFF, false);
    const float boxTop = y + 68, boxMost = 940 - boxTop, inner = W - 2 * pad - 56;

    struct Line {
        std::string label, text;  // LABEL stands out, the rest follows it
        float size, gap;
        unsigned colour, labelColour;
        bool bold;
    };
    std::vector<Line> lines;
    float gap = 0;
    for (std::size_t at = 0; at <= m.body.size();) {
        std::size_t end = m.body.find('\n', at);
        if (end == std::string::npos) end = m.body.size();
        std::string t = m.body.substr(at, end - at);
        at = end + 1;
        if (t.empty()) {  // between paragraphs
            gap = lines.empty() ? 0 : paraGap;
            continue;
        }
        const char mark = t[0];
        const bool heading = mark == '#', labelled = mark == '+' || mark == '-';
        if (heading || labelled) t.erase(0, 1);
        const std::size_t colon = labelled ? t.find(':') : std::string::npos;
        const float ts = heading ? 16 : size;
        bool first = true;
        for (const std::string& l : wrap(c, t, ts, inner)) {
            Line line{"", l, ts, first ? gap + (heading && !lines.empty() ? 8 : 0) : 0, heading ? kBar : 0xC9CEDFFF, mark == '+' ? kCardCyan : kBar, heading};
            if (first && colon != std::string::npos && colon < l.size()) line.label = l.substr(0, colon + 1), line.text = l.substr(colon + 1);
            lines.push_back(line);
            first = false;
        }
        gap = 0;
    }
    const auto height = [&](std::size_t i) { return lineH + lines[i].gap; };
    float whole = 0;
    for (std::size_t i = 0; i < lines.size(); i++) whole += height(i);
    const float boxH = std::min(boxMost, whole + 44), viewH = boxH - 44;
    if (whole > viewH + 1) {  // the most the first line can be: where the last one just fits
        float h = 0;
        int i = static_cast<int>(lines.size()) - 1;
        for (; i >= 0; i--) {
            h += height(static_cast<std::size_t>(i));
            if (h > viewH) break;
        }
        g_mailMax = std::max(0, i + 1);
    }
    const int top = std::clamp(app.mailTop, 0, g_mailMax);
    const bool atEnd = top >= g_mailMax;
    rounded(c, pad, boxTop, W - 2 * pad, boxH, 0xFFFFFF10, 0xFFFFFF0A, 22);
    float ly = boxTop + 26;
    for (int i = top; i < static_cast<int>(lines.size()); i++) {
        const Line& l = lines[static_cast<std::size_t>(i)];
        if (i > top) ly += l.gap;
        if (ly + lineH > boxTop + 26 + viewH + 1) break;
        float fade = 1;  // the last lines shown fade, while there is more below
        if (!atEnd) fade = std::clamp((boxTop + 26 + viewH - ly) / (2.2f * lineH), 0.15f, 1.0f);
        float x = pad + 24;
        if (!l.label.empty()) {
            c.text(l.label, x, ly, l.size, faded(l.labelColour, fade), false, true);
            x += c.width(l.label, l.size) + 2;
        }
        const std::size_t from = l.label.empty() ? 0 : l.text.find_first_not_of(' ');
        if (from != std::string::npos) c.text(l.text.substr(from), x + (l.label.empty() ? 0 : 5), ly, l.size, faded(l.colour, fade), false, l.bold);
        ly += lineH;
    }
    if (g_mailMax > 0) {
        const float trackTop = boxTop + 20, trackH = boxH - 40;
        const float barH = std::max(36.0f, trackH * viewH / whole);
        const float barY = trackTop + (trackH - barH) * static_cast<float>(top) / static_cast<float>(g_mailMax);
        rounded(c, W - pad - 14, trackTop, 4, trackH, 0xFFFFFF14, 0xFFFFFF14, 2);
        rounded(c, W - pad - 14, barY, 4, barH, kCardCyan, kCardCyan, 2);
        if (!atEnd) centred(c, "Up / Down to scroll", 966, 17, kCardCyan);
    }
}

void onboarding(const Card& c, const AppCard& app) {
    if (app.page == 2) welcomePage(c, app);
    else if (app.page == 3) checklistPage(c, app);
    else agreementPage(c, app);
}

// The tab bar along the bottom: Home, Hot Zones, Promotions, Inbox, Me; Left / Right move
// between them. The open one pink, the rest grey.
void tabBar(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, top = 918, cellW = W / 5;
    c.box(0, top, W, kPhoneH - top, 0x0C1022E0);
    c.box(0, top, W, 1, 0xFFFFFF14);
    static const char* const kNames[5] = {"Home", "Hot Zones", "Promotions", "Inbox", "Me"};
    static const game::Icon kOn[5] = {game::Icon::TabHomeOn, game::Icon::TabHotZonesOn, game::Icon::TabPromotionsOn,
                                      game::Icon::TabInboxOn, game::Icon::TabMeOn};
    static const game::Icon kOff[5] = {game::Icon::TabHomeOff, game::Icon::TabHotZonesOff, game::Icon::TabPromotionsOff,
                                       game::Icon::TabInboxOff, game::Icon::TabMeOff};
    for (int i = 0; i < 5; i++) {
        const bool on = i == app.tab;
        const float cx = cellW * (static_cast<float>(i) + 0.5f), size = 34;
        if (!game::drawIcon(on ? kOn[i] : kOff[i], (cx - size / 2) / W, (top + 20) / kPhoneH, size / W, size / kPhoneH))
            rounded(c, cx - 6, top + 31, 12, 12, on ? kBar : kCardMuted, on ? kBar : kCardMuted, 6);
        if (i == 3 && app.unread > 0) {  // the unread emails, on the envelope's corner
            const std::string n = app.unread > 9 ? "9+" : std::to_string(app.unread);
            const float bw = std::max(22.0f, c.width(n, 14) + 12);
            rounded(c, cx + 6, top + 10, bw, 22, kBar, kBar, 11);
            c.text(n, cx + 6 + (bw - c.width(n, 14)) / 2, top + 21 - Card::kCap * 14 / 2, 14, kCardText, false, true);
        }
        c.text(kNames[i], cx - c.width(kNames[i], 15) / 2, top + 66, 15, on ? kBar : 0x8C93ADFF, false, on);
    }
}

// Home (with "Tonight" while online): the escort and their rank, the Log On / Off button, a
// weather alert when there is one, and the hot zones taking turns on one card.
void homeTab(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32;
    // The escort: picture, name, stars, rating and rank.
    constexpr float face = 84, faceTop = 124;
    if (!game::drawIcon(app.avatar, pad / W, faceTop / kPhoneH, face / W, face / kPhoneH))
        rounded(c, pad, faceTop, face, face, kBar, kBar, face / 2);
    {  // the status dot on the picture's lower right edge, in a dark rim: cyan online, a hollow grey ring offline
        constexpr float dot = 20, rim = 4, dx = pad + face - dot - 2, dy = faceTop + face - dot - 2;
        rounded(c, dx - rim, dy - rim, dot + 2 * rim, dot + 2 * rim, 0x161D36FF, 0x161D36FF, dot / 2 + rim);
        if (app.online) rounded(c, dx, dy, dot, dot, kCardCyan, kCardCyan, dot / 2);
        else rounded(c, dx, dy, dot, dot, kCardMuted, kCardMuted, dot / 2, 4);
    }
    const float tx = pad + face + 20;
    const std::string name = app.character.empty() ? "RydeMe Escort" : app.character;
    c.text(c.fit(name, 30, W - pad - tx), tx, 132, 30, kCardText, false, true);
    {  // the stars and the rating, then the rank under them
        const float star = 19, gap = 2;
        const float rating = app.summary.shown ? slidRating(app.summary) : app.rating;
        float x = tx;
        for (int s = 0; s < 5; s++) {
            const int kind = starOf(rating, s);
            if (!drawStar(kind, x / W, (174 - star / 2 + 2) / kPhoneH, star / W, star / kPhoneH))
                c.text("*", x + 4, 167, 19, kind ? kBar : kCardMuted, false, true);
            x += star + gap;
        }
        char number[8];
        std::snprintf(number, sizeof number, "%.2f", rating);
        c.text(number, x + 6, 167, 19, kCardText, false, true);
        if (!app.rank.empty()) {
            const float room = W - pad - tx - (app.rankDelta ? 48 : 0);
            const std::string shown = c.fit(app.rank, 18, room);
            c.text(shown, tx, 198, 18, 0x8C93ADFF, false);
            if (app.rankDelta) {
                const std::string d = (app.rankDelta > 0 ? "\xE2\x96\xB2" : "\xE2\x96\xBC") + std::to_string(std::abs(app.rankDelta));
                c.text(d, tx + c.width(shown, 18) + 8, 199, 15, app.rankDelta > 0 ? kCardCyan : 0xFF6B6BFF, false, true);  // ▲ up, ▼ down
            }
        }
    }
    float y = 240;
    if (app.summary.shown) {  // after logging off: the shift's summary, in place of everything else
        shiftSummary(c, app.summary, y - 8);
        return;
    }
    // Outside the service area: a card with the reason, in place of the button.
    if (!app.online && !app.outsideTitle.empty()) {
        const float cw = W - 2 * pad;
        const std::vector<std::string> lines = wrap(c, app.outsideLine, 21, cw - 48);
        const float ch = 34 + 34 + 30 * static_cast<float>(lines.size()) + 24;
        rounded(c, pad, y, cw, ch, 0xFFFFFF12, 0xFFFFFF0A, 26);
        rounded(c, pad, y, cw, ch, 0xFF4E9B88, 0xFF4E9B88, 26, 2);  // a thin pink edge
        float ty = y + 26, ts = 25;
        while (ts > 18 && c.width(app.outsideTitle, ts) > cw - 48) ts -= 0.5f;
        c.text(app.outsideTitle, (W - c.width(app.outsideTitle, ts)) / 2, ty + (25 - ts) * Card::kCap / 2, ts, kCardText, false, true);
        ty += 44;
        for (const std::string& l : lines) {
            c.text(l, (W - c.width(l, 21)) / 2, ty, 21, kCardMuted, false);
            ty += 30;
        }
        y += ch + 22;
    } else if (!app.button.empty()) {
        // The button: a filled pink pill to log on, a pink outline to log off; dimmed with the reason under it.
        const float bw = W - 2 * pad, bh = 88;
        if (app.focus == 1) rounded(c, pad - 7, y - 7, bw + 14, bh + 14, kCardCyan, kCardCyan, (bh + 14) / 2, 3);
        if (app.online) {
            rounded(c, pad, y, bw, bh, kBar, kBar, bh / 2, 4);
        } else {
            const unsigned fill = app.buttonDimmed ? faded(kBar, 0.3f) : kBar;
            rounded(c, pad, y, bw, bh, fill, app.buttonDimmed ? fill : 0xE0397FFF, bh / 2);
        }
        c.text(app.button, (W - c.width(app.button, 36)) / 2, y + bh / 2 - Card::kCap * 36 / 2, 36,
               app.buttonDimmed ? faded(kCardText, 0.45f) : kCardText, false, true);
        y += bh + 14;
        if (!app.hint.empty())
            for (const std::string& l : wrap(c, app.hint, 19, W - 2 * pad)) {
                c.text(l, (W - c.width(l, 19)) / 2, y + 4, 19, kCardMuted, false);
                y += 27;
            }
        y += 12;
    }
    // While online: tonight so far.
    if (app.online && !app.tonightMoney.empty()) {
        c.text("TONIGHT", pad, y, 14, 0x8C93ADFF, false, true);
        const float my = y + 26;
        c.text(app.tonightMoney, pad, my, 26, kCardText, false, true);
        float x = pad + c.width(app.tonightMoney, 26) + 10;
        const std::string rest = "\xC2\xB7 " + app.tonightLine;
        c.text(rest, x, my + 5, 17, kCardMuted, false);
        x += c.width(rest, 17) + 8;
        if (!app.tonightStars.empty()) c.text("\xC2\xB7 \xE2\x98\x85 " + app.tonightStars, x, my + 5, 17, kBar, false, true);  // · ★ 4.9
        y += 76;
    }
    // A notice (rain, a busy time): a cyan-edged card with its icon.
    if (!app.alertTitle.empty()) {
        const float ah = 78;
        rounded(c, pad, y, W - 2 * pad, ah, 0x5FE0EE1F, 0x5FE0EE1F, 20);
        rounded(c, pad, y, W - 2 * pad, ah, 0x5FE0EE73, 0x5FE0EE73, 20, 1.5f);
        if (!game::drawIcon(app.alertIcon, (pad + 20) / W, (y + 22) / kPhoneH, 34 / W, 34 / kPhoneH))
            rounded(c, pad + 26, y + 30, 18, 18, kCardCyan, kCardCyan, 9);
        c.text(c.fit(app.alertTitle, 19, W - 2 * pad - 90), pad + 70, y + 18, 19, kCardText, false, true);
        c.text(c.fit(app.alertLine, 16, W - 2 * pad - 90), pad + 70, y + 46, 16, kCardMuted, false);
        y += ah + 18;
    }
    // The hot zones, one at a time on a card: each shows 5 s, then fades out drifting left, and the next fades in from
    // the right (a short drift, so nothing leaves the card: the phone's layer has no clipping here).
    const float zh = 172, zw = W - 2 * pad;
    const bool on = app.focus == 2;
    if (on) rounded(c, pad, y, zw, zh, 0x5FE0EE1F, 0x5FE0EE1F, 22);
    else rounded(c, pad, y, zw, zh, 0xFFFFFF10, 0xFFFFFF0A, 22);
    if (app.zones.empty()) {
        c.text("HOT ZONES", pad + 22, y + 22, 14, kBar, false, true);
        c.text("No surge anywhere near.", pad + 22, y + 62, 24, kCardText, false, true);
        c.text("Everybody's sober and owns a car. Tragic.", pad + 22, y + 102, 17, kCardMuted, false);
    } else {
        const std::size_t n = app.zones.size();
        constexpr std::uint64_t kShow = 5000, kSlide = 400;
        const std::size_t at = static_cast<std::size_t>(app.clock / kShow) % n;
        const std::uint64_t into = app.clock % kShow;
        const auto zone = [&](std::size_t i, float dx, float alpha) {
            if (alpha <= 0.01f) return;
            const AppCard::Zone& z = app.zones[i];
            const float x = pad + 22 + dx;
            const auto a = [&](unsigned rgba) { return faded(rgba, alpha); };
            const float multW = c.width(z.multiplier, 40);
            c.text(c.fit(z.name, 32, zw - 44 - multW - 16 - 14), x, y + 58, 32, a(kCardText), false, true);
            const int dir = ((z.arrow % 8) + 8) % 8;
            if (!game::drawIcon(kArrows[dir], x / W, (y + 100) / kPhoneH, 20 / W, 20 / kPhoneH, alpha))
                c.text(kArrowText[dir], x, y + 103, 18, a(kCardCyan), false, true);
            c.text(z.distance, x + 28, y + 104, 18, a(kCardMuted), false);
            const float mx = pad + zw - 22 - multW + dx;  // the figures stay right-aligned to the card
            c.text(z.multiplier, mx, y + 56, 40, a(kBar), false, true);
            c.text("up to", pad + zw - 22 - c.width("up to", 15) + dx, y + 106, 15, a(0x8C93ADFF), false);
            const float bw = zw - 44 - 14;
            rounded(c, x, y + 142, bw, 6, a(0xFFFFFF14), a(0xFFFFFF14), 3);
            if (z.heat > 0) rounded(c, x, y + 142, std::max(6.0f, bw * std::min(1.0f, z.heat)), 6, a(0xC06CF0FF), a(kBar), 3);
        };
        if (n == 1 || into + kSlide < kShow) {
            zone(at, 0, 1);
        } else {
            // Out, then in (one after the other: two at once read as a smudge).
            const float t = static_cast<float>(into + kSlide - kShow) / kSlide;
            if (t < 0.5f) {
                const float e = t * 2;
                zone(at, -14 * e, 1 - e * e);
            } else {
                const float e = (t - 0.5f) * 2;
                zone((at + 1) % n, 14 * (1 - e), 1 - (1 - e) * (1 - e));
            }
        }
        c.text("HOT ZONE", pad + 22, y + 22, 14, kBar, false, true);
        if (n > 1) {  // which one: a dot each, the current one a pink dash, at the card's top right
            const std::size_t shown = into + kSlide / 2 >= kShow ? (at + 1) % n : at;
            float dx = W - pad - 22 - (22.0f + 8.0f * static_cast<float>(n - 1) + 6.0f * static_cast<float>(n - 1));
            for (std::size_t d = 0; d < n; d++) {
                const float dw = d == shown ? 22.0f : 8.0f;
                rounded(c, dx, y + 25, dw, 8, d == shown ? kBar : 0xB3BAD259, d == shown ? kBar : 0xB3BAD259, 4);
                dx += dw + 6;
            }
        }
    }
    if (on) rounded(c, pad, y, zw, zh, kCardCyan, kCardCyan, 22, 3);
    y += zh + 18;
    // The promotions, one at a time on a second card, taking turns half a beat after the hot zones.
    if (!app.promos.empty()) {
        const float ph = 160;
        const std::size_t n = app.promos.size();
        constexpr std::uint64_t kShow = 5000, kFade = 400;
        const std::uint64_t clock = app.clock + 2500;
        const std::size_t at = static_cast<std::size_t>(clock / kShow) % n;
        const std::uint64_t into = clock % kShow;
        promoBack(c, pad, y, zw, ph);
        if (n == 1 || into + kFade < kShow) {
            promoFace(c, app.promos[at], pad, y, zw, 0, 1);
        } else {
            const float t = static_cast<float>(into + kFade - kShow) / kFade;
            if (t < 0.5f) promoFace(c, app.promos[at], pad, y, zw, -14 * t * 2, 1 - 4 * t * t);
            else promoFace(c, app.promos[(at + 1) % n], pad, y, zw, 14 * (2 - 2 * t), 1 - (2 - 2 * t) * (2 - 2 * t));
        }
        if (n > 1) {
            const std::size_t shown = into + kFade / 2 >= kShow ? (at + 1) % n : at;
            float dx = W - pad - 22 - (22.0f + 14.0f * static_cast<float>(n - 1));
            for (std::size_t d = 0; d < n; d++) {
                const float dw = d == shown ? 22.0f : 8.0f;
                rounded(c, dx, y + 25, dw, 8, d == shown ? kBar : 0xB3BAD259, d == shown ? kBar : 0xB3BAD259, 4);
                dx += dw + 6;
            }
        }
        if (app.focus == 3) rounded(c, pad, y, zw, ph, kCardCyan, kCardCyan, 22, 3);
    }
}

// A promotion's card: its background (pink to violet), then its face (faded by ALPHA, drifted by DX for the turns).
void promoBack(const Card& c, float x, float y, float w, float h) {
    rounded(c, x, y, w, h, 0xFF4E9B38, 0xC06CF024, 22);
}

void promoFace(const Card& c, const AppCard::Promo& p, float x, float y, float w, float dx, float alpha) {
    if (alpha <= 0.01f) return;
    const auto a = [&](unsigned rgba) { return faded(rgba, alpha); };
    const float lx = x + 22 + dx, inner = w - 44 - 14;
    c.text(p.kicker, lx, y + 22, 14, a(kBar), false, true);
    const float rw = c.width(p.reward, 26);
    c.text(c.fit(p.title, 26, inner - rw - 14), lx, y + 50, 26, a(kCardText), false, true);
    c.text(p.reward, x + w - 22 - rw + dx, y + 50, 26, a(kBar), false, true);
    float ly = y + 88;
    const std::vector<std::string> lines = wrap(c, p.line, 17, inner);
    for (std::size_t i = 0; i < lines.size() && i < 2; i++) {
        c.text(i == 1 && lines.size() > 2 ? c.fit(lines[i] + " ...", 17, inner) : lines[i], lx, ly, 17, a(0xC9CEDFFF), false);
        ly += 24;
    }
    const float pw = c.width(p.progress, 17), bw = inner - pw - 14;
    rounded(c, lx, y + 138, bw, 6, a(0xFFFFFF1F), a(0xFFFFFF1F), 3);
    if (p.done > 0) rounded(c, lx, y + 138, std::max(6.0f, bw * std::min(1.0f, p.done)), 6, a(0xC06CF0FF), a(kBar), 3);
    c.text(p.progress, lx + bw + 14, y + 134, 17, a(kCardText), false, true);
}

// The Promotions tab: the ones running, as a list (Up / Down), and what was earned so far.
void promotionsTab(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32;
    c.text("Promotions", pad, 146, 40, kCardText, false, true);
    c.text("Bonuses for going the extra mile", pad, 202, 20, kCardMuted, false);
    const float ph = 160, gap = 16, top = 246;
    if (app.promos.empty()) {
        rounded(c, pad, top, W - 2 * pad, 170, 0xFFFFFF10, 0xFFFFFF0A, 22);
        centred(c, "No promotions right now.", top + 50, 24, kCardText, true);
        centred(c, app.online ? "HQ is dreaming up new ones." : "Log on: HQ hands them out to", top + 94, 19, kCardMuted);
        centred(c, app.online ? "Keep ryding: they'll turn up." : "escorts who actually show up.", top + 122, 19, kCardMuted);
    }
    float y = top;
    for (std::size_t i = 0; i < app.promos.size() && i < 3; i++) {
        const AppCard::Promo& p = app.promos[i];
        const bool on = static_cast<int>(i) == app.promoRow, picked = p.setMs < kZoneSetMs;
        if (picked) {  // a waypoint just set from it: the card glows and two rings ripple out (as on Hot Zones)
            const float t = static_cast<float>(p.setMs);
            for (int r = 0; r < 2; r++) {
                const float k = std::clamp((t - 200.0f * static_cast<float>(r)) / 700, 0.0f, 1.0f);
                if (k <= 0 || k >= 1) continue;
                const float grow = 26 * (1 - (1 - k) * (1 - k)), al = 0.85f * (1 - k);
                const unsigned ring = 0x5FE0EE00u | static_cast<unsigned>(255 * al);
                rounded(c, pad - grow / 2, y - grow / 2, W - 2 * pad + grow, ph + grow, ring, ring, 22 + grow / 2, 3);
            }
        }
        promoBack(c, pad, y, W - 2 * pad, ph);
        if (picked) {
            const float glow = std::clamp(1 - (static_cast<float>(p.setMs) - 300) / 1500, 0.0f, 1.0f);
            const unsigned fill = 0x5FE0EE00u | static_cast<unsigned>(0x30 * glow);
            rounded(c, pad, y, W - 2 * pad, ph, fill, fill, 22);
        }
        promoFace(c, p, pad, y, W - 2 * pad, 0, 1);
        if (on) rounded(c, pad, y, W - 2 * pad, ph, kCardCyan, kCardCyan, 22, 3);
        if (p.waypoint && (on || picked)) {  // the chip: "Waypoint ›", or "✓ Waypoint set" for a moment after
            const std::string chip = picked ? "\xE2\x9C\x93 Waypoint set" : "Waypoint \xE2\x80\xBA";
            const float cw = c.width(chip, 15) + 22, cx = W - pad - 22 - cw, cy = y + 16;
            const unsigned bg = picked ? kCardCyan : 0x5FE0EE29, ink = picked ? 0x161D36FF : kCardCyan;
            rounded(c, cx, cy, cw, 26, bg, bg, 13);
            c.text(chip, cx + 11, cy + 13 - Card::kCap * 15 / 2, 15, ink, false, true);
        }
        y += ph + gap;
    }
    if (app.promos.empty()) y = top + 170 + gap;
    if (!app.earnedLine.empty()) centred(c, app.earnedLine, y + 8, 18, 0xC9CEDFFF, true);
}

// The sender's round badge with their initial: pink to violet, or grey once read.
void senderBadge(const Card& c, const std::string& from, float x, float y, float size, bool bright) {
    rounded(c, x, y, size, size, bright ? kBar : 0xFFFFFF1C, bright ? 0xC06CF0FF : 0xFFFFFF1C, size / 2);
    const std::string initial = from.substr(0, 1);
    const float ts = size * 0.46f;
    c.text(initial, x + (size - c.width(initial, ts)) / 2, y + size / 2 - Card::kCap * ts / 2, ts, bright ? kCardText : kCardMuted, false, true);
}

// The Inbox: the emails newest first, five in view, the highlighted one kept among them; the unread
// ones bold with a pink dot.
void inboxTab(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32, x0 = 22, rowH = 122, step = 130, top = 240;
    constexpr int kShown = 5;
    c.text("Inbox", pad, 146, 40, kCardText, false, true);
    c.text(app.unread > 0 ? std::to_string(app.unread) + " unread. HQ can tell." : "All read. HQ knows that too.", pad, 202, 20, kCardMuted, false);
    const int n = static_cast<int>(app.mails.size());
    if (n == 0) {  // (only until the welcome comes, a moment after the first look)
        rounded(c, pad, top, W - 2 * pad, 140, 0xFFFFFF10, 0xFFFFFF0A, 22);
        centred(c, "Nothing yet. HQ is typing.", top + 60, 22, kCardText, true);
        return;
    }
    static int first = 0;
    first = std::clamp(first, std::max(0, app.mailRow - kShown + 1), app.mailRow);
    first = std::clamp(first, 0, std::max(0, n - kShown));
    for (int i = first; i < n && i < first + kShown; i++) {
        const AppCard::Mail& m = app.mails[static_cast<std::size_t>(i)];
        const float y = top + static_cast<float>(i - first) * step;
        if (i == app.mailRow) {
            rounded(c, x0, y, W - 2 * x0, rowH, 0x5FE0EE1F, 0x5FE0EE1F, 20);
            rounded(c, x0, y, W - 2 * x0, rowH, kCardCyan, kCardCyan, 20, 3);
        }
        senderBadge(c, m.from, x0 + 16, y + 20, 48, m.unread);
        const float tx = x0 + 80, right = W - x0 - 18, ww = c.width(m.when, 16);
        c.text(c.fit(m.from, 16, right - tx - ww - 12), tx, y + 22, 16, 0x8C93ADFF, false);
        c.text(m.when, right - ww, y + 22, 16, m.unread ? kBar : 0x8C93ADFF, false, m.unread);
        const std::string subject = c.fit(m.subject, 20, right - tx - (m.unread ? 22 : 0));
        c.text(subject, tx, y + 50, 20, m.unread ? kCardText : 0xC9CEDFFF, false, m.unread);
        if (m.unread) rounded(c, tx + c.width(subject, 20) + 10, y + 52, 10, 10, kBar, kBar, 5);
        // The first words after "Dear Jason,".
        std::string start = m.body;
        const std::size_t gap = start.find("\n\n");
        if (gap != std::string::npos && gap > 0 && gap < 40 && (start[gap - 1] == ',' || start[gap - 1] == '!')) start.erase(0, gap + 2);
        start = start.substr(0, start.find('\n'));
        if (!start.empty() && (start[0] == '#' || start[0] == '+' || start[0] == '-')) start.erase(0, 1);
        c.text(c.fit(start, 16, right - tx), tx, y + 82, 16, 0x8C93ADFF, false);
    }
    if (n > kShown) {  // where in the list: a thin bar at the right edge
        const float trackH = step * kShown - 8, barH = std::max(36.0f, trackH * kShown / static_cast<float>(n));
        const float barY = top + (trackH - barH) * static_cast<float>(first) / static_cast<float>(n - kShown);
        rounded(c, W - 12, top, 4, trackH, 0xFFFFFF14, 0xFFFFFF14, 2);
        rounded(c, W - 12, barY, 4, barH, kCardCyan, kCardCyan, 2);
    }
}

// The tabs beside Home. Me is a short menu of its pages.
void otherTab(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32;
    if (app.tab == 1) {
        hotZonesTab(c, app);
        return;
    }
    if (app.tab == 2) {
        promotionsTab(c, app);
        return;
    }
    if (app.tab == 3) {
        inboxTab(c, app);
        return;
    }
    if (app.tab == 4) {
        c.text("Me", pad, 146, 40, kCardText, false, true);
        c.text(app.character.empty() ? "Your RydeMe Escort account" : app.character, pad, 202, 20, kCardMuted, false);
        static const char* const kRows[kMeRows] = {"Lifetime stats", "Earnings", "Ratings", "Ryde history", "Settings"};
        for (int i = 0; i < kMeRows; i++) {
            const float y = 250 + static_cast<float>(i) * 76;
            const bool on = i == app.meRow;
            if (on) {
                rounded(c, pad - 10, y, W - 2 * pad + 20, 64, 0x5FE0EE1F, 0x5FE0EE1F, 18);
                rounded(c, pad - 10, y, W - 2 * pad + 20, 64, kCardCyan, kCardCyan, 18, 3);
            } else if (i + 1 < kMeRows && i + 1 != app.meRow) {
                c.box(pad, y + 70, W - 2 * pad, 1, kRule);
            }
            c.text(kRows[i], pad + 8, y + 22, 22, kCardText, false, true);
            c.text("\xE2\x80\xBA", W - pad - 14 - c.width("\xE2\x80\xBA", 30), y + 16, 30, on ? kCardCyan : kCardMuted, false, true);
        }
    }
}

// The Hot Zones tab: the places surging near you as a ranked list, each with which way
// and how far it is, how high a fare there can surge and a heat bar; Up / Down picks one, Select sets a waypoint there.
void hotZonesTab(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32;
    c.text("Hot Zones", pad, 146, 40, kCardText, false, true);
    c.text("Where Leonida's lonely hearts need a lift", pad, 202, 20, kCardMuted, false);
    const float rowH = 118, gap = 18, top = 252;
    if (app.zones.empty()) {
        rounded(c, pad, top, W - 2 * pad, 200, 0xFFFFFF10, 0xFFFFFF0A, 22);
        centred(c, "No surge anywhere near.", top + 60, 26, kCardText, true);
        centred(c, "Everybody's sober and owns a car.", top + 108, 20, kCardMuted);
        centred(c, "Tragic. Check back later.", top + 140, 20, kCardMuted);
    }
    for (std::size_t i = 0; i < app.zones.size() && i < 3; i++) {
        const AppCard::Zone& z = app.zones[i];
        const float y = top + static_cast<float>(i) * (rowH + gap);
        const bool on = static_cast<int>(i) == app.zoneRow;
        const bool picked = static_cast<int>(i) == app.zoneSetRow && app.zoneSetMs < kZoneSetMs;
        if (picked) {  // the confirmation: the row glows cyan, and two rings ripple out from it and fade
            const float t = static_cast<float>(app.zoneSetMs);
            const float glow = std::clamp(1 - (t - 300) / 1500, 0.0f, 1.0f);
            const unsigned fill = 0x5FE0EE00u | static_cast<unsigned>(0x1F + 0x30 * glow);
            rounded(c, pad, y, W - 2 * pad, rowH, fill, fill, 22);
            for (int r = 0; r < 2; r++) {
                const float k = std::clamp((t - 200.0f * static_cast<float>(r)) / 700, 0.0f, 1.0f);
                if (k <= 0 || k >= 1) continue;
                const float grow = 26 * (1 - (1 - k) * (1 - k)), a = 0.85f * (1 - k);
                const unsigned ring = 0x5FE0EE00u | static_cast<unsigned>(255 * a);
                rounded(c, pad - grow / 2, y - grow / 2, W - 2 * pad + grow, rowH + grow, ring, ring, 22 + grow / 2, 3);
            }
        }
        if (on) {
            if (!picked) rounded(c, pad, y, W - 2 * pad, rowH, 0x5FE0EE1F, 0x5FE0EE1F, 22);
            rounded(c, pad, y, W - 2 * pad, rowH, kCardCyan, kCardCyan, 22, 3);
        } else if (!picked) {
            rounded(c, pad, y, W - 2 * pad, rowH, 0xFFFFFF10, 0xFFFFFF0A, 22);
        }
        const float x = pad + 24, multW = c.width(z.multiplier, 34);
        const std::string name = c.fit(z.name, 26, W - 2 * pad - 48 - multW - (z.hot ? 70 : 0) - 16);
        c.text(name, x, y + 22, 26, kCardText, false, true);
        if (z.hot) {  // the HOT tag
            const float tx = x + c.width(name, 26) + 12, tw = c.width("HOT", 14) + 20;
            rounded(c, tx, y + 21, tw, 26, 0xFF4E9B38, 0xFF4E9B38, 10);
            c.text("HOT", tx + 10, y + 21 + 13 - Card::kCap * 14 / 2, 14, kBar, false, true);
        }
        const int dir = ((z.arrow % 8) + 8) % 8;  // which way, then how far
        if (!game::drawIcon(kArrows[dir], x / W, (y + 56) / kPhoneH, 20 / W, 20 / kPhoneH))
            c.text(kArrowText[dir], x, y + 59, 18, kCardCyan, false, true);
        c.text(z.distance, x + 28, y + 60, 18, kCardMuted, false);
        c.text(z.multiplier, W - pad - 24 - multW, y + 22, 34, kBar, false, true);
        const std::string upTo = "up to";
        c.text(upTo, W - pad - 24 - c.width(upTo, 16), y + 66, 16, 0x8C93ADFF, false);
        const float bx = x, bw = W - 2 * pad - 48, by = y + rowH - 20;  // the heat bar
        rounded(c, bx, by, bw, 6, 0xFFFFFF14, 0xFFFFFF14, 3);
        if (z.heat > 0) rounded(c, bx, by, std::max(6.0f, bw * std::min(1.0f, z.heat)), 6, 0xC06CF0FF, kBar, 3);
    }
    centred(c, "Surge pricing: when demand is high, so are we.", 676, 18, 0x8C93ADFF);
    centred(c, "Prices change. So do people.", 704, 18, 0x8C93ADFF);
    const bool ready = app.zoneReady && !app.zones.empty();
    if (app.zoneSetMs < kZoneSetMs) {  // the button turns cyan with a tick and a little pop, then back
        const float t = static_cast<float>(app.zoneSetMs);
        const float in = std::clamp(t / 180, 0.0f, 1.0f), out = std::clamp((t - (kZoneSetMs - 350.0f)) / 350, 0.0f, 1.0f);
        const float mix = in * (1 - out);
        const float pop = 1 + 0.06f * std::sin(std::clamp(t / 320, 0.0f, 1.0f) * 3.1416f);
        const float bw = (W - 2 * pad) * pop, bh = 100 * pop, bx = (W - bw) / 2, by = 790 + (100 - bh) / 2;
        const auto blend = [&](unsigned a, unsigned b) {  // a to b by MIX, channel by channel
            unsigned o = 0;
            for (int sh = 0; sh < 32; sh += 8) {
                const float ca = static_cast<float>((a >> sh) & 0xFF), cb = static_cast<float>((b >> sh) & 0xFF);
                o |= static_cast<unsigned>(ca + (cb - ca) * mix) << sh;
            }
            return o;
        };
        rounded(c, bx - 7, by - 7, bw + 14, bh + 14, kCardCyan, kCardCyan, (bh + 14) / 2, 3);
        rounded(c, bx, by, bw, bh, blend(kBar, kCardCyan), blend(0xE0397FFF, 0x3FC4D6FF), bh / 2);
        const std::string label = mix > 0.5f ? "\xE2\x9C\x93  Waypoint set" : app.zoneButton;  // ✓
        const unsigned ink = mix > 0.5f ? 0x161D36FF : kCardText;
        c.text(label, (W - c.width(label, 36 * pop)) / 2, by + bh / 2 - Card::kCap * 36 * pop / 2, 36 * pop, ink, false, true);
    } else {
        pinkButton(c, app.zones.empty() ? "Nothing to chase" : app.zoneButton, 790, ready, ready, ready ? 38 : 30);
    }
    if (!app.zones.empty()) centred(c, "Up / Down to pick \xC2\xB7 Select to head there", 750, 17, 0x8C93ADFF);
}

// The Settings page: a card for each setting, in groups, with its value between arrows, and a slider under it when it has
// one; Up / Down picks one, Left / Right changes it, Back returns. What the highlighted one does is under them all.
void settingsPage(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32, rowH = 64, gap = 6, inset = 20;
    c.text("\xE2\x80\xB9", pad, 146, 40, kBar, false, true);  // ‹
    c.text("Settings", pad + 30, 146, 40, kCardText, false, true);
    float y = 192;
    for (std::size_t i = 0; i < app.settings.size(); i++, y += rowH + gap) {
        const AppCard::Setting& s = app.settings[i];
        if (!s.group.empty()) {
            c.text(s.group, pad, y + (i ? 9 : 6), 14, kBar, false, true);
            y += i ? 28 : 25;
        }
        const bool on = static_cast<int>(i) == app.settingRow;
        rounded(c, pad, y, W - 2 * pad, rowH, on ? 0x5FE0EE1F : 0xFFFFFF10, on ? 0x5FE0EE1F : 0xFFFFFF0A, 18);
        if (on) rounded(c, pad, y, W - 2 * pad, rowH, kCardCyan, kCardCyan, 18, 3);
        const float mid = y + (s.track ? 25 : rowH / 2), right = W - pad - inset;  // the label and the value on one middle line
        c.text(s.label, pad + inset, mid - Card::kCap * 20 / 2, 20, kCardText, false, on);
        const std::string less = "\xE2\x80\xB9", more = "\xE2\x80\xBA";
        const float arrowW = c.width(more, 30), valueW = c.width(s.value, 22), room = 112;  // the arrows stay put
        const auto arrow = [&](bool can) { return !can ? 0xFFFFFF26 : on ? kCardCyan : kCardMuted; };
        c.text(more, right - arrowW, mid - Card::kCap * 30 / 2, 30, arrow(s.more), false, true);
        c.text(less, right - 2 * arrowW - room, mid - Card::kCap * 30 / 2, 30, arrow(s.less), false, true);
        c.text(s.value, right - arrowW - room / 2 - valueW / 2, mid - Card::kCap * 22 / 2, 22, kCardText, false, true);
        if (!s.track) continue;
        const float bx = pad + inset, bw = W - 2 * pad - 2 * inset, by = y + 48;  // the track: the allowed part filled
        rounded(c, bx, by, bw, 4, 0xFFFFFF1F, 0xFFFFFF1F, 2);
        if (s.to > s.from) rounded(c, bx + bw * s.from, by, std::max(4.0f, bw * (s.to - s.from)), 4, kBar, kBar, 2);
        const float knob = 14, kx = bx + (bw - knob) * std::clamp(s.knob, 0.0f, 1.0f);
        rounded(c, kx, by + 2 - knob / 2, knob, knob, on ? kCardCyan : kCardText, on ? kCardCyan : kCardText, knob / 2);
    }
    y += 10;
    for (const std::string& l : wrap(c, app.settingsNote, 18, W - 2 * pad)) {
        c.text(l, pad, y, 18, app.settingsWarn ? kBar : kCardText, false, app.settingsWarn);
        y += 24;
    }
    y += 2;
    for (const std::string& l : wrap(c, app.settingsMore, 16, W - 2 * pad)) {
        c.text(l, pad, y, 16, 0x8C93ADFF, false);
        y += 22;
    }
    centred(c, "Up / Down to pick \xC2\xB7 Left / Right to change \xC2\xB7 Back", 986, 16, 0x8C93ADFF);
}

// The Stats page: the lifetime figures as a list under a title; the highlighted row moved with Up / Down (the list
// scrolls to keep it in view); Back returns to Home.
void statsPage(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32, rowH = 62, top = 246, bottom = 950;
    c.text("\xE2\x80\xB9", pad, 146, 40, kBar, false, true);  // ‹
    c.text("Lifetime stats", pad + 30, 146, 40, kCardText, false, true);
    const std::string who = app.character.empty() ? "RydeMe Escort" : app.character;
    c.text(who, pad + 30, 202, 21, kCardMuted, false);
    const int n = static_cast<int>(app.stats.size());
    const int visible = static_cast<int>((bottom - top) / rowH);
    const int first = std::clamp(app.statsRow - visible / 2, 0, std::max(0, n - visible));
    for (int i = first; i < n && i < first + visible; i++) {
        const float y = top + static_cast<float>(i - first) * rowH;
        const bool on = i == app.statsRow;
        if (on) {
            rounded(c, pad - 10, y + 3, W - 2 * pad + 20, rowH - 6, 0x5FE0EE24, 0x5FE0EE24, 18);
            rounded(c, pad - 10, y + 3, W - 2 * pad + 20, rowH - 6, kCardCyan, kCardCyan, 18, 2);
        } else if (i + 1 < first + visible && i + 1 < n && i + 1 != app.statsRow) {
            c.box(pad, y + rowH - 1, W - 2 * pad, 1, kRule);
        }
        const float ty = y + rowH / 2 - Card::kCap * 23 / 2;
        c.text(app.stats[static_cast<std::size_t>(i)].first, pad + 6, ty, 23, on ? kCardText : kCardMuted, false, on);
        const std::string& value = app.stats[static_cast<std::size_t>(i)].second;
        c.text(value, W - pad - 6 - c.width(value, 25), y + rowH / 2 - Card::kCap * 25 / 2, 25, kCardText, false, true);
    }
    if (n > visible) {  // where in the list: a thin bar at the right edge
        const float trackH = bottom - top, barH = trackH * static_cast<float>(visible) / static_cast<float>(n);
        const float barY = top + (trackH - barH) * static_cast<float>(first) / static_cast<float>(n - visible);
        rounded(c, W - 12, top, 4, trackH, 0xFFFFFF14, 0xFFFFFF14, 2);
        rounded(c, W - 12, barY, 4, barH, kCardCyan, kCardCyan, 2);
    }
    const std::string hint = "Back to return";
    c.text(hint, (W - c.width(hint, 20)) / 2, 978, 20, kCardMuted, false);
}

// ---- Earnings, Ratings, Ryde history and a ryde's receipt ---------------------------------------

namespace {
// N small stars of a rating from X, their middle at MIDY.
void starRow(const Card& c, float rating, float x, float midY, float size, float gap = 2) {
    for (int s = 0; s < 5; s++, x += size + gap) {
        const int kind = starOf(rating, s);
        if (!drawStar(kind, x / kPhoneW, (midY - size / 2) / kPhoneH, size / kPhoneW, size / kPhoneH))
            c.text("*", x + size / 4, midY - size * 0.3f, size, kind ? kBar : kCardMuted, false, true);
    }
}

void pageTitle(const Card& c, const std::string& title, const std::string& sub) {
    c.text("\xE2\x80\xB9", 32, 146, 40, kBar, false, true);  // ‹
    c.text(title, 62, 146, 40, kCardText, false, true);
    c.text(sub, 62, 202, 20, kCardMuted, false);
}

void listCard(const Card& c, float y, float h, bool on) {
    rounded(c, 22, y, kPhoneW - 44, h, on ? 0x5FE0EE1F : 0xFFFFFF10, on ? 0x5FE0EE1F : 0xFFFFFF0A, 20);
    if (on) rounded(c, 22, y, kPhoneW - 44, h, kCardCyan, kCardCyan, 20, 3);
}

// The first of N rows shown when SHOWN fit: the highlighted one is kept among them. Draws the scroll bar too.
int scrolled(const Card& c, int& first, int row, int n, int shown, float top, float height) {
    first = std::clamp(first, std::max(0, row - shown + 1), std::max(0, row));
    first = std::clamp(first, 0, std::max(0, n - shown));
    if (n > shown) {
        const float barH = std::max(36.0f, height * static_cast<float>(shown) / static_cast<float>(n));
        const float barY = top + (height - barH) * static_cast<float>(first) / static_cast<float>(n - shown);
        rounded(c, kPhoneW - 12, top, 4, height, 0xFFFFFF14, 0xFFFFFF14, 2);
        rounded(c, kPhoneW - 12, barY, 4, barH, kCardCyan, kCardCyan, 2);
    }
    return first;
}

void noRydes(const Card& c, float top, const char* line) {
    rounded(c, 32, top, kPhoneW - 64, 140, 0xFFFFFF10, 0xFFFFFF0A, 22);
    centred(c, "No rydes yet.", top + 40, 24, kCardText, true);
    centred(c, line, top + 84, 18, kCardMuted);
}
}  // namespace

// The last 7 days (the total, a bar a day, what it was made of) or all time (what it was made of, the best places and
// hour); Up / Down between them.
void earningsPage(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32, inner = W - 2 * pad;
    const AppCard::Earnings& e = app.earnings;
    pageTitle(c, "Earnings", "What your company is worth");
    // Which of the two is shown.
    constexpr float segTop = 240, segH = 46, half = inner / 2;
    rounded(c, pad, segTop, inner, segH, 0xFFFFFF14, 0xFFFFFF14, segH / 2);
    rounded(c, pad + (e.allTime ? half : 0), segTop, half, segH, kBar, 0xE0397FFF, segH / 2);
    for (int i = 0; i < 2; i++) {
        const bool on = (i == 1) == e.allTime;
        const std::string name = i == 0 ? "Last 7 days" : "All time";
        c.text(name, pad + half * (static_cast<float>(i) + 0.5f) - c.width(name, 19) / 2, segTop + segH / 2 - Card::kCap * 19 / 2, 19,
               on ? kCardText : kCardMuted, false, on);
    }
    c.text(e.total, pad, 316, 54, kCardText, false, true);
    c.text(e.line, pad, 372, 19, kCardMuted, false);
    float y = 412;
    if (!e.bars.empty()) {
        constexpr float ch = 226, plot = 130, base = 180;  // the card, the tallest bar, where the bars stand
        rounded(c, pad, y, inner, ch, 0xFFFFFF10, 0xFFFFFF0A, 22);
        const float cell = (inner - 20) / static_cast<float>(e.bars.size());
        for (std::size_t i = 0; i < e.bars.size(); i++) {
            const AppCard::Earnings::Bar& b = e.bars[i];
            const bool today = i + 1 == e.bars.size();
            const float mid = pad + 10 + cell * (static_cast<float>(i) + 0.5f), bw = 34;
            const float grown = easeOut(through(e.ms, 60 + 45 * static_cast<float>(i), 420));
            const float bh = b.height > 0 ? std::max(6.0f, plot * b.height * grown) : 3;
            const unsigned colour = b.height <= 0 ? 0xFFFFFF1F : today ? kBar : 0xC06CF0B0;
            rounded(c, mid - bw / 2, y + base - bh, bw, bh, colour, colour, std::min(8.0f, bh / 2));
            if (!b.amount.empty())
                c.text(b.amount, mid - c.width(b.amount, 14) / 2, y + base - bh - 18, 14, faded(today ? kCardText : kCardMuted, grown), false, today);
            c.text(b.day, mid - c.width(b.day, 15) / 2, y + base + 16, 15, today ? kBar : 0x8C93ADFF, false, today);
        }
        y += ch + 24;
    }
    float from = 60;  // each row's bar a little after the one above
    for (const AppCard::Earnings::Row& r : e.rows) {
        c.text(r.label, pad, y, 19, kCardMuted, false);
        c.text(r.amount, W - pad - c.width(r.amount, 20), y, 20, kCardText, false, true);
        if (r.share >= 0) {
            rounded(c, pad, y + 23, inner, 4, 0xFFFFFF14, 0xFFFFFF14, 2);
            if (r.share > 0.004f) rounded(c, pad, y + 23, std::max(4.0f, inner * std::min(1.0f, r.share) * easeOut(through(e.ms, from, 420))), 4, kCardCyan, kCardCyan, 2);
            from += 45;
        }
        y += r.share >= 0 ? 44.0f : 40.0f;
    }
    if (!e.places.empty()) {
        y += 6;
        c.text("BEST NEIGHBOURHOODS", pad, y, 14, kBar, false, true);
        y += 28;
        for (const AppCard::Earnings::Row& r : e.places) {
            const float w = c.width(r.amount, 18);
            c.text(c.fit(r.label, 18, inner - w - 14), pad, y, 18, kCardText, false);
            c.text(r.amount, W - pad - w, y, 18, kCardText, false, true);
            y += 31;
        }
    }
    if (!e.bestHour.empty()) {
        c.text("Best hour", pad, y + 3, 18, kCardMuted, false);
        c.text(e.bestHour, W - pad - c.width(e.bestHour, 18), y + 3, 18, kCardCyan, false, true);
    }
    centred(c, e.allTime ? "Up: the last 7 days \xC2\xB7 Back" : "Down: all time \xC2\xB7 Back", 986, 17, 0x8C93ADFF);
}

// The rating, the stars it is made of, what it means, and the Ryders' reviews; Select opens a review's ryde.
void ratingsPage(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32, top = 240, h = 190;
    pageTitle(c, "Ratings", "Strangers have opinions about you");
    rounded(c, pad, top, W - 2 * pad, h, 0xFFFFFF10, 0xFFFFFF0A, 22);
    char number[8];
    std::snprintf(number, sizeof number, "%.2f", app.rating);
    c.text(number, pad + 22, top + 34, 54, kCardText, false, true);
    starRow(c, app.rating, pad + 22, top + 104, 22);
    int counted = 0, most = 1;
    for (const int n : app.starCounts) counted += n, most = std::max(most, n);
    c.text(counted == 0 ? "not rated yet" : counted == 1 ? "1 ryde" : counted < 100 ? std::to_string(counted) + " rydes" : "last 100 rydes",
           pad + 22, top + 138, 17, 0x8C93ADFF, false);
    constexpr float bx = 214, count = 30, bw = W - pad - 22 - count - bx - 26;
    for (int s = 5; s >= 1; s--) {
        const float mid = top + 31 + static_cast<float>(5 - s) * 32;
        const int n = app.starCounts[s - 1];
        c.text(std::to_string(s), bx, mid - Card::kCap * 17 / 2, 17, kCardMuted, false);
        rounded(c, bx + 22, mid - 4, bw, 8, 0xFFFFFF14, 0xFFFFFF14, 4);
        if (n > 0) rounded(c, bx + 22, mid - 4, std::max(8.0f, bw * static_cast<float>(n) / static_cast<float>(most)), 8, kBar, kBar, 4);
        const std::string t = std::to_string(n);
        c.text(t, W - pad - 22 - c.width(t, 17), mid - Card::kCap * 17 / 2, 17, n > 0 ? kCardText : 0x8C93ADFF, false);
    }
    float y = top + h + 18;
    const std::vector<std::string> note = wrap(c, app.ratingsNote, 17, W - 2 * pad);
    for (std::size_t i = 0; i < note.size() && i < 2; i++, y += 24)
        c.text(note[i], pad, y, 17, app.ratingsWarn ? kBar : 0xC9CEDFFF, false, app.ratingsWarn);
    constexpr float listTop = 536, rowH = 100, step = 106;
    constexpr int kShown = 4;
    c.text("WHAT RYDERS SAY", pad, 508, 14, kBar, false, true);
    const int n = static_cast<int>(app.rydes.size());
    if (n == 0) {
        noRydes(c, listTop, "Nobody has had the pleasure.");
        return;
    }
    static int first = 0;
    scrolled(c, first, app.rydeRow, n, kShown, listTop, step * kShown - 6);
    for (int i = first; i < n && i < first + kShown; i++) {
        const AppCard::Ryde& r = app.rydes[static_cast<std::size_t>(i)];
        y = listTop + static_cast<float>(i - first) * step;
        listCard(c, y, rowH, i == app.rydeRow);
        constexpr float x = 40, right = W - 40;
        starRow(c, static_cast<float>(r.stars), x, y + 24, 17);
        c.text(r.when, right - c.width(r.when, 15), y + 19, 15, 0x8C93ADFF, false);
        c.text(c.fit("\"" + r.review + "\"", 18, right - x), x, y + 44, 18, kCardText, false);
        c.text(c.fit((r.rider.empty() ? "" : r.rider + ", ") + "to " + r.to, 15, right - x), x, y + 73, 15, 0x8C93ADFF, false);
    }
    centred(c, "Up / Down to pick \xC2\xB7 Select for the receipt \xC2\xB7 Back", 976, 17, 0x8C93ADFF);
}

// The rydes in detail, newest first; Select opens a receipt.
void historyPage(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, top = 240, rowH = 110, step = 118;
    constexpr int kShown = 6;
    pageTitle(c, "Ryde history", app.rydesLine);
    const int n = static_cast<int>(app.rydes.size());
    if (n == 0) {
        noRydes(c, top, "Your past is still clean.");
        return;
    }
    static int first = 0;
    scrolled(c, first, app.rydeRow, n, kShown, top, step * kShown - 8);
    for (int i = first; i < n && i < first + kShown; i++) {
        const AppCard::Ryde& r = app.rydes[static_cast<std::size_t>(i)];
        const float y = top + static_cast<float>(i - first) * step;
        listCard(c, y, rowH, i == app.rydeRow);
        constexpr float x = 40, right = W - 40;
        const float moneyW = c.width(r.money, 24);
        c.text(c.fit(r.to, 20, right - x - moneyW - 16), x, y + 22, 20, kCardText, false, true);
        c.text(r.money, right - moneyW, y + 20, 24, kCardText, false, true);
        c.text(c.fit("from " + r.from, 16, right - x), x, y + 52, 16, kCardMuted, false);
        c.text(r.when + (r.line.empty() ? "" : " \xC2\xB7 " + r.line), x, y + 80, 16, 0x8C93ADFF, false);
        starRow(c, static_cast<float>(r.stars), right - 5 * 16 - 4 * 2, y + 85, 16);
    }
    centred(c, "Up / Down to pick \xC2\xB7 Select for the receipt \xC2\xB7 Back", 976, 17, 0x8C93ADFF);
}

// One ryde: where, what it paid, and what the Ryder made of it; Up / Down to the next one.
void receiptPage(const Card& c, const AppCard& app) {
    constexpr float W = kPhoneW, pad = 32, x = pad + 24, right = W - pad - 24;
    if (app.rydes.empty()) return;
    const AppCard::Ryde& r = app.rydes.front();
    c.text("\xE2\x80\xB9", pad, 144, 34, kBar, false, true);  // ‹
    c.text(app.receiptBack, pad + 22, 146, 24, kCardMuted, false, true);
    c.text("Receipt", pad, 194, 34, kCardText, false, true);
    c.text(r.when, W - pad - c.width(r.when, 18), 202, 18, kCardMuted, false);
    // The route, its two markers joined as on the driver panel.
    float y = 244;
    rounded(c, pad, y, W - 2 * pad, 118, 0xFFFFFF10, 0xFFFFFF0A, 22);
    c.box(x + 6, y + 38, 2, 42, kCardCyan);
    for (int i = 0; i < 2; i++) {
        const float mid = y + 34 + static_cast<float>(i) * 50;
        rounded(c, x, mid - 7, 14, 14, kCardCyan, kCardCyan, 4);
        c.text(c.fit(i == 0 ? r.from : r.to, 20, right - x - 30), x + 30, mid - Card::kCap * 20 / 2, 20, kCardText, false, i == 1);
    }
    y += 118 + 18;
    // The charges, then the total under a line.
    const float line = 34, ch = 34 + line * static_cast<float>(r.charges.size()) + 46;
    rounded(c, pad, y, W - 2 * pad, ch, 0xFFFFFF10, 0xFFFFFF0A, 22);
    float ly = y + 24;
    for (const auto& [label, amount] : r.charges) {
        c.text(label, x, ly, 19, kCardMuted, false);
        c.text(amount, right - c.width(amount, 19), ly, 19, kCardText, false);
        ly += line;
    }
    c.box(x, ly, right - x, 1, kRule);
    c.text("Total", x, ly + 20, 22, kCardText, false, true);
    c.text(r.money, right - c.width(r.money, 26), ly + 18, 26, kBar, false, true);
    y += ch + 18;
    // The Ryder's word on it.
    std::vector<std::string> review = wrap(c, "\"" + r.review + "\"", 20, right - x);
    if (review.size() > 4) review.resize(4), review[3] = c.fit(review[3] + " ...", 20, right - x);
    const float rh = 66 + 28 * static_cast<float>(review.size());
    rounded(c, pad, y, W - 2 * pad, rh, 0xFFFFFF10, 0xFFFFFF0A, 22);
    starRow(c, static_cast<float>(r.stars), x, y + 32, 22);
    if (!r.rider.empty()) {
        const std::string from = "from " + r.rider;
        c.text(from, right - c.width(from, 17), y + 32 - Card::kCap * 17 / 2, 17, kCardMuted, false);
    }
    for (std::size_t i = 0; i < review.size(); i++) c.text(review[i], x, y + 62 + 28 * static_cast<float>(i), 20, kCardText, false);
    y += rh + 24;
    if (!r.line.empty()) centred(c, r.line, y, 17, 0x8C93ADFF);
    centred(c, "Up / Down for the next one \xC2\xB7 Back", 976, 17, 0x8C93ADFF);
}

// Colour with its opacity scaled.
unsigned faded(unsigned rgba, float opacity) {
    return (rgba & 0xFFFFFF00u) | static_cast<unsigned>(static_cast<float>(rgba & 0xFF) * opacity);
}

// Lower right, a third visible: it is there to read when wanted and stay out of the way otherwise.
// The debug window: one card per section, stacked up from the bottom right; when a column would pass the top of the
// screen the next card starts a new column to its left, so sections can keep being added. Text at most 12 px.
void debugWindow(const std::vector<DebugSection>& sections) {
    constexpr float kOpacity = 0.75f / (0xF2 / 255.0f);  // background at 75%, like the other panels
    constexpr float kValue = 12, kLabel = 11, kTitle = 9.5f;  // text sizes, pixels
    constexpr float kRow = 15, kTitleRow = 17, kPadX = 9, kPadY = 7, kCardGap = 5, kColumnGap = 5, kWidth = 250;
    constexpr float kChartText = 14, kChartGap = 4;  // a chart: a text line, then the plot (chart.height) under it
    constexpr float kIndent = 9;
    const Screen s;
    const auto heightOf = [&](const DebugSection& sec) {
        float charts = 0;
        for (const auto& chart : sec.charts) charts += kChartText + chart.height + kChartGap;
        return 2 * kPadY + kTitleRow + kRow * static_cast<float>(sec.rows.size()) + charts - 2;
    };
    // Flow the cards into columns, the first column at the right.
    const float tallest = s.h - 2 * kMargin;
    std::vector<std::vector<const DebugSection*>> columns(1);
    std::vector<float> heights(1, 0);
    for (const auto& sec : sections) {
        const float h = heightOf(sec);
        if (!columns.back().empty() && heights.back() + kCardGap + h > tallest) {
            columns.emplace_back();
            heights.push_back(0);
        }
        heights.back() += (columns.back().empty() ? 0 : kCardGap) + h;
        columns.back().push_back(&sec);
    }
    const auto text = [&](const std::string& t, float tx, float ty, float size, unsigned rgba, bool right) {
        // Text is placed by its top; a smaller size sits lower so the baselines of a row line up.
        game::drawText(t.c_str(), tx / s.w, (ty + (kValue - size) * 0.8f) / s.h, size / s.h, rgba, right);
    };
    for (std::size_t c = 0; c < columns.size(); c++) {
        const float x = s.w - kMargin - kWidth - static_cast<float>(c) * (kWidth + kColumnGap);
        float y = s.h - kMargin - heights[c];  // bottom-aligned
        for (const DebugSection* sec : columns[c]) {
            const float h = heightOf(*sec);
            s.box(x, y, kWidth, h, faded(kMidnight, kOpacity));
            s.box(x, y, 2, h, kPink);  // the accent down the card's left edge
            float ty = y + kPadY;
            std::string title;
            for (char ch : sec->title) title += static_cast<char>(ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
            text(title, x + kPadX, ty, kTitle, kPink, false);
            ty += kTitleRow;
            for (const auto& row : sec->rows) {
                const float lx = x + kPadX + (row.indent ? kIndent : 0);
                const unsigned colour = row.valueColour ? row.valueColour : row.indent ? kMuted : kWhite;
                if (row.label.empty()) {
                    text(row.value, lx, ty, kLabel, kMuted, false);  // a note or a value on its own line
                } else {
                    text(row.label, lx, ty, kLabel, kMuted, false);
                    if (!row.value.empty()) text(row.value, x + kWidth - kPadX, ty, kValue, colour, true);
                }
                ty += kRow;
            }
            for (const auto& chart : sec->charts) {
                text(chart.label, x + kPadX, ty, kLabel, kMuted, false);
                text(chart.value, x + kWidth - kPadX, ty, kValue, chart.valueColour ? chart.valueColour : kWhite, true);
                const float left = x + kPadX, width = kWidth - 2 * kPadX, plotTop = ty + kChartText, kPlot = chart.height;
                s.box(left, plotTop, width, kPlot, faded(kWhite, 0.05f));
                const auto yOf = [&](float v) {
                    const float t = (v - chart.low) / (chart.high - chart.low);
                    return plotTop + kPlot * (1 - (t < 0 ? 0 : t > 1 ? 1 : t));
                };
                s.box(left, yOf(chart.guide), width, 1, faded(kWhite, 0.22f));
                const std::size_t n = chart.points.size(), slots = std::max(chart.slots, n);
                const float step = width / static_cast<float>(slots > 1 ? slots - 1 : 1);
                for (std::size_t i = 0; i < n; i++) {
                    // A short upright bar from the previous point to this one: joined up, it reads as a line.
                    const float px = left + width - step * static_cast<float>(n - 1 - i);
                    const float a = yOf(chart.points[i]), b = i ? yOf(chart.points[i - 1]) : a;
                    const float top = std::min(a, b) - 0.6f, bottom = std::max(a, b) + 0.6f;
                    const unsigned col = i < chart.colours.size() ? chart.colours[i] : kWhite;
                    s.box(px - std::max(step, 1.2f), top, std::max(step, 1.2f), bottom - top, col);
                }
                ty += kChartText + kPlot + kChartGap;
            }
            y += h + kCardGap;
        }
    }
}

void inputBox(const char* title, const std::string& text, const char* hint) {
    const Screen s;
    const float width = 620, height = 3 * kLine + 4 * kPad;
    const float x = (s.w - width) / 2, y = s.h * 0.4f;
    s.box(x, y, width, height, kMidnight);
    s.text(title, x + kPad, y + kPad, kWhite);
    s.box(x + kPad, y + 2 * kPad + kLine, width - 2 * kPad, kLine + 4, kField);
    s.text(text + "_", x + 2 * kPad, y + 2 * kPad + kLine + 2, kWhite);
    s.text(hint, x + kPad, y + 3 * kPad + 2 * kLine + 2, kMuted);
}

}  // namespace ui
