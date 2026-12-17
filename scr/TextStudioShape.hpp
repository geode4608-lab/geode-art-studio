#pragma once

#include <Geode/Geode.hpp>
#include <cstddef>
#include <vector>

struct TextStudioPoint {
    double x = 0.0;
    double y = 0.0;
};

struct TextStudioContour {
    std::vector<TextStudioPoint> vertices;
    std::vector<TextStudioPoint> controls;
    std::vector<bool> curved;
};

struct TextStudioGlyphShape {
    std::vector<TextStudioContour> contours;
};

bool textStudioCreatePreview();
void textStudioApply();
void textStudioCancel();
bool textStudioIsActive();
void textStudioUpdatePreview();
bool textStudioBeginEdit(TextStudioPoint point);
void textStudioMoveEdit(TextStudioPoint point);
void textStudioEndEdit();
std::vector<TextStudioGlyphShape> const& textStudioGetGlyphs();