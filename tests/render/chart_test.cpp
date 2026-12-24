/*
 * eez-framework tests: gui/chart, the points of a trace to the pixels.
 */

#include <math.h>

#include <string>
#include <vector>

#include <eez/conf-internal.h>
#include <eez/gui/chart.h>

#include "test.h"

using namespace eez::gui;
using chart::Point;
using chart::Scale;

namespace {

struct TestCanvas {
    std::vector<display::Color> pixels;
    chart::Canvas canvas;
    display::Color black = (display::Color)0xFF000000u;
    display::Color white = (display::Color)0xFFFFFFFFu;

    TestCanvas(int w, int h) : pixels((size_t)w * h), canvas(pixels.data(), w, h) {
        canvas.fill(black);
    }

    // The column from the top: '#' the color, '+' a part of it, '.' nothing.
    std::string column(int x) {
        std::string result;
        for (int y = 0; y < canvas.h; y++) {
            auto pixel = pixels[(size_t)y * canvas.w + x];
            result += pixel == black ? '.' : pixel == white ? '#' : '+';
        }
        return result;
    }

    bool isEmpty(int x) {
        return column(x).find_first_not_of('.') == std::string::npos;
    }
};

Point point(int x, float value) {
    return { (float)x, x + 1.0f, value, value, value, false };
}

const Point NONE = { 0, 0, NAN, NAN, NAN, false };

} // namespace

TEST("render/chart: the range goes from the bottom to the top pixel") {
    Scale scale = Scale::fromRange(0, 10, 20, 11);
    CHECK_EQ(scale.getY(0), 30.5f);
    CHECK_EQ(scale.getY(10), 20.5f);
    CHECK_EQ(scale.getY(5), 25.5f);
    CHECK(std::isnan(Scale::fromRange(1, 1, 0, 10).scale));
    CHECK(std::isnan(Scale::fromRange(2, 1, 0, 10).scale));
    CHECK(std::isnan(Scale::fromRange(NAN, 1, 0, 10).scale));
}

TEST("render/chart: a constant is a line, nothing is drawn without a range") {
    TestCanvas t(20, 11);
    std::vector<Point> points;
    for (int x = 0; x < 20; x++) {
        points.push_back(point(x, 5));
    }
    chart::drawTrace(t.canvas, points, Scale::fromRange(5, 5, 0, 11), 1, t.white);
    CHECK(t.isEmpty(10));
    chart::drawTrace(t.canvas, points, Scale::fromRange(0, 10, 0, 11), 1, t.white);
    CHECK_EQ(t.column(0), ".....#.....");
    CHECK_EQ(t.column(10), ".....#.....");
    CHECK_EQ(t.column(19), ".....#.....");
}

TEST("render/chart: the band from the min to the max, the average is the line in it") {
    TestCanvas t(20, 11);
    std::vector<Point> points;
    for (int x = 0; x < 20; x++) {
        points.push_back(point(x, 5));
    }
    points[10].min = 2;
    points[10].max = 9;
    chart::drawTrace(t.canvas, points, Scale::fromRange(0, 10, 0, 11), 1, t.white);
    CHECK_EQ(t.column(9), ".....#.....");
    auto c = t.column(10);
    // max 9 is the row 1, min 2 the row 8
    CHECK_EQ(c.find_first_not_of('.'), (size_t)2);
    CHECK_EQ(c.find_last_not_of('.'), (size_t)8);
    CHECK_EQ(c[5], '#');
}

TEST("render/chart: two points in one column are one band, not blended twice") {
    TestCanvas t(4, 40);
    std::vector<Point> points;
    points.push_back({ 1.0f, 1.5f, 0, 10, 5, false });
    points.push_back({ 1.5f, 2.0f, 0, 10, 5, false });
    chart::drawTrace(t.canvas, points, Scale::fromRange(0, 10, 0, 40), 1, t.white);
    TestCanvas once(4, 40);
    points.resize(1);
    points[0].x2 = 2.0f;
    chart::drawTrace(once.canvas, points, Scale::fromRange(0, 10, 0, 40), 1, once.white);
    CHECK(t.pixels[(size_t)35 * 4 + 1] == once.pixels[(size_t)35 * 4 + 1]);
    CHECK(t.pixels[(size_t)35 * 4 + 1] != t.black);
}

TEST("render/chart: no line across a missing value and between points that don't touch") {
    TestCanvas t(30, 11);
    std::vector<Point> points;
    for (int x = 0; x < 30; x++) {
        if (x >= 10 && x < 15) {
            points.push_back(NONE);
        } else if (x < 20 || x >= 25) {
            points.push_back(point(x, 5));
        }
    }
    chart::drawTrace(t.canvas, points, Scale::fromRange(0, 10, 0, 11), 1, t.white);
    CHECK(!t.isEmpty(8));
    CHECK(t.isEmpty(12));
    CHECK(!t.isEmpty(17));
    CHECK(t.isEmpty(22));
    CHECK(!t.isEmpty(27));
}

TEST("render/chart: no line back to the left (the scan mode)") {
    TestCanvas t(30, 21);
    std::vector<Point> points;
    for (int x = 20; x < 30; x++) {
        points.push_back(point(x, 0));
    }
    for (int x = 0; x < 5; x++) {
        points.push_back(point(x, 10));
    }
    chart::drawTrace(t.canvas, points, Scale::fromRange(0, 10, 0, 21), 1, t.white);
    for (int x = 7; x < 18; x++) {
        CHECK(t.isEmpty(x));
    }
}

TEST("render/chart: one point alone is visible") {
    TestCanvas t(10, 11);
    chart::drawTrace(t.canvas, { NONE, point(4, 5), NONE }, Scale::fromRange(0, 10, 0, 11), 1.5f, t.white);
    CHECK(!t.isEmpty(4));
    CHECK(t.isEmpty(7));
}

TEST("render/chart: a step change is joined, a value out of the range is clipped") {
    TestCanvas t(20, 21);
    std::vector<Point> points;
    for (int x = 0; x < 20; x++) {
        points.push_back(point(x, x < 10 ? 2.0f : x < 15 ? 8.0f : 1e30f));
    }
    chart::drawTrace(t.canvas, points, Scale::fromRange(0, 10, 0, 21), 1, t.white);
    // between the columns 9 and 10 the line goes from the row 16 to the row 4
    CHECK(t.column(9)[12] != '.' || t.column(10)[12] != '.');
    CHECK_EQ(t.column(12)[4], '#');
    CHECK(t.isEmpty(18));
}

TEST("render/chart: a wide point is a step, wide samples are joined and have dots") {
    Scale scale = Scale::fromRange(0, 10, 0, 21);
    TestCanvas step(40, 21);
    chart::drawTrace(step.canvas, { { 0, 20, 2, 2, 2, false }, { 20, 40, 8, 8, 8, false } }, scale, 1, step.white);
    CHECK_EQ(step.column(3)[16], '#');
    CHECK_EQ(step.column(17)[16], '#');
    CHECK_EQ(step.column(22)[4], '#');

    TestCanvas samples(40, 21);
    chart::drawTrace(samples.canvas, { { 0, 20, 2, 2, 2, true }, { 20, 40, 8, 8, 8, true } }, scale, 1, samples.white);
    // the dots in the middle of the samples, a slope between them
    CHECK(samples.isEmpty(3));
    CHECK_EQ(samples.column(10)[16], '#');
    CHECK_EQ(samples.column(10)[15], '#');
    CHECK_EQ(samples.column(29)[4], '#');
    CHECK(samples.column(20)[10] != '.');
}

TEST("render/chart: without the average the line goes through the min and the max in the full color") {
    TestCanvas t(20, 21);
    std::vector<Point> points;
    for (int x = 0; x < 20; x++) {
        points.push_back({ (float)x, x + 1.0f, 2, 8, NAN, false });
    }
    chart::drawTrace(t.canvas, points, Scale::fromRange(0, 10, 0, 21), 1.5f, t.white);
    CHECK_EQ(t.column(10)[10], '#');
    CHECK_EQ(t.column(10)[5], '#');
    CHECK_EQ(t.column(10)[15], '#');
    CHECK_EQ(t.column(10)[1], '.');
    CHECK_EQ(t.column(10)[19], '.');
}

TEST("render/chart: a digital signal: the levels, the edges, a change in the point, a gap") {
    TestCanvas t(8, 20);
    auto bits = [](int x, float andBits, float orBits) { return Point{ (float)x, x + 1.0f, andBits, orBits, NAN, false }; };
    std::vector<Point> points = { bits(0, 0, 0), bits(1, 4, 4), bits(2, 4, 4), bits(3, 0, 4), bits(4, 0, 0), bits(6, 4, 4) };
    // the lane 5 .. 14, the margin 2
    chart::drawBits(t.canvas, points, 2, 5, 10, t.white);
    CHECK_EQ(t.column(0), "............#.......");
    CHECK_EQ(t.column(1), ".......######.......");
    CHECK_EQ(t.column(2), ".......#............");
    CHECK_EQ(t.column(3), ".......######.......");
    CHECK_EQ(t.column(4), "............#.......");
    CHECK(t.isEmpty(5));
    CHECK_EQ(t.column(6), ".......#............");

    // another bit is always low
    TestCanvas other(8, 20);
    chart::drawBits(other.canvas, points, 1, 5, 10, other.white);
    CHECK_EQ(other.column(2), "............#.......");
}

TEST("render/chart: a digital signal with more points in a column shows the change") {
    TestCanvas t(4, 10);
    std::vector<Point> points = { { 0, 1, 0, 0, NAN, false }, { 1, 1.5f, 1, 1, NAN, false }, { 1.5f, 2, 0, 0, NAN, false }, { 2, 3, 0, 0, NAN, false } };
    chart::drawBits(t.canvas, points, 0, 0, 10, t.white);
    CHECK_EQ(t.column(1), "..######..");
    CHECK_EQ(t.column(2), ".......#..");
}

TEST("render/chart: a dense line fills its pixel columns") {
    TestCanvas t(40, 20);
    std::vector<Point> points;
    for (int x = 0; x < 40; x++) {
        if (x < 20 || x >= 25) {
            points.push_back(point(x, x % 2 ? 2.0f : 8.0f));
        }
    }
    // 2 .. 8 is from the row 15.7 to the row 4.3
    chart::drawTrace(t.canvas, points, Scale::fromRange(0, 10, 0, 20), 1, t.white);
    for (int x : { 1, 10, 18, 26, 38 }) {
        auto c = t.column(x);
        CHECK_EQ(c.find_first_not_of('.'), (size_t)3);
        CHECK_EQ(c.find_last_not_of('.'), (size_t)16);
        CHECK_EQ(c.substr(4, 12), "############");
    }
    CHECK(t.isEmpty(20));
    CHECK(t.isEmpty(24));

    // out of the range: up to the edges
    chart::drawTrace(t.canvas, points, Scale::fromRange(4, 6, 0, 20), 1, t.white);
    CHECK_EQ(t.column(10), "####################");
}
