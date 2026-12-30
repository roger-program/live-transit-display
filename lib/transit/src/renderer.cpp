#include "renderer.h"
#include "band_glyphs.h"
#include <string_view>
#include "font.h"
#include "operator_symbols.h"
#include "regular_font.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>

namespace transit {
namespace {
constexpr Color White = 0xe8eee8, Green = 0xaaff66, Grey = 0x777777, BusGreen = 0x42ac52;
const uint8_t *glyph(char character) {
  for (const auto &item : Font)
    if (item.character == character)
      return item.rows;
  for (const auto &item : Font)
    if (item.character == '?')
      return item.rows;
  return Font[0].rows;
}
Color lineColor(const std::string &color, const std::string &mode) {
  if (!color.empty())
    return static_cast<Color>(std::strtoul(color.c_str() + 1, nullptr, 16));
  // Presentation fallback only: never infer or populate canonical line identity.
  return mode == "bus" ? BusGreen : Grey;
}
void badge(Framebuffer &frame, const std::string &label, int x, int y, Color color, int offset,
           const std::string &textColor = "") {
  // Explicit width limit protects the separate countdown field from long line labels.
  int width = std::min(frame.width() / 2 - 2, typography::c2Width(label) + 2);
  frame.rect(x + offset, y, width, 7, color);
  const Color ink =
      !textColor.empty() ? static_cast<Color>(std::strtoul(textColor.c_str() + 1, nullptr, 16))
      : (((color >> 16) & 255) * 299 + ((color >> 8) & 255) * 587 + (color & 255) * 114) > 150000
          ? 0
          : 0xffffff;
  typography::drawC2(frame, label, x + 1 + offset, y + 1, ink, std::max(1, x + offset),
                     std::min(frame.width() - 1, x + offset + width));
}
struct ArrivalLabel {
  std::string text;
  bool scheduled;
  int width;
};
void drawScheduledX(Framebuffer &frame, int x, int y, int clipLeft, int clipRight) {
  for (int row = 0; row < 3; ++row)
    for (int col = 0; col < 3; ++col) {
      const int px = x + col;
      if ((row == col || row + col == 2) && px >= clipLeft && px < clipRight)
        frame.pixel(px, y + row, 0xffaa00);
    }
}
// Fit each countdown together with its own provenance marker. Four blank pixels
// between labels preserve the existing C2 space geometry for realtime arrivals.
bool showScheduledMarker(const Stop &stop) { return stop.operatorId != "FGC"; }

std::vector<ArrivalLabel> arrivalLabels(const Group &group, int64_t now, int available,
                                       bool showMarker = true) {
  std::vector<ArrivalLabel> labels;
  int width = 0;
  for (const auto &arrival : group.arrivals) {
    const auto text = countdown(arrival, now, false);
    if (text.empty())
      continue;
    const bool scheduled = showMarker && arrival.provenance == Provenance::Scheduled;
    const int itemWidth = typography::c2Width(text) + (scheduled ? 4 : 0);
    const int nextWidth = width + (labels.empty() ? 0 : 4) + itemWidth;
    if (nextWidth > available)
      break;
    labels.push_back({text, scheduled, itemWidth});
    width = nextWidth;
    if (labels.size() == 3)
      break;
  }
  if (!labels.empty())
    return labels;
  for (const auto &arrival : group.arrivals) {
    if (countdown(arrival, now, false).empty())
      continue;
    const std::string text =
        (arrival.provenance == Provenance::Unknown ? "?" : "") + std::string("99+'");
    const bool scheduled = showMarker && arrival.provenance == Provenance::Scheduled;
    const int itemWidth = typography::c2Width(text) + (scheduled ? 4 : 0);
    return itemWidth <= available ? std::vector<ArrivalLabel>{{text, scheduled, itemWidth}}
                                  : std::vector<ArrivalLabel>{};
  }
  const int emptyWidth = typography::c2Width(CountdownPlaceholder);
  return emptyWidth <= available
             ? std::vector<ArrivalLabel>{{CountdownPlaceholder, false, emptyWidth}}
             : std::vector<ArrivalLabel>{};
}
void drawPage(Framebuffer &frame, const View &view, const Page &page, int64_t now,
              uint64_t pageTime, uint64_t stopTime, uint64_t destinationTime, int offset,
              bool header, bool content) {
  const auto &stop = view.stops[page.stopIndex];
  if (header) {
    const auto *symbol = operatorSymbolFor(stop.operatorId);
    if (symbol) {
      // Generic 7x7 slot: the same geometry as the existing Metro M badge.
      frame.rect(1 + offset, 1, 7, 7, symbol->background);
      const int left = 1 + offset + (7 - symbol->width) / 2;
      const int top = 1 + (7 - symbol->height) / 2;
      for (unsigned y = 0; y < symbol->height; ++y)
        for (unsigned x = 0; x < symbol->width; ++x)
          if (symbol->rows[y] & (1U << (symbol->width - 1 - x)))
            frame.rect(left + x, top + y, 1, 1, symbol->foreground);
    } else {
      const std::string mode = stop.mode == "metro" ? "M" : stop.mode == "bus" ? "B" : "?";
      badge(frame, mode, 1, 1,
            stop.mode == "metro" ? 0xe53935
            : stop.mode == "bus" ? 0xc62a0f
                                 : Grey,
            offset, stop.mode == "bus" ? "#FFFFFF" : "");
    }
    const std::string name = stop.nameKnown ? stop.name : stop.mode + ":" + stop.id;
    const int right = frame.width() - 1;
    typography::drawC2(frame, name, 10 + offset, 2, White, std::max(1, 10 + offset),
                       std::min(frame.width() - 1, right + offset),
                       overflowOffset(typography::c2Width(name), right - 10, stopTime));
    frame.rect(1 + offset, 9, frame.width() - 2, 1, 0x384438);
  }
  if (!content)
    return;
  if (!page.groupCount) {
    typography::drawC2(frame, CountdownPlaceholder, 2 + offset, 16, Green, 1,
                       frame.width() - 1);
    return;
  }
  const int spacing = frame.height() >= 54 ? 23 : 19;
  for (size_t i = 0; i < page.groupCount; ++i) {
    const auto &group = stop.groups[page.groupStart + i];
    const int y = 12 + static_cast<int>(i) * spacing;
    badge(frame, group.line.empty() ? "?" : group.line, 1, y - 1,
          lineColor(group.lineColor, stop.mode), offset, group.lineTextColor);
    const int badgeWidth = std::min(frame.width() / 2 - 2,
                                    typography::c2Width(group.line.empty() ? "?" : group.line) + 2);
    const int slotLeft = 1 + badgeWidth + 2;
    const int available = frame.width() - 1 - slotLeft;
    const auto labels = arrivalLabels(group, now, available, showScheduledMarker(stop));
    int arrivalsWidth = 0;
    for (const auto &label : labels)
      arrivalsWidth += label.width + (arrivalsWidth ? 4 : 0);
    int arrivalLeft = std::max(slotLeft, frame.width() - 1 - arrivalsWidth);
    const int clipLeft = std::max(1, arrivalLeft + offset);
    const int clipRight = std::min(frame.width() - 1, frame.width() - 1 + offset);
    for (const auto &label : labels) {
      int textLeft = arrivalLeft + offset;
      if (label.scheduled) {
        // Bitmap X belongs only to this scheduled arrival, including mixed rows.
        drawScheduledX(frame, textLeft, y + 1, clipLeft, clipRight);
        textLeft += 4;
      }
      typography::drawC2(frame, label.text, textLeft, y, Green, clipLeft, clipRight);
      arrivalLeft += label.width + 4;
    }
    const auto lines = destinationLines(group.destination, frame.width() - 2);
    for (size_t line = 0; line < lines.size(); ++line) {
      const int destinationY = y + 8 + static_cast<int>(line) * 6;
      typography::drawC2(
          frame, lines[line], 1 + offset, destinationY, White, std::max(1, 1 + offset),
          std::min(frame.width() - 1, frame.width() - 1 + offset),
          overflowOffset(typography::c2Width(lines[line]), frame.width() - 2,
                         group.destination.find('\n') != std::string::npos ? destinationTime
                                                                           : pageTime));
    }
  }
}

struct C2InkBounds {
  int minX = INT_MAX, minY = INT_MAX, maxX = -1, maxY = -1;
};
C2InkBounds c2InkBounds(const std::string &text) {
  C2InkBounds bounds;
  const auto label = typography::c2Text(text);
  int sourceX = 0;
  for (char character : label) {
    if (character == ' ') {
      sourceX += 3;
      continue;
    }
    const auto &glyph = typography::c2Glyph(character);
    const int columns = typography::c2Columns(character);
    for (int y = 0; y < 5; ++y)
      for (int x = 0; x < columns; ++x)
        if (glyph.rows[y] & (1 << (columns - 1 - x))) {
          bounds.minX = std::min(bounds.minX, sourceX + x);
          bounds.minY = std::min(bounds.minY, y);
          bounds.maxX = std::max(bounds.maxX, sourceX + x);
          bounds.maxY = std::max(bounds.maxY, y);
        }
    sourceX += columns + 1;
  }
  return bounds;
}
void drawLargeC2(Framebuffer &frame, const std::string &text, int boxX, int boxY, int boxWidth,
                 int boxHeight, Color color, int maxScale = 2) {
  const auto label = typography::c2Text(text);
  const auto bounds = c2InkBounds(text);
  if (bounds.maxX < bounds.minX || bounds.maxY < bounds.minY)
    return;
  const int scale = std::min(maxScale, std::min(boxWidth / (bounds.maxX - bounds.minX + 1),
                                               boxHeight / (bounds.maxY - bounds.minY + 1)));
  if (scale < 1)
    return;
  const int originX = boxX + (boxWidth - (bounds.maxX - bounds.minX + 1) * scale) / 2 -
                      bounds.minX * scale;
  const int originY = boxY + (boxHeight - (bounds.maxY - bounds.minY + 1) * scale) / 2 -
                      bounds.minY * scale;
  int sourceX = 0;
  for (char character : label) {
    if (character == ' ') {
      sourceX += 3;
      continue;
    }
    const auto &glyph = typography::c2Glyph(character);
    const int columns = typography::c2Columns(character);
    for (int y = 0; y < 5; ++y)
      for (int x = 0; x < columns; ++x)
        if (glyph.rows[y] & (1 << (columns - 1 - x)))
          frame.rect(originX + (sourceX + x) * scale, originY + y * scale, scale, scale, color);
    sourceX += columns + 1;
  }
}

void drawTwoArrivalPage(Framebuffer &frame, const View &view, const Page &page, int64_t now,
                        uint64_t stopTime, uint64_t destinationTime) {
  const auto &stop = view.stops[page.stopIndex];
  const Group *group = page.groupCount ? &stop.groups[page.groupStart] : nullptr;
  int nameLeft = 1;
  if (group) {
    const std::string line = group->line.empty() ? "?" : group->line;
    const int badgeWidth = std::min(17, std::max(13, typography::c2Width(line) + 4));
    const Color color = lineColor(group->lineColor, stop.mode);
    frame.rect(1, 1, badgeWidth, 1, color);
    frame.rect(1, 9, badgeWidth, 1, color);
    frame.rect(1, 2, 1, 7, color);
    frame.rect(badgeWidth, 2, 1, 7, color);
    typography::drawC2(frame, line, 1 + (badgeWidth - typography::c2Width(line)) / 2, 3,
                       White, 1, 1 + badgeWidth);
    nameLeft = badgeWidth + 3;
  }
  const std::string name = stop.nameKnown ? stop.name : stop.mode + ":" + stop.id;
  typography::drawC2(frame, name, nameLeft, 3, White, nameLeft, frame.width() - 1,
                     overflowOffset(typography::c2Width(name), frame.width() - 1 - nameLeft,
                                    stopTime));
  if (group) {
    const std::string destination = typography::c2Text(group->destination);
    typography::drawC2(frame, destination, 1, 11, White, 1, frame.width() - 1,
                       overflowOffset(typography::c2Width(destination), frame.width() - 2,
                                      group->destination.find('\n') != std::string::npos
                                          ? destinationTime
                                          : stopTime));
  }
  constexpr int tileY = 19, tileHeight = 12, tileWidth = 30;
  constexpr int tileX[] = {1, 33};
  for (int x : tileX)
    frame.rect(x, tileY, tileWidth, tileHeight, 0x181818);
  struct TileArrival {
    std::string text;
    bool scheduled;
  };
  std::vector<TileArrival> times;
  if (group)
    for (const auto &arrival : group->arrivals) {
      const auto value = countdown(arrival, now, false);
      if (!value.empty()) {
        times.push_back(
            {value, showScheduledMarker(stop) && arrival.provenance == Provenance::Scheduled});
        if (times.size() == 2)
          break;
      }
    }
  if (times.empty())
    times.push_back({CountdownPlaceholder, false});
  for (size_t i = 0; i < 2; ++i) {
    const int x = tileX[i];
    if (i < times.size() && times[i].text != CountdownPlaceholder)
      drawLargeC2(frame, times[i].text, x, tileY, tileWidth, tileHeight,
                  i == 0 ? Green : White);
    else {
      const std::string label = i < times.size() ? times[i].text : CountdownPlaceholder;
      const int textWidth = typography::c2Width(label);
      typography::drawC2(frame, label, x + (tileWidth - textWidth) / 2, tileY + 4, Grey,
                         x, x + tileWidth);
    }
    if (i < times.size() && times[i].scheduled)
      drawScheduledX(frame, x + tileWidth - 4, tileY + 1, x, x + tileWidth);
  }
}

using band::Glyph;

Glyph labelGlyph(char c) {
  if (c >= 'a' && c <= 'z')
    c -= 'a' - 'A';
  const std::string_view chars(band::alphabet);
  const auto i = chars.find(c);
  return band::labels[i == chars.npos ? chars.find('?') : i];
}

void drawMask(Framebuffer &frame, Glyph glyph, int x, int y, int width, int height, Color color) {
  for (int j = 0; j < height; ++j)
    for (int i = 0; i < width; ++i) {
      const int source = (2 * i + 1) * glyph.width / (2 * width);
      const int alpha = band::coverage[glyph.offset + j * glyph.width + source];
      if (!alpha)
        continue;
      const auto channel = [=](int shift) {
        return ((((color >> shift) & 255) * alpha + 127) / 255) << shift;
      };
      frame.pixel(x + i, y + j, channel(16) | channel(8) | channel(0));
    }
}

void drawBandArrow(Framebuffer &frame, int offset, DisplayDirection direction) {
  // A 7×5 cutout in the route-colour band. Vertical arrows use the rotated mask.
  for (int y = 0; y < 5; ++y) {
    for (int x = 0; x < 7; ++x) {
      const int distance = std::abs(y - 2);
      if (y != 2 && !(x >= 4 && x == 6 - distance)) continue;
      int dx = x, dy = y;
      if (direction == DisplayDirection::Left) dx = 6 - x;
      if (direction == DisplayDirection::Down) { dx = 4 - y; dy = x; }
      if (direction == DisplayDirection::Up) { dx = y; dy = 6 - x; }
      const bool vertical = direction == DisplayDirection::Up || direction == DisplayDirection::Down;
      frame.pixel(offset + (vertical ? 54 : 53) + dx, (vertical ? 3 : 4) + dy, 0);
    }
  }
}

void drawBandHeader(Framebuffer &frame, std::string_view line, int offset, Color color,
                    DisplayDirection direction) {
  if (line.empty())
    line = "?";
  // Keep eight pixels for the band and three clear columns after the label.
  int scale = 100;
  const auto width = [&](char c) { return (labelGlyph(c).width * scale + 50) / 100; };
  int ink = 0;
  for (int percent : {100, 87, 75, 65}) {
    scale = percent;
    ink = -1;
    for (char c : line)
      ink += width(c) + 1;
    if (ink <= 49)
      break;
  }
  int x = offset + 2;
  for (char c : line) {
    if (ink > 49 && x + width(c) > offset + 45) {
      for (int i = 0; i < 3; ++i)
        frame.pixel(x + i * 2, 10, color);
      x += 6;
      break;
    }
    drawMask(frame, labelGlyph(c), x, 2, width(c), 9, color);
    x += width(c) + 1;
  }
  frame.rect(x + 2, 2, offset + 62 - (x + 2), 9, color);
  if (direction != DisplayDirection::None && x + 2 <= offset + 50)
    drawBandArrow(frame, offset, direction);
}

void drawBandTime(Framebuffer &frame, std::string_view value, int center, bool scheduled) {
  int mark = center + 10;
  if (value == CountdownPlaceholder) {
    for (int dx : {-8, 1})
      frame.rect(center + dx + 6, 22, 7, 2, Grey);
  } else {
    // Preserve the unknown provenance prefix without squeezing the digits.
    if (value.front() == '?') {
      drawMask(frame, labelGlyph('?'), center + 10, 23, 4, 7, White);
      value.remove_prefix(1);
    }
    value.remove_suffix(1); // minute prime
    if (value.size() == 3) {
      // Fit 100..119 within the 28-column inset area of each half.
      // Tighten the leading digits first, never the units.
      int widths[3], total = 0;
      for (int i = 0; i < 3; ++i) {
        widths[i] = band::numbers[value[i] - '0'].width;
        total += widths[i];
      }
      for (int i = 0; i < 2 && total > 22; ++i) {
        const int trim = std::min(total - 22, widths[i] - 5);
        widths[i] -= trim;
        total -= trim;
      }
      mark = center - (total + 6) / 2;
      for (int i = 0; i < 3; ++i) {
        drawMask(frame, band::numbers[value[i] - '0'], mark, 16, widths[i], 14, White);
        mark += widths[i] + 1;
      }
    } else {
      mark = center + 11;
      int x = mark - 1;
      for (int i = static_cast<int>(value.size()) - 1; i >= 0; --i) {
        const auto g = band::numbers[value[i] - '0'];
        x -= g.width;
        drawMask(frame, g, x, 16, g.width, 14, White);
        --x;
      }
    }
    frame.rect(mark + 1, 16, 2, 2, White);
    frame.rect(mark, 18, 2, 2, White);
  }
  if (scheduled)
    drawScheduledX(frame, mark, 27, 0, frame.width());
}

void drawBandPage(Framebuffer &frame, const View &view, const Page &page, int64_t now, int offset) {
  const auto &stop = view.stops[page.stopIndex];
  int slot = 0;
  if (page.groupCount) {
    const auto &group = stop.groups[page.groupStart];
    drawBandHeader(frame, group.line, offset, lineColor(group.lineColor, stop.mode), group.direction);
    for (const auto &arrival : group.arrivals) {
      const auto value = countdown(arrival, now, false);
      if (value.empty())
        continue;
      drawBandTime(frame, value, offset + 16 + 32 * slot,
                   showScheduledMarker(stop) && arrival.provenance == Provenance::Scheduled);
      if (++slot == 2)
        break;
    }
  }
  for (; slot < 2; ++slot)
    drawBandTime(frame, CountdownPlaceholder, offset + 16 + 32 * slot, false);
}

void drawMinimalPage(Framebuffer &frame, const View &view, const Page &page, int64_t now,
                     int offset, bool outlinedBadge) {
  const auto &stop = view.stops[page.stopIndex];
  const Group *group = page.groupCount ? &stop.groups[page.groupStart] : nullptr;
  if (group) {
    const std::string line = group->line.empty() ? "?" : group->line;
    const auto ink = c2InkBounds(line);
    const int inkWidth = (ink.maxX - ink.minX + 1) * 2;
    const int inkHeight = (ink.maxY - ink.minY + 1) * 2;
    constexpr int padding = 1, border = 2;
    const int inset = padding + (outlinedBadge ? border : 0);
    const int badgeWidth = inkWidth + 2 * inset;
    const int badgeHeight = inkHeight + 2 * inset;
    const int badgeX = (frame.width() - badgeWidth) / 2 + offset;
    const int badgeY = outlinedBadge ? 0 : 2;
    const Color routeColor = lineColor(group->lineColor, stop.mode);
    if (outlinedBadge) {
      frame.rect(badgeX, badgeY, badgeWidth, border, routeColor);
      frame.rect(badgeX, badgeY + badgeHeight - border, badgeWidth, border, routeColor);
      frame.rect(badgeX, badgeY + border, border, badgeHeight - 2 * border, routeColor);
      frame.rect(badgeX + badgeWidth - border, badgeY + border, border,
                 badgeHeight - 2 * border, routeColor);
    } else
      frame.rect(badgeX, badgeY, badgeWidth, badgeHeight, routeColor);
    drawLargeC2(frame, line, badgeX + inset, 3, inkWidth, inkHeight, White);
  }

  constexpr int timeY = 19, timeHeight = 12, timeX[] = {1, 32}, slotWidth = 31;
  struct MinimalArrival {
    std::string text;
    bool scheduled;
  };
  std::vector<MinimalArrival> times;
  if (group)
    for (const auto &arrival : group->arrivals) {
      const auto value = countdown(arrival, now, false);
      if (!value.empty()) {
        times.push_back(
            {value, showScheduledMarker(stop) && arrival.provenance == Provenance::Scheduled});
        if (times.size() == 2)
          break;
      }
    }
  while (times.size() < 2)
    times.push_back({CountdownPlaceholder, false});

  int maxScale = 2;
  for (const auto &time : times)
    if (typography::c2Width(time.text) * 2 > slotWidth)
      maxScale = 1;
  const int positions[] = {timeX[0] + offset, timeX[1] + offset};
  for (size_t i = 0; i < times.size(); ++i) {
    drawLargeC2(frame, times[i].text, positions[i], timeY, slotWidth, timeHeight,
                times[i].text == CountdownPlaceholder ? Grey : White, maxScale);
    if (times[i].scheduled)
      drawScheduledX(frame, positions[i] + slotWidth - 4, timeY - 3,
                     std::max(0, positions[i]), std::min(frame.width(), positions[i] + slotWidth));
  }
}

} // namespace

std::vector<std::string> destinationLines(const std::string &text, int available) {
  // Explicit presentation breaks opt in to independently clipped rows. Further
  // breaks become spaces so information is retained within the two-row limit.
  const auto split = text.find('\n');
  if (split != std::string::npos) {
    auto second = text.substr(split + 1);
    std::replace(second.begin(), second.end(), '\n', ' ');
    return {typography::c2Text(text.substr(0, split)), typography::c2Text(second)};
  }
  const auto label = typography::c2Text(text);
  if (typography::c2Width(label) <= available)
    return {label};
  std::vector<std::string> best = {label};
  int bestDifference = INT_MAX;
  for (size_t split = 1; split + 1 < label.size(); ++split) {
    if (label[split] != ' ' || label[split - 1] == ' ' || label[split + 1] == ' ')
      continue;
    const auto first = label.substr(0, split);
    const auto second = label.substr(split + 1);
    const int firstWidth = typography::c2Width(first), secondWidth = typography::c2Width(second);
    const int difference = std::abs(firstWidth - secondWidth);
    if (firstWidth <= available && secondWidth <= available && difference < bestDifference) {
      best = {first, second};
      bestDifference = difference;
    }
  }
  return best;
}

// Text-only projection of the fitted labels; bitmap provenance is drawn above.
std::string arrivalText(const Group &group, int64_t now, int available) {
  std::string text;
  for (const auto &label : arrivalLabels(group, now, available)) {
    if (!text.empty())
      text += " ";
    text += label.text;
  }
  return text;
}

std::string pixelText(const std::string &utf8) {
  // Narrow embedded glyph policy: Catalan/Spanish accents transliterate for 5-row text.
  // Stored normalized labels are untouched. Unknown UTF-8 codepoints become one '?'.
  std::string out;
  for (size_t i = 0; i < utf8.size();) {
    const unsigned char c = utf8[i++];
    if (c < 128) {
      char upper = c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : static_cast<char>(c);
      bool known = false;
      for (const auto &g : Font)
        known = known || g.character == upper;
      out += known ? upper : '?';
      continue;
    }
    if (i < utf8.size() && ((c == 0xcc && static_cast<unsigned char>(utf8[i]) >= 0x80 &&
                             static_cast<unsigned char>(utf8[i]) <= 0xbf) ||
                            (c == 0xcd && static_cast<unsigned char>(utf8[i]) >= 0x80 &&
                             static_cast<unsigned char>(utf8[i]) <= 0xaf))) {
      ++i; // Combining accents: the preceding base glyph has already been retained.
      continue;
    }
    unsigned length = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : 2;
    char replacement = '?';
    if (c == 0xc3 && i < utf8.size()) {
      const unsigned char next = utf8[i];
      if ((next >= 0x80 && next <= 0x85) || (next >= 0xa0 && next <= 0xa5))
        replacement = 'A';
      if (next == 0x87 || next == 0xa7)
        replacement = 'C';
      if ((next >= 0x88 && next <= 0x8b) || (next >= 0xa8 && next <= 0xab))
        replacement = 'E';
      if ((next >= 0x8c && next <= 0x8f) || (next >= 0xac && next <= 0xaf))
        replacement = 'I';
      if (next == 0x91 || next == 0xb1)
        replacement = 'N';
      if ((next >= 0x92 && next <= 0x96) || (next >= 0xb2 && next <= 0xb6))
        replacement = 'O';
      if ((next >= 0x99 && next <= 0x9c) || (next >= 0xb9 && next <= 0xbc))
        replacement = 'U';
    }
    i = std::min(utf8.size(), i + length - 1);
    out += replacement;
  }
  return out;
}
int textWidth(const std::string &utf8) {
  const auto label = pixelText(utf8);
  int right = 0;
  for (size_t i = 0; i < label.size(); ++i)
    for (int y = 0; y < 5; ++y)
      for (int x = 0; x < 5; ++x)
        if (glyph(label[i])[y] & (1 << (4 - x)))
          right = std::max(right, static_cast<int>(i) * 6 + x + 1);
  return right;
}
int overflowOffset(int inkWidth, int viewportWidth, uint64_t elapsed) {
  int maximum = std::max(0, inkWidth - viewportWidth);
  if (!maximum || elapsed <= 700 || elapsed >= 2600)
    return 0;
  if (elapsed >= 1300 && elapsed <= 2000)
    return maximum;
  double progress = elapsed < 1300 ? (elapsed - 700) / 600.0 : (elapsed - 2000) / 600.0;
  double ease = progress * progress * (3 - 2 * progress);
  return static_cast<int>(std::round(maximum * (elapsed < 1300 ? ease : 1 - ease)));
}
void drawText(Framebuffer &frame, const std::string &text, int x, int y, Color color, int clipLeft,
              int clipRight, int offsetX) {
  const auto label = pixelText(text);
  for (size_t i = 0; i < label.size(); ++i) {
    const auto *rows = glyph(label[i]);
    for (int yy = 0; yy < 5; ++yy)
      for (int xx = 0; xx < 5; ++xx) {
        int px = x + static_cast<int>(i) * 6 + xx - offsetX;
        if (px >= clipLeft && px < clipRight && (rows[yy] & (1 << (4 - xx))))
          frame.pixel(px, y + yy, color);
      }
  }
}
std::vector<Page> pagesFor(const View &view, int height) {
  const size_t capacity = height >= 54 ? 2 : 1;
  std::vector<Page> pages;
  for (size_t s = 0; s < view.stops.size(); ++s) {
    const size_t groups = view.stops[s].groups.size();
    const size_t count = std::max(size_t(1), (groups + capacity - 1) / capacity);
    for (size_t p = 0; p < count; ++p)
      pages.push_back(
          {s, p * capacity, std::min(capacity, groups - std::min(groups, p * capacity)), p, count});
  }
  return pages;
}
void ArrivalRenderer::render(Framebuffer &frame, const View &view, int64_t now, uint64_t elapsed) {
  frame.clear();
  const auto pages = pagesFor(view, frame.height());
  if (pages.empty()) {
    typography::drawC2(frame, view.message, 2, 12, Green, 1, frame.width() - 1);
    return;
  }
  const size_t index = (elapsed / PageDurationMs) % pages.size();
  const size_t nextIndex = (index + 1) % pages.size();
  const auto &page = pages[index];
  const auto &next = pages[nextIndex];
  const uint64_t time = elapsed % PageDurationMs;
  const uint64_t stopTime = time + page.servicePage * PageDurationMs;
  std::string key = std::to_string(page.stopIndex) + ":" + std::to_string(page.groupStart);
  for (size_t i = 0; i < page.groupCount; ++i)
    key += "\x1f" + view.stops[page.stopIndex].groups[page.groupStart + i].destination;
  if (key != destinationKey_ || elapsed < destinationStartedAt_) {
    destinationKey_ = key;
    destinationStartedAt_ = elapsed;
  }
  const uint64_t destinationTime = (elapsed - destinationStartedAt_) % PageDurationMs;
  if (layout_ == DisplayLayout::TwoArrivals) {
    drawTwoArrivalPage(frame, view, page, now, stopTime, destinationTime);
    return;
  }
  if (layout_ == DisplayLayout::Minimal) {
    int shift = pages.size() <= 1 || time < 3000
                    ? 0
                    : static_cast<int>((time - 3000) * frame.width() / 300);
    drawMinimalPage(frame, view, page, now, -shift, false);
    if (shift)
      drawMinimalPage(frame, view, next, now, frame.width() - shift, false);
    return;
  }
  if (layout_ == DisplayLayout::MinimalOutline) {
    int shift = pages.size() <= 1 || time < 3000
                    ? 0
                    : static_cast<int>((time - 3000) * frame.width() / 300);
    drawMinimalPage(frame, view, page, now, -shift, true);
    if (shift)
      drawMinimalPage(frame, view, next, now, frame.width() - shift, true);
    return;
  }
  int shift =
      pages.size() <= 1 || time < 3000 ? 0 : static_cast<int>((time - 3000) * frame.width() / 300);
  if (layout_ == DisplayLayout::MinimalBand) {
    drawBandPage(frame, view, page, now, -shift);
    if (shift) drawBandPage(frame, view, next, now, frame.width() - shift);
    return;
  }
  const bool sameStop = page.stopIndex == next.stopIndex;
  if (shift && sameStop) {
    drawPage(frame, view, page, now, time, stopTime, destinationTime, 0, true, false);
    drawPage(frame, view, page, now, time, stopTime, destinationTime, -shift, false, true);
    drawPage(frame, view, next, now, 0, stopTime, 0, frame.width() - shift, false, true);
  } else {
    drawPage(frame, view, page, now, time, stopTime, destinationTime, -shift, true, true);
    if (shift)
      drawPage(frame, view, next, now, 0, 0, 0, frame.width() - shift, true, true);
  }
}
uint8_t renderDiagnostic(Framebuffer &frame, Diagnostic mode, uint64_t elapsed) {
  frame.clear();
  switch (mode) {
  case Diagnostic::Red:
    frame.clear(0xff0000);
    break;
  case Diagnostic::Green:
    frame.clear(0x00ff00);
    break;
  case Diagnostic::Blue:
    frame.clear(0x0000ff);
    break;
  case Diagnostic::Pixels:
    for (int y = 0; y < frame.height(); ++y)
      for (int x = 0; x < frame.width(); ++x)
        if ((x + y) % 2 == 0)
          frame.pixel(x, y, 0xffffff);
    frame.pixel(static_cast<int>(elapsed / 100 % frame.width()),
                static_cast<int>(elapsed / 100 / frame.width() % frame.height()), 0xff0000);
    break;
  case Diagnostic::Rows:
    frame.rect(0, static_cast<int>(elapsed / 200 % frame.height()), frame.width(), 1, 0xffffff);
    break;
  case Diagnostic::Columns:
    frame.rect(static_cast<int>(elapsed / 200 % frame.width()), 0, 1, frame.height(), 0xffffff);
    break;
  case Diagnostic::Text:
    drawText(frame, "HELLO", 2, 2, 0xffffff, 0, frame.width());
    drawText(frame, std::to_string(frame.width()) + "X" + std::to_string(frame.height()), 2, 12,
             Green, 0, frame.width());
    frame.pixel(0, 0, 0xff0000);
    frame.pixel(frame.width() - 1, frame.height() - 1, 0x0000ff);
    break;
  case Diagnostic::Brightness: {
    constexpr uint8_t levels[] = {8, 16, 32, 64};
    const uint8_t level = levels[(elapsed / 2000) % 4];
    frame.clear(0xffffff);
    drawText(frame, std::to_string(level), 2, 2, 0, 0, frame.width());
    return level;
  }
  }
  return 4;
}
} // namespace transit
