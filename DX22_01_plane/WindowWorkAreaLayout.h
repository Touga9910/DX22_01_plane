#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

// All inputs use one coordinate space: the target window's logical screen
// coordinates. DPI conversion belongs at the Win32 boundary, not in UI scale.
namespace WindowWorkAreaLayout
{
    struct Rectangle { int left, top, right, bottom; };

    // A stable GetWindowRect pair describes this monitor's screen transform,
    // including its origin. Unlike the point API, extrapolation does not
    // require the work-area corners to lie inside the window. Round inward.
    inline bool TryPhysicalWorkToLogical(Rectangle work, Rectangle logicalWindow,
        Rectangle physicalWindow, Rectangle& result)
    {
        const double logicalWidth = static_cast<double>(logicalWindow.right) - logicalWindow.left;
        const double logicalHeight = static_cast<double>(logicalWindow.bottom) - logicalWindow.top;
        const double physicalWidth = static_cast<double>(physicalWindow.right) - physicalWindow.left;
        const double physicalHeight = static_cast<double>(physicalWindow.bottom) - physicalWindow.top;
        if (logicalWidth <= 0 || logicalHeight <= 0 || physicalWidth <= 0 || physicalHeight <= 0 ||
            work.right <= work.left || work.bottom <= work.top) return false;
        const double scaleX = logicalWidth / physicalWidth;
        const double scaleY = logicalHeight / physicalHeight;
        const double left = std::ceil(logicalWindow.left +
            (static_cast<double>(work.left) - physicalWindow.left) * scaleX);
        const double top = std::ceil(logicalWindow.top +
            (static_cast<double>(work.top) - physicalWindow.top) * scaleY);
        const double right = std::floor(logicalWindow.left +
            (static_cast<double>(work.right) - physicalWindow.left) * scaleX);
        const double bottom = std::floor(logicalWindow.top +
            (static_cast<double>(work.bottom) - physicalWindow.top) * scaleY);
        const auto valid = [](double value) {
            return std::isfinite(value) && value >= (std::numeric_limits<int>::min)() &&
                value <= (std::numeric_limits<int>::max)();
        };
        if (!valid(left) || !valid(top) || !valid(right) || !valid(bottom) ||
            right <= left || bottom <= top) return false;
        result = {static_cast<int>(left), static_cast<int>(top),
            static_cast<int>(right), static_cast<int>(bottom)};
        return true;
    }

    inline Rectangle Fit(Rectangle work, int clientWidth, int clientHeight,
        int frameWidth, int frameHeight, int preferredX, int preferredY)
    {
        const int workWidth = (std::max)(1, work.right - work.left);
        const int workHeight = (std::max)(1, work.bottom - work.top);
        clientWidth = (std::max)(1, clientWidth);
        clientHeight = (std::max)(1, clientHeight);
        frameWidth = (std::max)(0, frameWidth);
        frameHeight = (std::max)(0, frameHeight);
        const int availableWidth = (std::max)(1, workWidth - frameWidth);
        const int availableHeight = (std::max)(1, workHeight - frameHeight);
        const double scale = (std::min)({1.0,
            static_cast<double>(availableWidth) / clientWidth,
            static_cast<double>(availableHeight) / clientHeight});
        const int width = (std::min)(workWidth, frameWidth +
            (std::max)(1, static_cast<int>(std::floor(clientWidth * scale))));
        const int height = (std::min)(workHeight, frameHeight +
            (std::max)(1, static_cast<int>(std::floor(clientHeight * scale))));
        const int x = std::clamp(preferredX, work.left, work.left + workWidth - width);
        const int y = std::clamp(preferredY, work.top, work.top + workHeight - height);
        return {x, y, x + width, y + height};
    }
}
