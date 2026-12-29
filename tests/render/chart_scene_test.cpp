// The scene a source gives to the Chart widget (chart_scene.h): the places of the
// lanes and what is drawn where.

#include "test.h"
#include "harness.h"

#include <math.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include <eez/gui/gui.h>
#include <eez/gui/chart_scene.h>

using namespace eez;
using namespace eez::gui;
using namespace eez::gui::chart;

namespace {

Scene::Lane makeLane(bool isBits = false) {
    Scene::Lane lane;
    lane.isBits = isBits;
    return lane;
}

struct SceneCanvas {
    static const int W = 200;
    static const int H = 200;
    std::vector<display::Color> pixels = std::vector<display::Color>((size_t)W * H);
    const Style *style = getStyle(1);
    display::Color background = display::getColorFromIndex(style->backgroundColor);

    SceneCanvas(const Scene &scene) {
        Canvas canvas(pixels.data(), W, H);
        drawScene(canvas, scene, style);
    }

    // the first and the last row of the column that has the color
    std::pair<int, int> rows(int x, display::Color color) {
        int first = -1;
        int last = -1;
        for (int y = 0; y < H; y++) {
            if (pixels[(size_t)y * W + x] == color) {
                first = first == -1 ? y : first;
                last = y;
            }
        }
        return { first, last };
    }
};

} // namespace

TEST("render/chart_scene: the lanes of values share the height, the bits are small ones below") {
    Scene scene;
    scene.lanes = { makeLane(), makeLane(true), makeLane(), makeLane(true) };
    Layout layout(scene, 424, 20);
    CHECK_EQ(layout.headerHeight, 24);
    CHECK_EQ(layout.footerTop, 400);
    // 376 px: 2 x 28 for the bits, the rest for the values with a gap below each
    CHECK_EQ(layout.lanes[0].top, 24);
    CHECK_EQ(layout.lanes[0].height, 156);
    CHECK_EQ(layout.lanes[2].top, 184);
    CHECK_EQ(layout.lanes[2].height, 156);
    CHECK_EQ(layout.lanes[1].top, 344);
    CHECK_EQ(layout.lanes[1].height, 28);
    CHECK_EQ(layout.lanes[3].top, 372);
}

TEST("render/chart_scene: many bits take at most a half, the last lane of values has no gap") {
    Scene scene;
    scene.lanes = { makeLane() };
    Layout one(scene, 424, 20);
    CHECK_EQ(one.lanes[0].height, 376);

    for (int i = 0; i < 16; i++) {
        scene.lanes.push_back(makeLane(true));
    }
    Layout layout(scene, 424, 20);
    CHECK_EQ(layout.lanes[1].height, 11);
    CHECK(layout.lanes[0].height >= 188);
    CHECK_EQ(layout.lanes[16].top + layout.lanes[16].height, layout.footerTop);
}

TEST("render/chart_scene: the overlay has all the values in one place") {
    Scene scene;
    scene.lanes = { makeLane(), makeLane(), makeLane(true) };
    scene.overlay = 1;
    Layout layout(scene, 424, 20);
    CHECK_EQ(layout.lanes[0].top, layout.lanes[1].top);
    CHECK_EQ(layout.lanes[0].height, layout.lanes[1].height);
    CHECK(layout.lanes[2].top > layout.lanes[0].top + layout.lanes[0].height);
}

TEST("render/chart_scene: a trace stays in its lane") {
    uint16_t color = display::setRuntimeColor(1, 10, 200, 30);
    Scene scene;
    scene.lanes = { makeLane(), makeLane() };
    scene.lanes[1].min = 0;
    scene.lanes[1].max = 1;
    scene.lanes[1].traces.emplace_back();
    auto &trace = scene.lanes[1].traces[0];
    trace.color = color;
    // far above the top of the lane and back
    trace.points = {
        { 0, 50, 0.5f, 0.5f, 0.5f, false },
        { 50, 100, 5, 5, 5, false },
        { 100, 200, 0.5f, 0.5f, 0.5f, false }
    };
    SceneCanvas canvas(scene);
    trace.points.clear();
    SceneCanvas empty(scene);
    Layout layout(scene, SceneCanvas::H, styleGetFont(canvas.style).getHeight());

    int first = -1;
    int last = -1;
    for (int i = 0; i < SceneCanvas::W * SceneCanvas::H; i++) {
        if (canvas.pixels[i] != empty.pixels[i]) {
            first = first == -1 ? i / SceneCanvas::W : first;
            last = i / SceneCanvas::W;
        }
    }
    CHECK_EQ(first, layout.lanes[1].top);
    CHECK(last < layout.lanes[1].top + layout.lanes[1].height);
}

TEST("render/chart_scene: the titles go to the next row before the labels of the levels") {
    Scene scene;
    scene.lanes = { makeLane() };
    // the background of the titles is seen on a trace that fills the lane
    auto &lane = scene.lanes[0];
    uint16_t color = display::setRuntimeColor(1, 10, 200, 30);
    lane.min = 0;
    lane.max = 1;
    lane.traces.emplace_back();
    lane.traces[0].color = color;
    for (int x = 0; x < SceneCanvas::W; x++) {
        lane.traces[0].points.push_back({ (float)x, (float)(x + 1), 0, 1, 0.5f, false });
    }
    font::Font font = styleGetFont(getStyle(1));
    // two titles take the whole width but the margins
    std::string title;
    while (display::measureStr((title + "H").c_str(), -1, font) < SceneCanvas::W / 2 - 16) {
        title += "H";
    }
    auto getFirstRowOfSecondTitle = [&]() {
        lane.titles = { { title, "", color } };
        SceneCanvas one(scene);
        lane.titles.push_back({ title, "", color });
        SceneCanvas two(scene);
        int i = 0;
        while (i < SceneCanvas::W * SceneCanvas::H && one.pixels[i] == two.pixels[i]) {
            i++;
        }
        return i / SceneCanvas::W;
    };
    int row = getFirstRowOfSecondTitle();
    CHECK(row < SceneCanvas::H);
    lane.levels = { { 0, "0.0001 A" } };
    // (the backgrounds of two rows can overlap by a pixel)
    CHECK(abs(getFirstRowOfSecondTitle() - row - font.getHeight()) <= 1);
}

TEST("render/chart_scene: flags, bars and cursors at their places, nothing out of the chart") {
    uint16_t flagColor = display::setRuntimeColor(1, 10, 200, 30);
    uint16_t barColor = display::setRuntimeColor(2, 30, 60, 200);
    uint16_t cursorColor = display::setRuntimeColor(3, 200, 60, 20);
    Scene scene;
    scene.lanes = { makeLane() };
    scene.flags = { { 40, flagColor }, { -100, flagColor }, { 1000, flagColor } };
    scene.barColor = barColor;
    scene.bars = { { -50, 20 }, { 100, 100.2f }, { 180, 5000 }, { 300, 400 } };
    scene.cursors = { { 120, "12:00", cursorColor, flagColor }, { -5, "11:00", cursorColor, flagColor } };
    SceneCanvas canvas(scene);
    Layout layout(scene, SceneCanvas::H, styleGetFont(canvas.style).getHeight());

    auto flag = canvas.rows(40, display::getColorFromIndex(flagColor));
    CHECK(flag.first >= 0 && flag.first < 4);
    CHECK(flag.second >= layout.footerTop - 6 && flag.second < layout.footerTop);

    display::Color bar = display::getColorFromIndex(barColor);
    CHECK(canvas.rows(0, bar).first > 0);
    CHECK(canvas.rows(19, bar).first > 0);
    CHECK_EQ(canvas.rows(20, bar).first, -1);
    // a short one is at least a pixel
    CHECK(canvas.rows(100, bar).first > 0);
    CHECK_EQ(canvas.rows(101, bar).first, -1);
    CHECK(canvas.rows(199, bar).first > 0);
    CHECK(canvas.rows(199, bar).second < layout.headerHeight);

    auto cursor = canvas.rows(120, display::getColorFromIndex(cursorColor));
    CHECK_EQ(cursor.first, layout.headerHeight);
    CHECK_EQ(cursor.second, SceneCanvas::H - 1);
    CHECK_EQ(canvas.rows(0, display::getColorFromIndex(cursorColor)).first, -1);
}

// the first and the last column of the color in the row, -1 if there is none
static std::pair<int, int> getColumns(const SceneCanvas &canvas, int y, uint16_t colorIndex) {
    display::Color color = display::getColorFromIndex(colorIndex);
    std::pair<int, int> columns = { -1, -1 };
    for (int x = 0; x < SceneCanvas::W; x++) {
        if (canvas.pixels[y * SceneCanvas::W + x] == color) {
            columns.first = columns.first == -1 ? x : columns.first;
            columns.second = x;
        }
    }
    return columns;
}

TEST("render/chart_scene: the labels of two near cursors are side by side") {
    uint16_t firstColor = display::setRuntimeColor(1, 10, 200, 30);
    uint16_t lastColor = display::setRuntimeColor(2, 200, 60, 20);
    Scene scene;
    scene.lanes = { makeLane() };
    int row = SceneCanvas::H - 6;

    auto getLabels = [&](float first, float last) {
        scene.cursors = { { first, "1", firstColor, lastColor }, { last, "2", lastColor, firstColor } };
        SceneCanvas canvas(scene);
        return std::make_pair(getColumns(canvas, row, firstColor), getColumns(canvas, row, lastColor));
    };

    // the last one is at its cursor, the other one goes to its side
    auto labels = getLabels(98, 100);
    CHECK(labels.second.first < 100 && labels.second.second > 100);
    CHECK(labels.first.first >= 0);
    CHECK(labels.first.second < labels.second.first);
    labels = getLabels(102, 100);
    CHECK(labels.first.first > labels.second.second);

    // no room at the edge: only the last one
    labels = getLabels(1, 3);
    CHECK_EQ(labels.first.first, -1);
    CHECK_EQ(labels.second.first, 0);

    // far from each other each is at its cursor
    labels = getLabels(40, 150);
    CHECK(labels.first.first < 40 && labels.first.second > 40);
    CHECK(labels.second.first < 150 && labels.second.second > 150);
}

TEST("render/chart_scene: without a header the lanes start at the top") {
    Scene scene;
    scene.hasHeader = false;
    scene.lanes = { makeLane() };
    Layout layout(scene, 400, 20);
    CHECK_EQ(layout.headerHeight, 0);
    CHECK_EQ(layout.lanes[0].top, 0);
    CHECK_EQ(layout.lanes[0].height, 376);
}

TEST("render/chart_scene: columns from the bottom of the lane up to their value") {
    uint16_t color = display::setRuntimeColor(1, 10, 200, 30);
    Scene scene;
    scene.hasHeader = false;
    scene.lanes = { makeLane() };
    // half of the lane, over its top, below its bottom, no value, out of the chart
    scene.lanes[0].columns = {
        { 10, 20, 0.5f, color }, { 30, 40, 7, color }, { 50, 60, -3, color }, { 70, 80, NAN, color }, { -20, -10, 1, color }, { 195, 250, 1, color }
    };
    SceneCanvas canvas(scene);
    display::Color pixel = display::getColorFromIndex(color);
    Layout layout(scene, SceneCanvas::H, styleGetFont(canvas.style).getHeight());
    int bottom = layout.lanes[0].height - 1;

    CHECK_EQ(canvas.rows(9, pixel).first, -1);
    CHECK(abs(canvas.rows(10, pixel).first - layout.lanes[0].height / 2) <= 1);
    CHECK_EQ(canvas.rows(19, pixel).second, bottom);
    CHECK_EQ(canvas.rows(20, pixel).first, -1);
    CHECK_EQ(canvas.rows(35, pixel).first, 0);
    CHECK_EQ(canvas.rows(55, pixel).first, bottom);
    CHECK_EQ(canvas.rows(75, pixel).first, -1);
    CHECK_EQ(canvas.rows(0, pixel).first, -1);
    CHECK_EQ(canvas.rows(199, pixel).first, 0);
}

TEST("render/chart_scene: the area below a filled trace, not below its gaps") {
    uint16_t color = display::setRuntimeColor(1, 10, 200, 30);
    Scene scene;
    scene.hasHeader = false;
    scene.lanes = { makeLane() };
    scene.lanes[0].traces.emplace_back();
    auto &trace = scene.lanes[0].traces[0];
    trace.color = color;
    trace.isFilled = true;
    for (int x = 0; x < SceneCanvas::W; x++) {
        float value = x >= 80 && x < 120 ? NAN : 0.5f;
        trace.points.push_back({ (float)x, (float)(x + 1), value, value, value, false });
    }
    SceneCanvas canvas(scene);
    Layout layout(scene, SceneCanvas::H, styleGetFont(canvas.style).getHeight());
    auto isBackground = [&](int x, int y) { return canvas.pixels[y * SceneCanvas::W + x] == canvas.background; };
    int height = layout.lanes[0].height;
    CHECK(isBackground(40, height / 4));
    CHECK(!isBackground(40, height * 3 / 4));
    CHECK(isBackground(100, height * 3 / 4));
    CHECK(!isBackground(160, height * 3 / 4));
}

TEST("render/chart_scene: rings with their labels, dashed lines") {
    uint16_t color = display::setRuntimeColor(1, 10, 200, 30);
    uint16_t lineColor = display::setRuntimeColor(2, 200, 60, 20);
    Scene scene;
    scene.hasHeader = false;
    scene.lanes = { makeLane() };
    auto &lane = scene.lanes[0];
    lane.marks = { { 50.5f, 0.5f, "", color }, { -50, 0.5f, "", color }, { 20, NAN, "", color } };
    lane.lines = { { 0.25f, "", lineColor } };
    SceneCanvas canvas(scene);
    Layout layout(scene, SceneCanvas::H, styleGetFont(canvas.style).getHeight());
    int middle = layout.lanes[0].height / 2;
    auto isBackground = [&](int x, int y) { return canvas.pixels[y * SceneCanvas::W + x] == canvas.background; };
    CHECK(isBackground(50, middle - 8));
    CHECK(!isBackground(50, middle - 4));
    // empty inside
    CHECK(isBackground(50, middle));
    CHECK(!isBackground(50, middle + 4));
    CHECK(isBackground(50, middle + 8));
    CHECK(!isBackground(46, middle));
    CHECK(isBackground(20, middle));

    int row = (int)(layout.lanes[0].height * 0.75f);
    display::Color line = display::getColorFromIndex(lineColor);
    int numPixels = 0;
    for (int x = 0; x < SceneCanvas::W; x++) {
        numPixels += canvas.pixels[row * SceneCanvas::W + x] == line ? 1 : 0;
    }
    CHECK(numPixels >= SceneCanvas::W / 2 - 3 && numPixels <= SceneCanvas::W / 2 + 3);
}

// the part of the canvas that is not the same, x1 is -1 if everything is
struct Box {
    int x1 = -1;
    int y1 = -1;
    int x2 = -1;
    int y2 = -1;

    Box(const SceneCanvas &a, const SceneCanvas &b) {
        for (int i = 0; i < SceneCanvas::W * SceneCanvas::H; i++) {
            if (a.pixels[i] == b.pixels[i]) {
                continue;
            }
            int x = i % SceneCanvas::W;
            int y = i / SceneCanvas::W;
            x1 = x1 == -1 ? x : std::min(x1, x);
            y1 = y1 == -1 ? y : y1;
            x2 = std::max(x2, x);
            y2 = y;
        }
    }
    bool isOver(const Box &other) const {
        return x1 <= other.x2 && other.x1 <= x2 && y1 <= other.y2 && other.y1 <= y2;
    }
};

// A lane with dashed lines, the backgrounds of the texts are seen on a trace that fills it.
struct LinesScene {
    uint16_t traceColor = display::setRuntimeColor(1, 10, 200, 30);
    uint16_t lineColor = display::setRuntimeColor(2, 200, 60, 20);
    int fontHeight = styleGetFont(getStyle(1)).getHeight();
    Scene scene;

    LinesScene(int numLanes = 1) {
        scene.hasHeader = false;
        for (int i = 0; i < numLanes; i++) {
            scene.lanes.push_back(makeLane());
        }
        auto &lane = scene.lanes[0];
        lane.traces.emplace_back();
        lane.traces[0].color = traceColor;
        // (over the edges, so that it is also in the first and the last row)
        for (int x = 0; x < SceneCanvas::W; x++) {
            lane.traces[0].points.push_back({ (float)x, (float)(x + 1), -1, 2, 0.5f, false });
        }
    }
    int getHeight() const {
        return Layout(scene, SceneCanvas::H, fontHeight).lanes[0].height;
    }
    // a line in this row of the lane
    void addLine(int row, const std::string &label) {
        scene.lanes[0].lines.push_back({ 1 - ((float)row + 0.5f) / (float)getHeight(), label, lineColor });
    }
    Box getTitle() const {
        Scene without = scene;
        without.lanes[0].titles.clear();
        without.lanes[0].lines.clear();
        Scene with = scene;
        with.lanes[0].lines.clear();
        return Box(SceneCanvas(without), SceneCanvas(with));
    }
    // of the line, all the lines before it have their labels
    Box getLabel(size_t index) const {
        Scene without = scene;
        without.lanes[0].lines[index].label = "";
        return Box(SceneCanvas(without), SceneCanvas(scene));
    }
};

TEST("render/chart_scene: the label of a dashed line is above it, below it where the title is") {
    LinesScene test;
    int height = test.fontHeight;
    test.scene.lanes[0].titles = { { "12", "", test.traceColor } };
    Box title = test.getTitle();
    CHECK_EQ(title.y1, 0);

    test.addLine(3 * height, "34");
    Box label = test.getLabel(0);
    CHECK_EQ(label.x1, title.x1);
    CHECK_EQ(label.y1, 2 * height);
    CHECK_EQ(label.y2, 3 * height - 1);

    // the first row that has room above
    for (int row : { 2 * height, 2 * height - 1, height, height / 2, 0 }) {
        test.scene.lanes[0].lines.clear();
        test.addLine(row, "34");
        label = test.getLabel(0);
        CHECK_EQ(label.x1 == title.x1, row >= height - 1);
        CHECK_EQ(label.y1, row == 2 * height ? height : row >= height - 1 ? row + 1 : 0);
        CHECK(!label.isOver(title));
    }
}

TEST("render/chart_scene: the labels of two near dashed lines are above the upper and below the lower one") {
    for (bool isUpperFirst : { true, false }) {
        LinesScene test;
        int upper = 3 * test.fontHeight;
        int lower = upper + test.fontHeight / 2;
        test.addLine(isUpperFirst ? upper : lower, "12");
        test.addLine(isUpperFirst ? lower : upper, "34");
        // (what is changed when the other one can move is not only the label)
        LinesScene without = test;
        without.scene.lanes[0].lines[0].label = "";
        without.scene.lanes[0].lines[1].label = "";
        Box labels(SceneCanvas(without.scene), SceneCanvas(test.scene));
        CHECK_EQ(labels.y1, upper - test.fontHeight);
        CHECK_EQ(labels.y2, lower + test.fontHeight);
        CHECK(labels.x2 < SceneCanvas::W / 2);
        // nothing between the two labels
        SceneCanvas with(test.scene);
        SceneCanvas none(without.scene);
        for (int y = upper; y <= lower; y++) {
            CHECK(with.pixels[y * SceneCanvas::W + labels.x1] == none.pixels[y * SceneCanvas::W + labels.x1]);
        }
    }
}

TEST("render/chart_scene: the label of a dashed line is beside the title in a low lane, left out without room") {
    int numLanes = 1;
    while (LinesScene(numLanes).getHeight() >= 2 * LinesScene().fontHeight) {
        numLanes++;
    }
    LinesScene test(numLanes);
    CHECK(test.getHeight() >= test.fontHeight);
    test.scene.lanes[0].titles = { { "12", "", test.traceColor } };
    test.addLine(test.getHeight() / 2, "34");
    Box title = test.getTitle();
    Box label = test.getLabel(0);
    CHECK(label.x1 > title.x2);
    CHECK(label.y2 < test.getHeight());

    // a title over the whole width
    font::Font font = styleGetFont(getStyle(1));
    std::string wide;
    while (display::measureStr((wide + "H").c_str(), -1, font) < SceneCanvas::W - 16) {
        wide += "H";
    }
    test.scene.lanes[0].titles[0].name = wide;
    CHECK_EQ(test.getLabel(0).x1, -1);
}

TEST("render/chart_scene: a label of a mark over another one is left out") {
    // the background of the labels is seen on a trace that fills the lane
    uint16_t color = display::setRuntimeColor(1, 10, 200, 30);
    Scene scene;
    scene.hasHeader = false;
    scene.lanes = { makeLane() };
    auto &lane = scene.lanes[0];
    lane.traces.emplace_back();
    lane.traces[0].color = color;
    for (int x = 0; x < SceneCanvas::W; x++) {
        lane.traces[0].points.push_back({ (float)x, (float)(x + 1), 0, 1, 0.5f, false });
    }
    auto draw = [&](const char *first, const char *second, float x) {
        lane.marks = { { 60, 0.5f, first, color }, { x, 0.5f, second, color } };
        return SceneCanvas(scene).pixels;
    };
    CHECK(draw("23", "", 66) != draw("", "", 66));
    CHECK(draw("23", "24", 66) == draw("23", "", 66));
    CHECK(draw("23", "24", 120) != draw("23", "", 120));
}
