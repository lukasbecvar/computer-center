// font, chart axes and treemap layout
#include "ui/font.hpp"
#include "ui/font_data.hpp"
#include "ui/treemap.hpp"
#include "ui/units.hpp"
#include <gtest/gtest.h>
#include <cmath>
#include <limits>

using namespace computer_center::ui;

TEST(Axis, StaysReadableForEveryRange)
{
    for (const Unit unit : {Unit::Percent, Unit::Celsius, Unit::BytesPerSecond, Unit::Megahertz, Unit::Count})
    {
        for (double high = 1e-3; high < 1e15; high *= 7.3)
        {
            for (const double low : {0.0, high * 0.5, high * 0.999})
            {
                const Axis axis = computeAxis(low, high, unit);
                EXPECT_LE(axis.tickCount(), 12) << low << ".." << high;
                EXPECT_GE(axis.tickCount(), 2);
                EXPECT_LE(axis.min, low + 1e-9 + high * 1e-9);
                EXPECT_GE(axis.max, high - high * 1e-6);
            }
        }
    }
}

TEST(Axis, TenGigabytesPerSecond)
{
    const Axis axis = computeAxis(0.0, 10e9, Unit::BytesPerSecond);
    EXPECT_LE(axis.tickCount(), 7);
    EXPECT_EQ(formatAxisValue(axis.max, axis.step, Unit::BytesPerSecond), "10 GiB/s");
}

TEST(Axis, SurvivesNonsense)
{
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_LE(computeAxis(nan, 5.0, Unit::Percent).tickCount(), 12);
    EXPECT_LE(computeAxis(0.0, inf, Unit::Percent).tickCount(), 12);
    EXPECT_LE(computeAxis(5.0, 5.0, Unit::Percent).tickCount(), 12);
    EXPECT_LE(computeAxis(9.0, -9.0, Unit::Celsius).tickCount(), 12);
}

TEST(Font, HasCzechAndMoreForAllSizes)
{
    const std::string_view text = "P\xC5\x99\xC3\xADli\xC5\xA1 \xC5\xBElu\xC5\xA5ou\xC4\x8Dk\xC3\xBD k\xC5\xAF\xC5\x88 \xC3\xBAp\xC4\x9Bl \xC4\x8F\xC3\xA1""belsk\xC3\xA9 \xC3\xB3""dy \xC2\xB0 \xE2\x80\xA6 \xE2\x86\x92 \xE2\x88\x92";
    const std::string_view foreign = "\xD0\x96\xCE\xA9"; // file names; headings are always English
    const std::uint32_t fallback = 0xFFFFFF; // certainly not in the font
    for (const float size : {11.0F, 12.0F, 13.0F, 15.0F, 20.0F, 22.0F})
    {
        const auto& font = fontForSize(size);
        for (std::size_t i = 0; i < text.size();)
        {
            const auto code = decodeUtf8(text, i);
            EXPECT_NE(findGlyph(font, code), findGlyph(font, fallback)) << std::hex << code;
        }
        for (std::size_t i = 0; size <= 15.0F && i < foreign.size();)
        {
            EXPECT_NE(findGlyph(font, decodeUtf8(foreign, i)), findGlyph(font, fallback));
        }
    }
}

TEST(Font, BrokenUtf8DoesNotLoop)
{
    const std::string_view broken = "\xC5\xF0\x9F\x80 \xFF";
    std::size_t steps = 0;
    for (std::size_t i = 0; i < broken.size(); ++steps)
    {
        (void)decodeUtf8(broken, i);
        ASSERT_LT(steps, broken.size() + 1);
    }
}

TEST(Treemap, FillsTheAreaProportionally)
{
    const Rect area{10.0F, 20.0F, 400.0F, 300.0F};
    const std::vector<double> weights = {60, 30, 20, 20, 10, 5, 3, 1, 1, 0};
    const auto rects = layoutTreemap(area, weights);
    ASSERT_EQ(rects.size(), weights.size());
    double total = 0.0;
    for (std::size_t i = 0; i < rects.size(); ++i)
    {
        const double size = static_cast<double>(rects[i].w) * static_cast<double>(rects[i].h);
        total += size;
        EXPECT_NEAR(size, weights[i] / 150.0 * 120000.0, 5.0);
        if (weights[i] > 0.0)
        {
            EXPECT_GE(rects[i].x, area.x - 0.1F);
            EXPECT_LE(rects[i].right(), area.right() + 0.1F);
            EXPECT_LE(rects[i].bottom(), area.bottom() + 0.1F);
        }
    }
    EXPECT_NEAR(total, 120000.0, 20.0);
    EXPECT_TRUE(layoutTreemap(area, {}).empty());
    EXPECT_EQ(layoutTreemap(area, {0.0, 0.0}).size(), 2U);
}
