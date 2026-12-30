#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <limits>

#include "liquid_glass_layout.h"
#include "taskbar_tree_rules.h"
#include "xaml_tap_protocol.h"

namespace {

using namespace prism::core::xaml_tap;

TEST_CASE("Tap style packing round-trips RGB and quantized opacity") {
    for (const double opacity : {0.0, 0.25, 0.5, 0.65, 1.0}) {
        const LPARAM packed = PackStyle(0x112233u, opacity);
        std::uint32_t rgb = 0;
        double unpacked = 0.0;
        UnpackStyle(packed, rgb, unpacked);

        REQUIRE(rgb == 0x112233u);
        REQUIRE(std::abs(unpacked - opacity) <= (1.0 / 65535.0));
    }
}

TEST_CASE("Tap style packing masks RGB to 24 bits and clamps opacity") {
    {
        const LPARAM packed = PackStyle(0xFFABCDEFu, 0.5);
        std::uint32_t rgb = 0;
        double opacity = 0.0;
        UnpackStyle(packed, rgb, opacity);
        REQUIRE(rgb == 0x00ABCDEFu);
    }

    {
        const LPARAM packed = PackStyle(0x010203u, -1.0);
        std::uint32_t rgb = 0;
        double opacity = 1.0;
        UnpackStyle(packed, rgb, opacity);
        REQUIRE(opacity == 0.0);
    }

    {
        const LPARAM packed = PackStyle(0x010203u, 2.0);
        std::uint32_t rgb = 0;
        double opacity = 0.0;
        UnpackStyle(packed, rgb, opacity);
        REQUIRE(opacity == 1.0);
    }

    for (const double invalid : {std::numeric_limits<double>::quiet_NaN(),
                                 std::numeric_limits<double>::infinity(),
                                 -std::numeric_limits<double>::infinity()}) {
        const LPARAM packed = PackStyle(0x010203u, invalid);
        std::uint32_t rgb = 0;
        double opacity = 1.0;
        UnpackStyle(packed, rgb, opacity);
        REQUIRE(rgb == 0x010203u);
        REQUIRE(opacity == 0.0);
    }
}

TEST_CASE("Optical recipes scale proportionally from zero opacity") {
    for (const FillMode mode : {FillMode::Blur, FillMode::Acrylic}) {
        const OpticalRecipe atZero = ComputeOpticalRecipe(mode, 0.0);
        REQUIRE(atZero.tintOpacity == 0.0);
        REQUIRE(atZero.tintLuminosityOpacity == 0.0);

        const OpticalRecipe negative = ComputeOpticalRecipe(mode, -0.5);
        REQUIRE(negative.tintOpacity == 0.0);
        REQUIRE(negative.tintLuminosityOpacity == 0.0);

        const OpticalRecipe nanRecipe =
            ComputeOpticalRecipe(mode, std::numeric_limits<double>::quiet_NaN());
        REQUIRE(nanRecipe.tintOpacity == 0.0);
        REQUIRE(nanRecipe.tintLuminosityOpacity == 0.0);
    }
}

TEST_CASE("Blur optical recipe scales progressively to a velvety matte with no stroke") {
    const OpticalRecipe atZero = ComputeOpticalRecipe(FillMode::Blur, 0.0);
    REQUIRE(atZero.tintOpacity == 0.0);
    REQUIRE(atZero.tintLuminosityOpacity == 0.0);
    REQUIRE_FALSE(atZero.usesStroke);

    const OpticalRecipe atQuarter = ComputeOpticalRecipe(FillMode::Blur, 0.25);
    REQUIRE(std::abs(atQuarter.tintOpacity - 0.1625) <= 1e-9);
    REQUIRE(std::abs(atQuarter.tintLuminosityOpacity - 0.1375) <= 1e-9);

    const OpticalRecipe midpoint = ComputeOpticalRecipe(FillMode::Blur, 0.5);
    REQUIRE(std::abs(midpoint.tintOpacity - 0.325) <= 1e-9);
    REQUIRE(std::abs(midpoint.tintLuminosityOpacity - 0.275) <= 1e-9);
    REQUIRE_FALSE(midpoint.usesStroke);

    const OpticalRecipe atOne = ComputeOpticalRecipe(FillMode::Blur, 1.0);
    REQUIRE(std::abs(atOne.tintOpacity - 0.65) <= 1e-9);
    REQUIRE(std::abs(atOne.tintLuminosityOpacity - 0.55) <= 1e-9);
    REQUIRE_FALSE(atOne.usesStroke);

    const OpticalRecipe outOfRange = ComputeOpticalRecipe(FillMode::Blur, 4.0);
    REQUIRE(std::abs(outOfRange.tintOpacity - 0.65) <= 1e-9);
    REQUIRE(std::abs(outOfRange.tintLuminosityOpacity - 0.55) <= 1e-9);
}

TEST_CASE("Acrylic optical recipe scales progressively while keeping crystalline stroke") {
    const OpticalRecipe atZero = ComputeOpticalRecipe(FillMode::Acrylic, 0.0);
    REQUIRE(atZero.tintOpacity == 0.0);
    REQUIRE(atZero.tintLuminosityOpacity == 0.0);
    REQUIRE(atZero.usesStroke);

    const OpticalRecipe midpoint = ComputeOpticalRecipe(FillMode::Acrylic, 0.5);
    REQUIRE(std::abs(midpoint.tintOpacity - 0.225) <= 1e-9);
    REQUIRE(std::abs(midpoint.tintLuminosityOpacity - 0.09) <= 1e-9);
    REQUIRE(midpoint.usesStroke);

    const OpticalRecipe atOne = ComputeOpticalRecipe(FillMode::Acrylic, 1.0);
    REQUIRE(std::abs(atOne.tintOpacity - 0.45) <= 1e-9);
    REQUIRE(std::abs(atOne.tintLuminosityOpacity - 0.18) <= 1e-9);
    REQUIRE(atOne.usesStroke);

    for (const double slider : {0.0, 0.5, 1.0}) {
        const OpticalRecipe blur = ComputeOpticalRecipe(FillMode::Blur, slider);
        const OpticalRecipe acrylic = ComputeOpticalRecipe(FillMode::Acrylic, slider);
        if (slider == 0.0) {
            REQUIRE(blur.tintOpacity == acrylic.tintOpacity);
            REQUIRE(blur.tintLuminosityOpacity == acrylic.tintLuminosityOpacity);
        } else {
            REQUIRE(blur.tintOpacity > acrylic.tintOpacity);
            REQUIRE(blur.tintLuminosityOpacity > acrylic.tintLuminosityOpacity);
        }
        REQUIRE_FALSE(blur.usesStroke);
        REQUIRE(acrylic.usesStroke);
    }
}

TEST_CASE("Acrylic stroke contrasts with tint brightness") {
    REQUIRE(ComputeAcrylicStrokeArgb(0x202020u) == kAcrylicStrokeOnDarkTintArgb);
    REQUIRE(ComputeAcrylicStrokeArgb(0x163A66u) == kAcrylicStrokeOnDarkTintArgb);
    REQUIRE(ComputeAcrylicStrokeArgb(0xE8EEF5u) == kAcrylicStrokeOnLightTintArgb);
    REQUIRE(ComputeAcrylicStrokeArgb(0xFFFFFFu) == kAcrylicStrokeOnLightTintArgb);
    REQUIRE(((ComputeAcrylicStrokeArgb(0x202020u) >> 24) & 0xFFu) == kAcrylicStrokeAlpha);
    REQUIRE_FALSE(IsLightTint(0x202020u));
    REQUIRE(IsLightTint(0xE8EEF5u));
}

TEST_CASE("Fallback alpha follows effective tint opacity") {
    REQUIRE(ComputeFallbackAlpha(FillMode::Blur, 0.0) == 0);
    REQUIRE(ComputeFallbackAlpha(FillMode::Acrylic, 0.0) == 0);
    REQUIRE(ComputeFallbackAlpha(FillMode::Blur, 0.325) == 83);
    REQUIRE(ComputeFallbackAlpha(FillMode::Blur, 0.65) == 166);
    REQUIRE(ComputeFallbackAlpha(FillMode::Acrylic, 0.225) == 57);
    REQUIRE(ComputeFallbackAlpha(FillMode::Acrylic, 0.45) == 115);
    REQUIRE(ComputeFallbackAlpha(FillMode::Clear, 0.90) == 0);
}

TEST_CASE("Liquid Glass optical recipes scale from zero with ultra-transparent tint") {
    REQUIRE(IsLiquidGlassMode(FillMode::LiquidGlassLight));
    REQUIRE(IsLiquidGlassMode(FillMode::LiquidGlassDark));
    REQUIRE_FALSE(IsLiquidGlassMode(FillMode::Default));
    REQUIRE_FALSE(IsLiquidGlassMode(FillMode::Clear));
    REQUIRE_FALSE(IsLiquidGlassMode(FillMode::Blur));
    REQUIRE_FALSE(IsLiquidGlassMode(FillMode::Acrylic));

    REQUIRE(LiquidGlassTintRgb(FillMode::LiquidGlassLight) == kLiquidGlassLightTintRgb);
    REQUIRE(LiquidGlassTintRgb(FillMode::LiquidGlassDark) == kLiquidGlassDarkTintRgb);
    REQUIRE(LiquidGlassTintRgb(FillMode::Acrylic) == 0u);
    REQUIRE(kLiquidGlassLightTintRgb == 0xFFFFFFu);
    REQUIRE(kLiquidGlassDarkTintRgb == 0x0B0E14u);

    REQUIRE(kLiquidGlassSpecularStrokeThickness == 1.8);
    REQUIRE(kLiquidGlassInnerBevelStrokeThickness == 1.0);
    REQUIRE(kLiquidGlassPillStrokeThickness == 1.2);
    REQUIRE(kLiquidGlassElevationZ == 16.0);

    for (const FillMode mode : {FillMode::LiquidGlassLight, FillMode::LiquidGlassDark}) {
        const OpticalRecipe atZero = ComputeOpticalRecipe(mode, 0.0);
        REQUIRE(atZero.tintOpacity == 0.0);
        REQUIRE(atZero.tintLuminosityOpacity == 0.0);
        REQUIRE(atZero.usesStroke);

        const OpticalRecipe negative = ComputeOpticalRecipe(mode, -0.5);
        REQUIRE(negative.tintOpacity == 0.0);
        REQUIRE(negative.tintLuminosityOpacity == 0.0);

        const OpticalRecipe nanRecipe =
            ComputeOpticalRecipe(mode, std::numeric_limits<double>::quiet_NaN());
        REQUIRE(nanRecipe.tintOpacity == 0.0);
        REQUIRE(nanRecipe.tintLuminosityOpacity == 0.0);
    }

    const OpticalRecipe lightMid = ComputeOpticalRecipe(FillMode::LiquidGlassLight, 0.5);
    REQUIRE(std::abs(lightMid.tintOpacity - 0.03) <= 1e-9);
    REQUIRE(std::abs(lightMid.tintLuminosityOpacity - 0.075) <= 1e-9);
    REQUIRE(lightMid.usesStroke);

    const OpticalRecipe lightSixtyFive = ComputeOpticalRecipe(FillMode::LiquidGlassLight, 0.65);
    REQUIRE(std::abs(lightSixtyFive.tintOpacity - 0.039) <= 1e-9);
    REQUIRE(std::abs(lightSixtyFive.tintLuminosityOpacity - 0.0975) <= 1e-9);

    const OpticalRecipe lightFull = ComputeOpticalRecipe(FillMode::LiquidGlassLight, 1.0);
    REQUIRE(std::abs(lightFull.tintOpacity - 0.06) <= 1e-9);
    REQUIRE(std::abs(lightFull.tintLuminosityOpacity - 0.15) <= 1e-9);
    REQUIRE(lightFull.usesStroke);

    const OpticalRecipe darkMid = ComputeOpticalRecipe(FillMode::LiquidGlassDark, 0.5);
    REQUIRE(std::abs(darkMid.tintOpacity - 0.07) <= 1e-9);
    REQUIRE(std::abs(darkMid.tintLuminosityOpacity - 0.09) <= 1e-9);
    REQUIRE(darkMid.usesStroke);

    const OpticalRecipe darkFull = ComputeOpticalRecipe(FillMode::LiquidGlassDark, 4.0);
    REQUIRE(std::abs(darkFull.tintOpacity - 0.14) <= 1e-9);
    REQUIRE(std::abs(darkFull.tintLuminosityOpacity - 0.18) <= 1e-9);
    REQUIRE(darkFull.usesStroke);

    REQUIRE(ComputeFallbackAlpha(FillMode::LiquidGlassLight, lightFull.tintOpacity) == 15);
    REQUIRE(ComputeFallbackAlpha(FillMode::LiquidGlassDark, darkFull.tintOpacity) == 36);
}

TEST_CASE("Liquid Glass outer specular rim peaks on both corners and softens in the middle") {
    REQUIRE(kLiquidGlassSpecularStopCount == 3);
    REQUIRE(kLiquidGlassSpecularRgb == 0xFFFFFFu);
    REQUIRE(kLiquidGlassSpecularPeakAlpha == 0xF5u);
    REQUIRE(kLiquidGlassSpecularLightMidAlpha == 0x40u);
    REQUIRE(kLiquidGlassSpecularDarkMidAlpha == 0x28u);

    for (const FillMode mode : {FillMode::LiquidGlassLight, FillMode::LiquidGlassDark}) {
        const std::uint8_t topLeft = LiquidGlassSpecularAlpha(mode, 0.0);
        const std::uint8_t upperMid = LiquidGlassSpecularAlpha(mode, 0.25);
        const std::uint8_t center = LiquidGlassSpecularAlpha(mode, 0.5);
        const std::uint8_t lowerMid = LiquidGlassSpecularAlpha(mode, 0.75);
        const std::uint8_t bottomRight = LiquidGlassSpecularAlpha(mode, 1.0);

        REQUIRE(topLeft == 0xF5);
        REQUIRE(bottomRight == 0xF5);
        REQUIRE(topLeft > upperMid);
        REQUIRE(upperMid > center);
        REQUIRE(lowerMid > center);
        REQUIRE(bottomRight > lowerMid);
        REQUIRE(topLeft == bottomRight);
        REQUIRE(upperMid == lowerMid);
        REQUIRE(LiquidGlassSpecularAlpha(mode, -1.0) == topLeft);
        REQUIRE(LiquidGlassSpecularAlpha(mode, 2.0) == bottomRight);
    }

    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 0.0) ==
            LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 0.0));
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 0.5) == 0x40);
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 0.5) == 0x28);
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 0.25) >
            LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 0.25));
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 0.75) >
            LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 0.75));
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 1.0) ==
            LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 1.0));
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::Acrylic, 0.0) == 0);
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::Default, 0.5) == 0);
}

TEST_CASE("Liquid Glass inner bevel defines inverted stroke and vertical fill stops") {
    REQUIRE(kLiquidGlassBevelStopCount == 3);
    REQUIRE(kLiquidGlassBevelStopOffsets[0] == 0.0);
    REQUIRE(kLiquidGlassBevelStopOffsets[1] == 0.5);
    REQUIRE(kLiquidGlassBevelStopOffsets[2] == 1.0);

    REQUIRE(kLiquidGlassInnerBevelStrokeStops[0] == 0x38000000u);
    REQUIRE(kLiquidGlassInnerBevelStrokeStops[1] == 0x00000000u);
    REQUIRE(kLiquidGlassInnerBevelStrokeStops[2] == 0x85FFFFFFu);

    REQUIRE(kLiquidGlassInnerBevelFillStops[0] == 0x2AFFFFFFu);
    REQUIRE(kLiquidGlassInnerBevelFillStops[1] == 0x00FFFFFFu);
    REQUIRE(kLiquidGlassInnerBevelFillStops[2] == 0x18000000u);

    REQUIRE(kLiquidGlassPillStrokeArgb == 0xCCFFFFFFu);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::LiquidGlassLight) == 0x24FFFFFFu);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::LiquidGlassLight) == kLiquidGlassPillFillArgbLight);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::LiquidGlassDark) == 0x18FFFFFFu);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::LiquidGlassDark) == kLiquidGlassPillFillArgbDark);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::Acrylic) == 0u);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::Default) == 0u);
}

TEST_CASE("Liquid Glass inner bevel sits 1.8 px inside the outer capsule") {
    REQUIRE(kLiquidGlassInnerBevelInset == 1.8);
    REQUIRE(kLiquidGlassPillInset == 3.0);

    const CapsuleLayout outer{788.0, 4.0, 344.0, 40.0, 20.0, 4.0};
    const CapsuleLayout inner = ComputeInnerBevelLayout(outer);
    REQUIRE(std::abs(inner.width - 340.4) <= 1e-9);
    REQUIRE(std::abs(inner.height - 36.4) <= 1e-9);
    REQUIRE(std::abs(inner.left - 789.8) <= 1e-9);
    REQUIRE(std::abs(inner.top - 5.8) <= 1e-9);
    REQUIRE(std::abs(inner.bottom - 5.8) <= 1e-9);
    REQUIRE(std::abs(inner.radius - 18.2) <= 1e-9);
    REQUIRE(std::abs(inner.radius - (inner.height / 2.0)) <= 1e-9);

    const CapsuleLayout noInset = ComputeInnerBevelLayout(outer, -1.0);
    REQUIRE(std::abs(noInset.width - outer.width) <= 1e-9);
    REQUIRE(std::abs(noInset.height - outer.height) <= 1e-9);
    REQUIRE(std::abs(noInset.radius - outer.radius) <= 1e-9);

    REQUIRE(ComputeInnerBevelLayout(CapsuleLayout{}).width == 0.0);
    REQUIRE(ComputeInnerBevelLayout(CapsuleLayout{0.0, 0.0, 3.0, 3.0, 1.5, 0.0}).width == 0.0);
}

TEST_CASE("Liquid Glass inner pill hugs the active button inside the capsule") {
    const CapsuleLayout capsule{788.0, 4.0, 344.0, 40.0, 20.0, 4.0};
    const PillLayout pill = ComputePillLayout(capsule, 800.0, 848.0);
    REQUIRE(std::abs(pill.left - 800.0) <= 1e-9);
    REQUIRE(std::abs(pill.top - 7.0) <= 1e-9);
    REQUIRE(std::abs(pill.bottom - 7.0) <= 1e-9);
    REQUIRE(std::abs(pill.height - 34.0) <= 1e-9);
    REQUIRE(std::abs(pill.width - 48.0) <= 1e-9);
    REQUIRE(std::abs(pill.radius - 17.0) <= 1e-9);
    REQUIRE(std::abs(pill.radius - (pill.height / 2.0)) <= 1e-9);
    REQUIRE(IsUsablePill(pill));

    const PillLayout leftEdge = ComputePillLayout(capsule, 780.0, 820.0);
    REQUIRE(std::abs(leftEdge.left - 791.0) <= 1e-9);
    REQUIRE(std::abs(leftEdge.width - 40.0) <= 1e-9);

    const PillLayout rightEdge = ComputePillLayout(capsule, 1140.0, 1180.0);
    REQUIRE(std::abs((rightEdge.left + rightEdge.width) - (capsule.left + capsule.width - 3.0)) <= 1e-9);

    const PillLayout clamped = ComputePillLayout(capsule, 700.0, 1200.0);
    REQUIRE(std::abs(clamped.width - (capsule.width - 6.0)) <= 1e-9);
    REQUIRE(std::abs(clamped.left - (capsule.left + 3.0)) <= 1e-9);

    REQUIRE_FALSE(IsUsablePill(ComputePillLayout(capsule, 800.0, 800.0)));
    REQUIRE_FALSE(IsUsablePill(ComputePillLayout(capsule, 900.0, 800.0)));
    REQUIRE_FALSE(IsUsablePill(
        ComputePillLayout(capsule, std::numeric_limits<double>::quiet_NaN(), 848.0)));
    REQUIRE_FALSE(IsUsablePill(ComputePillLayout(CapsuleLayout{}, 800.0, 848.0)));

    const PillLayout from{800.0, 7.0, 48.0, 34.0, 17.0, 7.0};
    const PillLayout to{852.0, 7.0, 48.0, 34.0, 17.0, 7.0};
    const PillLayout midpoint = InterpolatePillLayout(from, to, 0.5);
    REQUIRE(std::abs(midpoint.left - 845.5) <= 1e-9);
    REQUIRE(std::abs(midpoint.width - 48.0) <= 1e-9);
    REQUIRE(std::abs(midpoint.radius - 17.0) <= 1e-9);
    REQUIRE(InterpolatePillLayout(from, to, 1.0).left == to.left);
}

TEST_CASE("Capsule layout hugs measured icons with 12px padding, floating margin and half-height radius") {
    const CapsuleLayout layout = ComputeCapsuleLayout(1920.0, 48.0, 800.0, 1120.0);
    REQUIRE(std::abs(layout.width - 344.0) <= 1e-9);
    REQUIRE(std::abs(layout.height - 40.0) <= 1e-9);
    REQUIRE(std::abs(layout.radius - 20.0) <= 1e-9);
    REQUIRE(std::abs(layout.top - 4.0) <= 1e-9);
    REQUIRE(std::abs(layout.bottom - 4.0) <= 1e-9);
    REQUIRE(std::abs(layout.left - 788.0) <= 1e-9);
    REQUIRE(layout.radius == layout.height / 2.0);
    REQUIRE(std::abs(layout.width - ((1120.0 - 800.0) + 24.0)) <= 1e-9);
    REQUIRE(std::abs(layout.left - (800.0 - 12.0)) <= 1e-9);

    const CapsuleLayout offCenter = ComputeCapsuleLayout(1920.0, 48.0, 100.0, 260.0);
    REQUIRE(std::abs(offCenter.left - 88.0) <= 1e-9);
    REQUIRE(std::abs(offCenter.width - 184.0) <= 1e-9);
}

TEST_CASE("Capsule layout clamps inside the parent and rejects invalid input") {
    const CapsuleLayout narrow = ComputeCapsuleLayout(1920.0, 48.0, 500.0, 520.0);
    REQUIRE(std::abs(narrow.width - 44.0) <= 1e-9);
    REQUIRE(std::abs(narrow.left - 488.0) <= 1e-9);

    const CapsuleLayout nearEdge = ComputeCapsuleLayout(1920.0, 48.0, 10.0, 60.0);
    REQUIRE(nearEdge.left == 0.0);
    REQUIRE(std::abs(nearEdge.width - 74.0) <= 1e-9);

    const CapsuleLayout clamped = ComputeCapsuleLayout(300.0, 48.0, 20.0, 280.0);
    REQUIRE(clamped.left >= 0.0);
    REQUIRE(clamped.left + clamped.width <= 300.0 + 1e-9);

    const CapsuleLayout widerThanParent = ComputeCapsuleLayout(300.0, 48.0, 10.0, 290.0);
    REQUIRE(widerThanParent.left == 0.0);
    REQUIRE(std::abs(widerThanParent.width - 300.0) <= 1e-9);

    const CapsuleLayout tinyParent = ComputeCapsuleLayout(60.0, 48.0, 20.0, 40.0);
    REQUIRE(tinyParent.width <= 60.0 + 1e-9);
    REQUIRE(tinyParent.radius == tinyParent.height / 2.0);

    const CapsuleLayout zeroMarginHeight = ComputeCapsuleLayout(300.0, 6.0, 100.0, 200.0);
    REQUIRE(zeroMarginHeight.top == 0.0);
    REQUIRE(zeroMarginHeight.bottom == 0.0);
    REQUIRE(std::abs(zeroMarginHeight.height - 6.0) <= 1e-9);
    REQUIRE(std::abs(zeroMarginHeight.radius - 3.0) <= 1e-9);

    REQUIRE(ComputeCapsuleLayout(1920.0, 48.0, 200.0, 200.0).width == 0.0);
    REQUIRE(ComputeCapsuleLayout(1920.0, 48.0, 260.0, 200.0).width == 0.0);
    REQUIRE(ComputeCapsuleLayout(std::numeric_limits<double>::quiet_NaN(), 48.0, 200.0, 300.0).width == 0.0);
    REQUIRE(ComputeCapsuleLayout(1920.0, -1.0, 200.0, 300.0).width == 0.0);
}

TEST_CASE("Liquid Glass capsule animation eases out over 150 ms") {
    REQUIRE(kLiquidGlassAnimationDurationMs == 150.0);
    REQUIRE(EaseOutCubic(0.0) == 0.0);
    REQUIRE(EaseOutCubic(-1.0) == 0.0);
    REQUIRE(EaseOutCubic(1.0) == 1.0);
    REQUIRE(EaseOutCubic(2.0) == 1.0);
    REQUIRE(std::abs(EaseOutCubic(0.5) - 0.875) <= 1e-9);
    REQUIRE(EaseOutCubic(0.25) < EaseOutCubic(0.5));
    REQUIRE(EaseOutCubic(0.5) < EaseOutCubic(0.75));

    const CapsuleLayout from{100.0, 4.0, 200.0, 40.0, 20.0, 4.0};
    const CapsuleLayout to{80.0, 4.0, 260.0, 40.0, 20.0, 4.0};
    const CapsuleLayout midst = InterpolateCapsuleLayout(from, to, 0.5);
    REQUIRE(std::abs(midst.left - 82.5) <= 1e-9);
    REQUIRE(std::abs(midst.width - 252.5) <= 1e-9);
    REQUIRE(std::abs(midst.radius - 20.0) <= 1e-9);
    REQUIRE(std::abs(midst.bottom - 4.0) <= 1e-9);
    REQUIRE(InterpolateCapsuleLayout(from, to, 1.0).width == to.width);
}

TEST_CASE("Taskbar class rules accept only the main TaskbarFrame") {
    REQUIRE(IsMainTaskbarFrameClass(L"Taskbar.TaskbarFrame"));
    REQUIRE(IsMainTaskbarFrameClass(L"TaskbarFrame"));
    REQUIRE_FALSE(IsMainTaskbarFrameClass(L"Taskbar.TaskbarBackground"));
    REQUIRE_FALSE(IsMainTaskbarFrameClass(L"Taskbar.TaskbarFrameThumbnail"));
    REQUIRE_FALSE(IsMainTaskbarFrameClass(L"Taskbar.TaskbarFrameFlyout"));
    REQUIRE_FALSE(IsMainTaskbarFrameClass(L"Taskbar.TaskbarFramePopup"));
    REQUIRE_FALSE(IsMainTaskbarFrameClass(L"Taskbar.TaskbarFrameMenu"));
    REQUIRE_FALSE(IsMainTaskbarFrameClass(L"Taskbar.TaskListThumbnailView"));
    REQUIRE_FALSE(IsMainTaskbarFrameClass(L"Windows.UI.Xaml.Controls.Popup"));
    REQUIRE_FALSE(IsMainTaskbarFrameClass(L""));
}

TEST_CASE("Taskbar class rules classify center buttons and system tray markers") {
    REQUIRE(IsTaskbarCenterButtonClass(L"Taskbar.TaskListButton"));
    REQUIRE(IsTaskbarCenterButtonClass(L"Taskbar.ExperienceToggleButton"));
    REQUIRE(IsTaskbarCenterButtonClass(L"Taskbar.StartButton"));
    REQUIRE(IsTaskbarCenterButtonClass(L"Taskbar.SearchButton"));
    REQUIRE(IsTaskbarCenterButtonClass(L"Taskbar.TaskViewButton"));
    REQUIRE_FALSE(IsTaskbarCenterButtonClass(L"Taskbar.SystemTrayIcon"));
    REQUIRE_FALSE(IsTaskbarCenterButtonClass(L"Taskbar.ClockButton"));

    REQUIRE(IsTaskbarTrayMarkerClass(L"Taskbar.SystemTrayIcon"));
    REQUIRE(IsTaskbarTrayMarkerClass(L"Taskbar.ClockButton"));
    REQUIRE_FALSE(IsTaskbarTrayMarkerClass(L"Taskbar.TaskListButton"));

    REQUIRE(IsTaskbarButtonClass(L"Taskbar.TaskListButton"));
    REQUIRE(IsTaskbarButtonClass(L"Taskbar.ClockButton"));
    REQUIRE_FALSE(IsTaskbarButtonClass(L"Taskbar.TaskbarFrame"));
    REQUIRE_FALSE(IsTaskbarButtonClass(L"Taskbar.TaskListButtonPanel"));

    REQUIRE(IsTaskListButtonClass(L"Taskbar.TaskListButton"));
    REQUIRE(IsTaskListButtonClass(L"TaskListButton"));
    REQUIRE_FALSE(IsTaskListButtonClass(L"Taskbar.ExperienceToggleButton"));
    REQUIRE_FALSE(IsTaskListButtonClass(L"Taskbar.TaskListButtonPanel"));
    REQUIRE_FALSE(IsTaskListButtonClass(L"Taskbar.ClockButton"));

    REQUIRE(StartsWithIgnoreCase(L"ActiveNormal", L"active"));
    REQUIRE_FALSE(StartsWithIgnoreCase(L"InactiveNormal", L"Active"));
    REQUIRE(EqualsIgnoreCase(L"CommonStates", L"commonstates"));
    REQUIRE_FALSE(EqualsIgnoreCase(L"CommonStates", L"CommonState"));

    REQUIRE(IsActiveTaskbarVisualState(L"RunningIndicatorStates", L"ActiveRunningIndicator"));
    REQUIRE_FALSE(IsActiveTaskbarVisualState(L"RunningIndicatorStates", L"InactiveRunningIndicator"));
    REQUIRE_FALSE(IsActiveTaskbarVisualState(L"RunningIndicatorStates", L"NoRunningIndicator"));
    REQUIRE_FALSE(IsActiveTaskbarVisualState(L"RunningIndicatorStates", L"ActiveNormal"));

    REQUIRE(IsActiveCommonState(L"ActiveNormal"));
    REQUIRE(IsActiveCommonState(L"ActivePointerOver"));
    REQUIRE(IsActiveCommonState(L"ActivePressed"));
    REQUIRE_FALSE(IsActiveCommonState(L"InactiveNormal"));
    REQUIRE_FALSE(IsActiveCommonState(L"InactivePointerOver"));
    REQUIRE_FALSE(IsActiveCommonState(L"ActiveRunningIndicator"));
    REQUIRE_FALSE(IsActiveCommonState(L""));

    REQUIRE(IsActiveTaskbarVisualState(L"CommonStates", L"ActiveNormal"));
    REQUIRE(IsActiveTaskbarVisualState(L"CommonStates", L"ActivePressed"));
    REQUIRE_FALSE(IsActiveTaskbarVisualState(L"CommonStates", L"InactiveNormal"));
    REQUIRE_FALSE(IsActiveTaskbarVisualState(L"CommonStates", L"ActiveRunningIndicator"));
    REQUIRE_FALSE(IsActiveTaskbarVisualState(L"OtherStates", L"ActiveNormal"));
    REQUIRE_FALSE(IsActiveTaskbarVisualState(L"", L""));
    REQUIRE(IsActiveRunningIndicatorState(L"ActiveRunningIndicator"));
    REQUIRE_FALSE(IsActiveRunningIndicatorState(L"InactiveRunningIndicator"));

    REQUIRE(IsWithinTaskbarFrame(784.0, 1137.0, 1920.0));
    REQUIRE(IsWithinTaskbarFrame(0.0, 44.0, 1920.0));
    REQUIRE_FALSE(IsWithinTaskbarFrame(-10044.0, -10000.0, 1920.0));
    REQUIRE_FALSE(IsWithinTaskbarFrame(1900.0, 1944.0, 1920.0));
    REQUIRE_FALSE(IsWithinTaskbarFrame(std::numeric_limits<double>::quiet_NaN(), 100.0, 1920.0));
    REQUIRE_FALSE(IsWithinTaskbarFrame(10.0, 20.0, 0.0));
}

TEST_CASE("Tap reply encodes protocol version, tracked count and flags") {
    const DWORD_PTR available = MakeReply(3, true, false);
    REQUIRE(ReplyVersion(available) == kProtocolVersion);
    REQUIRE(ReplyTrackedCount(available) == 3);
    REQUIRE(ReplyTapStarted(available));
    REQUIRE_FALSE(ReplyUnsupported(available));

    const DWORD_PTR starting = MakeReply(0, false, false);
    REQUIRE(ReplyVersion(starting) == kProtocolVersion);
    REQUIRE(ReplyTrackedCount(starting) == 0);
    REQUIRE_FALSE(ReplyTapStarted(starting));
    REQUIRE_FALSE(ReplyUnsupported(starting));

    const DWORD_PTR unsupported = MakeReply(0xFFFFu, false, true);
    REQUIRE(ReplyVersion(unsupported) == kProtocolVersion);
    REQUIRE(ReplyTrackedCount(unsupported) == kReplyTrackedMask);
    REQUIRE_FALSE(ReplyTapStarted(unsupported));
    REQUIRE(ReplyUnsupported(unsupported));
}

} // namespace
