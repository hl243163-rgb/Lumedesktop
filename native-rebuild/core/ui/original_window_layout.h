#pragma once

namespace lume::ui {

struct PageBounds {
    int x;
    int y;
    int width;
    int height;
};

inline constexpr int kMinInterfaceScale = 50;
inline constexpr int kDefaultInterfaceScale = 75;
inline constexpr int kMaxInterfaceScale = 150;

// All coordinates and sizes are device-independent pixels (DIP).
PageBounds CalculateOriginalWindowBounds(PageBounds workArea) noexcept;
double CalculateOriginalZoom(int widthDip, int heightDip) noexcept;
// The manager window's first size. The historical 75% window leaves small work
// areas (laptops at 125-150%) with a page zoom near 0.6; there it grows to
// 1152x648 (zoom 0.75), or the largest 16:9 that fits.
PageBounds CalculateManagerWindowBounds(PageBounds workArea) noexcept;
// Scale the existing layout around its top-left, preserving its logical canvas.
PageBounds ScaleManagerWindowBounds(PageBounds baseline, int percent) noexcept;
// Scale the manager window up to 150% while clamping dimensions and origin to
// the monitor work area so high scales enlarge UI without pushing off-screen.
PageBounds FitScaledManagerWindowBounds(PageBounds currentWindow, PageBounds baselineSize,
                                        PageBounds workArea, int percent) noexcept;
double CalculateManagerZoom(int baselineWidthDip, int baselineHeightDip, int percent) noexcept;

// Restore a saved physical-pixel rectangle relative to the current work area.
PageBounds RestoreOriginalWindowBounds(PageBounds savedPixels, PageBounds savedWorkAreaPixels,
                                      PageBounds currentWorkAreaPixels, int savedDpi,
                                      int currentDpi) noexcept;

}  // namespace lume::ui
