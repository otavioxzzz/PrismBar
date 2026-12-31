#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <limits>

#include "liquid_glass_layout.h"
#include "taskbar_tree_rules.h"
#include "xaml_tap_protocol.h"

namespace {

using namespace prism::core::xaml_tap;

TEST_CASE("Tap style packing round-trips RGB, quantized opacity, specular intensity and tray toggle") {
    for (const double opacity : {0.0, 0.25, 0.5, 0.65, 1.0}) {
        const LPARAM packed = PackStyle(0x112233u, opacity, 0.75, true);
        std::uint32_t rgb = 0;
        double unpacked = 0.0;
        double specular = 0.0;
        bool tray = false;
        UnpackStyle(packed, rgb, unpacked, specular, tray);

        REQUIRE(rgb == 0x112233u);
        REQUIRE(std::abs(unpacked - opacity) <= (1.0 / 65535.0));
        REQUIRE(std::abs(specular - 0.75) <= (1.0 / 255.0));
        REQUIRE(tray);
    }

    for (const double intensity : {0.0, 0.5, 1.0}) {
        const LPARAM packed = PackStyle(0x112233u, 0.5, intensity, false);
        std::uint32_t rgb = 0;
        double opacity = 0.0;
        double specular = 0.0;
        bool tray = true;
        UnpackStyle(packed, rgb, opacity, specular, tray);

        REQUIRE(std::abs(specular - intensity) <= (1.0 / 255.0));
        REQUIRE_FALSE(tray);
    }

    REQUIRE(kProtocolVersion == 3);
}

TEST_CASE("Tap style packing masks RGB to 24 bits and clamps all style fields") {
    {
        const LPARAM packed = PackStyle(0xFFABCDEFu, 0.5, 2.5, true);
        std::uint32_t rgb = 0;
        double opacity = 0.0;
        double specular = 0.0;
        bool tray = false;
        UnpackStyle(packed, rgb, opacity, specular, tray);
        REQUIRE(rgb == 0x00ABCDEFu);
        REQUIRE(specular == 1.0);
    }

    {
        const LPARAM packed = PackStyle(0x010203u, -1.0, -0.5, false);
        std::uint32_t rgb = 0;
        double opacity = 1.0;
        double specular = 1.0;
        bool tray = true;
        UnpackStyle(packed, rgb, opacity, specular, tray);
        REQUIRE(opacity == 0.0);
        REQUIRE(specular == 0.0);
        REQUIRE_FALSE(tray);
    }

    {
        const LPARAM packed = PackStyle(0x010203u, 2.0, 1.0, true);
        std::uint32_t rgb = 0;
        double opacity = 0.0;
        double specular = 0.0;
        bool tray = false;
        UnpackStyle(packed, rgb, opacity, specular, tray);
        REQUIRE(opacity == 1.0);
    }

    for (const double invalid : {std::numeric_limits<double>::quiet_NaN(),
                                 std::numeric_limits<double>::infinity(),
                                 -std::numeric_limits<double>::infinity()}) {
        const LPARAM packed = PackStyle(0x010203u, invalid, invalid, true);
        std::uint32_t rgb = 0;
        double opacity = 1.0;
        double specular = 1.0;
        bool tray = false;
        UnpackStyle(packed, rgb, opacity, specular, tray);
        REQUIRE(rgb == 0x010203u);
        REQUIRE(opacity == 0.0);
        REQUIRE(specular == 0.0);
        REQUIRE(tray);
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

    REQUIRE(kLiquidGlassSpecularStrokeThickness == 1.25);
    REQUIRE(kLiquidGlassInnerBevelStrokeThickness == 0.6);
    REQUIRE(kLiquidGlassPillStrokeThickness == 1.15);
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

TEST_CASE("Liquid Glass outer rim is a vertical organic gradient scaled by specular intensity") {
    REQUIRE(kLiquidGlassSpecularStopCount == 3);
    REQUIRE(kLiquidGlassSpecularStopOffsets[0] == 0.0);
    REQUIRE(kLiquidGlassSpecularStopOffsets[1] == 0.5);
    REQUIRE(kLiquidGlassSpecularStopOffsets[2] == 1.0);
    REQUIRE(kLiquidGlassSpecularStopsLight[0] == 0xA8FFFFFFu);
    REQUIRE(kLiquidGlassSpecularStopsLight[1] == 0x06FFFFFFu);
    REQUIRE(kLiquidGlassSpecularStopsLight[2] == 0x65FFFFFFu);
    REQUIRE(kLiquidGlassSpecularStopsDark[0] == 0x78FFFFFFu);
    REQUIRE(kLiquidGlassSpecularStopsDark[1] == 0x06FFFFFFu);
    REQUIRE(kLiquidGlassSpecularStopsDark[2] == 0x45FFFFFFu);
    REQUIRE(kLiquidGlassSpecularLightTopAlpha == 0xA8);
    REQUIRE(kLiquidGlassSpecularLightBaseAlpha == 0x65);
    REQUIRE(kLiquidGlassSpecularDarkTopAlpha == 0x78);
    REQUIRE(kLiquidGlassSpecularDarkBaseAlpha == 0x45);
    REQUIRE(kLiquidGlassSpecularSideAlpha == 0x06);

    for (const FillMode mode : {FillMode::LiquidGlassLight, FillMode::LiquidGlassDark}) {
        const bool light = mode == FillMode::LiquidGlassLight;
        const std::uint8_t top = light ? 0xA8 : 0x78;
        const std::uint8_t base = light ? 0x65 : 0x45;
        REQUIRE(LiquidGlassSpecularAlpha(mode, 0.0) == top);
        REQUIRE(LiquidGlassSpecularAlpha(mode, 0.5) == 0x06);
        REQUIRE(LiquidGlassSpecularAlpha(mode, 1.0) == base);
        REQUIRE(LiquidGlassSpecularAlpha(mode, 0.0) > LiquidGlassSpecularAlpha(mode, 1.0));
        REQUIRE(LiquidGlassSpecularAlpha(mode, 1.0) > LiquidGlassSpecularAlpha(mode, 0.5));
        REQUIRE(LiquidGlassSpecularAlpha(mode, 0.0) > LiquidGlassSpecularAlpha(mode, 0.25));
        REQUIRE(LiquidGlassSpecularAlpha(mode, 0.25) > LiquidGlassSpecularAlpha(mode, 0.5));
        REQUIRE(LiquidGlassSpecularAlpha(mode, 0.75) > LiquidGlassSpecularAlpha(mode, 0.5));
        REQUIRE(LiquidGlassSpecularAlpha(mode, -1.0) == top);
        REQUIRE(LiquidGlassSpecularAlpha(mode, 2.0) == base);

        REQUIRE(LiquidGlassSpecularAlpha(mode, 0.0, 0.5) == (light ? 0x54 : 0x3C));
        REQUIRE(LiquidGlassSpecularAlpha(mode, 0.5, 0.5) == 0x03);
        REQUIRE(LiquidGlassSpecularAlpha(mode, 1.0, 0.5) == (light ? 0x33 : 0x23));
        REQUIRE(LiquidGlassSpecularAlpha(mode, 0.0, 0.0) == 0);
        REQUIRE(LiquidGlassSpecularAlpha(mode, 0.5, 2.0) == 0x06);
        REQUIRE(LiquidGlassSpecularArgb(mode, 0.0, 0.5) ==
                (light ? 0x54FFFFFFu : 0x3CFFFFFFu));
        REQUIRE(LiquidGlassSpecularArgb(mode, 0.5, 0.0) == 0x00FFFFFFu);
    }

    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 0.0) >
            LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 0.0));
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 1.0) >
            LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 1.0));
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 0.5) ==
            LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 0.5));
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::Acrylic, 0.0) == 0);
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::Default, 0.5) == 0);
    REQUIRE(LiquidGlassSpecularArgb(FillMode::Acrylic, 0.0) == 0u);

    REQUIRE(ScaleArgbAlpha(0x60FFFFFFu, 0.5) == 0x30);
    REQUIRE(ScaleArgbAlpha(0x60FFFFFFu, 0.0) == 0);
    REQUIRE(ScaleArgbAlpha(0x60FFFFFFu, 2.0) == 0x60);
    REQUIRE(ScaleArgbIntensity(0x42FFFFFFu, 0.5) == 0x21FFFFFFu);
    REQUIRE(ScaleArgbIntensity(0x00FFFFFFu, 0.5) == 0x00FFFFFFu);
}

TEST_CASE("Liquid Glass convex lens and inner bevel define the expected gradient stops") {
    REQUIRE(kLiquidGlassConvexLensStopCount == 2);
    REQUIRE(kLiquidGlassConvexLensStopOffsets[0] == 0.0);
    REQUIRE(kLiquidGlassConvexLensStopOffsets[1] == 1.0);
    REQUIRE(kLiquidGlassConvexLensStops[0] == 0x42FFFFFFu);
    REQUIRE(kLiquidGlassConvexLensStops[1] == 0x00FFFFFFu);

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

    REQUIRE(kLiquidGlassPillStrokeStopCount == 3);
    REQUIRE(kLiquidGlassPillStrokeStopOffsets[0] == 0.0);
    REQUIRE(kLiquidGlassPillStrokeStopOffsets[1] == 0.5);
    REQUIRE(kLiquidGlassPillStrokeStopOffsets[2] == 1.0);
    REQUIRE(kLiquidGlassPillStrokeStops[0] == 0xB8FFFFFFu);
    REQUIRE(kLiquidGlassPillStrokeStops[1] == 0x38FFFFFFu);
    REQUIRE(kLiquidGlassPillStrokeStops[2] == 0x75FFFFFFu);

    REQUIRE(kLiquidGlassPillHighlightStopCount == 3);
    REQUIRE(kLiquidGlassPillHighlightStops[0] == 0x30FFFFFFu);
    REQUIRE(kLiquidGlassPillHighlightStops[1] == 0x00FFFFFFu);
    REQUIRE(kLiquidGlassPillHighlightStops[2] == 0x00FFFFFFu);

    REQUIRE(LiquidGlassPillFillArgb(FillMode::LiquidGlassLight) == 0x42FFFFFFu);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::LiquidGlassLight) == kLiquidGlassPillFillArgbLight);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::LiquidGlassDark) == 0x2EFFFFFFu);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::LiquidGlassDark) == kLiquidGlassPillFillArgbDark);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::Acrylic) == 0u);
    REQUIRE(LiquidGlassPillFillArgb(FillMode::Default) == 0u);

    REQUIRE(LiquidGlassHoverFillArgb(FillMode::LiquidGlassLight) == 0x1FFFFFFFu);
    REQUIRE(LiquidGlassHoverFillArgb(FillMode::LiquidGlassLight) == kLiquidGlassHoverFillArgbLight);
    REQUIRE(LiquidGlassHoverFillArgb(FillMode::LiquidGlassDark) == 0x14FFFFFFu);
    REQUIRE(LiquidGlassHoverFillArgb(FillMode::LiquidGlassDark) == kLiquidGlassHoverFillArgbDark);
    REQUIRE(LiquidGlassHoverFillArgb(FillMode::Acrylic) == 0u);

    REQUIRE(kLiquidGlassPointerHighlightPeakAlpha == 0x66);
    REQUIRE(kLiquidGlassShadowBlurRadius == 24.0f);
    REQUIRE(kLiquidGlassShadowOffsetY == 4.0f);
    REQUIRE(kLiquidGlassShadowOpacity == 0.30f);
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
    const CapsuleLayout capsule{788.0, 2.0, 344.0, 44.0, 22.0, 2.0};
    const PillLayout pill = ComputePillLayout(capsule, 800.0, 848.0);
    REQUIRE(std::abs(pill.left - 800.0) <= 1e-9);
    REQUIRE(std::abs(pill.top - 5.0) <= 1e-9);
    REQUIRE(std::abs(pill.bottom - 5.0) <= 1e-9);
    REQUIRE(std::abs(pill.height - 38.0) <= 1e-9);
    REQUIRE(std::abs(pill.width - 48.0) <= 1e-9);
    REQUIRE(std::abs(pill.radius - 19.0) <= 1e-9);
    REQUIRE(std::abs(pill.radius - (pill.height / 2.0)) <= 1e-9);
    REQUIRE(IsUsablePill(pill));

    const PillLayout highlight = ComputePillHighlightLayout(pill);
    REQUIRE(std::abs(highlight.left - (pill.left + 1.15)) <= 1e-9);
    REQUIRE(std::abs(highlight.top - (pill.top + 1.15)) <= 1e-9);
    REQUIRE(std::abs(highlight.width - (pill.width - 2.3)) <= 1e-9);
    REQUIRE(std::abs(highlight.height - (pill.height - 2.3)) <= 1e-9);
    REQUIRE(std::abs(highlight.radius - (highlight.height / 2.0)) <= 1e-9);
    REQUIRE(IsUsablePill(highlight));
    REQUIRE_FALSE(IsUsablePill(ComputePillHighlightLayout(PillLayout{})));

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
    const PillLayout atStart = InterpolatePillLayout(from, to, 1.0);
    REQUIRE(atStart.left == to.left);
    REQUIRE(atStart.width == to.width);
    REQUIRE(atStart.radius == to.radius);

    const PillLayout expanded = ExpandPillLayout(from, 2.0);
    REQUIRE(std::abs(expanded.left - 799.0) <= 1e-9);
    REQUIRE(std::abs(expanded.top - 6.0) <= 1e-9);
    REQUIRE(std::abs(expanded.bottom - 8.0) <= 1e-9);
    REQUIRE(std::abs(expanded.width - 50.0) <= 1e-9);
    REQUIRE(std::abs(expanded.height - 36.0) <= 1e-9);
    REQUIRE(std::abs(expanded.radius - 18.0) <= 1e-9);
    REQUIRE(expanded.radius == expanded.height / 2.0);
    REQUIRE(ExpandPillLayout(from, 0.0).width == from.width);
    REQUIRE(ExpandPillLayout(PillLayout{}, 2.0).width == 0.0);

    REQUIRE(PillMotionExpansionEnvelope(0.0) == 0.0);
    REQUIRE(PillMotionExpansionEnvelope(1.0) == 0.0);
    REQUIRE(PillMotionExpansionEnvelope(-0.5) == 0.0);
    REQUIRE(std::abs(PillMotionExpansionEnvelope(0.5) - 6.0) <= 1e-9);
    REQUIRE(PillMotionExpansionEnvelope(0.25) > 0.0);
    REQUIRE(PillMotionExpansionEnvelope(0.25) < PillMotionExpansionEnvelope(0.5));
    REQUIRE(PillMotionExpansionEnvelope(0.75) > 0.0);
    REQUIRE(PillMotionExpansionEnvelope(0.75) < PillMotionExpansionEnvelope(0.5));

    const PillLayout moving =
        InterpolatePillLayout(from, to, 0.5, true);
    REQUIRE(moving.width > from.width);
    REQUIRE(moving.height > from.height);
    REQUIRE(std::abs(moving.height - (from.height + PillMotionExpansionEnvelope(0.5))) <= 1e-9);
    REQUIRE(moving.radius == moving.height / 2.0);
    REQUIRE(InterpolatePillLayout(from, to, 1.0, true).width == to.width);
    REQUIRE(InterpolatePillLayout(from, to, 1.0, true).height == to.height);

    const PillLayout still = InterpolatePillLayout(from, to, 0.5, false);
    REQUIRE(still.width == from.width);
    REQUIRE(still.height == from.height);
}

TEST_CASE("Capsule layout hugs measured icons with 12px padding, floating margin and half-height radius") {
    const CapsuleLayout layout = ComputeCapsuleLayout(1920.0, 48.0, 800.0, 1120.0);
    REQUIRE(std::abs(layout.width - 344.0) <= 1e-9);
    REQUIRE(std::abs(layout.height - 44.0) <= 1e-9);
    REQUIRE(std::abs(layout.radius - 22.0) <= 1e-9);
    REQUIRE(std::abs(layout.top - 2.0) <= 1e-9);
    REQUIRE(std::abs(layout.bottom - 2.0) <= 1e-9);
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

    const CapsuleLayout zeroMarginHeight = ComputeCapsuleLayout(300.0, 3.0, 100.0, 200.0);
    REQUIRE(zeroMarginHeight.top == 0.0);
    REQUIRE(zeroMarginHeight.bottom == 0.0);
    REQUIRE(std::abs(zeroMarginHeight.height - 3.0) <= 1e-9);
    REQUIRE(std::abs(zeroMarginHeight.radius - 1.5) <= 1e-9);

    REQUIRE(ComputeCapsuleLayout(1920.0, 48.0, 200.0, 200.0).width == 0.0);
    REQUIRE(ComputeCapsuleLayout(1920.0, 48.0, 260.0, 200.0).width == 0.0);
    REQUIRE(ComputeCapsuleLayout(std::numeric_limits<double>::quiet_NaN(), 48.0, 200.0, 300.0).width == 0.0);
    REQUIRE(ComputeCapsuleLayout(1920.0, -1.0, 200.0, 300.0).width == 0.0);
}

TEST_CASE("Liquid Glass tray capsule hugs the tray with height minus 4 and half-height radius") {
    const CapsuleLayout tray = ComputeTrayCapsuleLayout(1920.0, 48.0, 1650.0, 1890.0);
    REQUIRE(std::abs(tray.width - 260.0) <= 1e-9);
    REQUIRE(std::abs(tray.height - 44.0) <= 1e-9);
    REQUIRE(std::abs(tray.radius - 22.0) <= 1e-9);
    REQUIRE(std::abs(tray.top - 2.0) <= 1e-9);
    REQUIRE(std::abs(tray.bottom - 2.0) <= 1e-9);
    REQUIRE(std::abs(tray.left - 1640.0) <= 1e-9);
    REQUIRE(tray.radius == tray.height / 2.0);
    REQUIRE(std::abs(tray.width - ((1890.0 - 1650.0) + 20.0)) <= 1e-9);

    // Windows 11 24H2 build 26100 measured envelope: Chevron (1738..1770),
    // Control Center (1770..1830) and Clock (1830..1908) on a 1920 px taskbar.
    // 10 px padding yields a floating capsule with a 2 px gap to the right edge.
    const CapsuleLayout realTray = ComputeTrayCapsuleLayout(1920.0, 48.0, 1738.0, 1908.0);
    REQUIRE(std::abs(realTray.width - 190.0) <= 1e-9);
    REQUIRE(std::abs(realTray.left - 1728.0) <= 1e-9);
    REQUIRE(std::abs(realTray.height - 44.0) <= 1e-9);
    REQUIRE(realTray.radius == realTray.height / 2.0);
    REQUIRE(realTray.left + realTray.width <= 1920.0 + 1e-9);

    const CapsuleLayout clamped = ComputeTrayCapsuleLayout(1920.0, 48.0, 1900.0, 1940.0);
    REQUIRE(clamped.left >= 0.0);
    REQUIRE(clamped.left + clamped.width <= 1920.0 + 1e-9);
    REQUIRE(clamped.left == 1920.0 - clamped.width);

    REQUIRE(ComputeTrayCapsuleLayout(1920.0, 48.0, 500.0, 500.0).width == 0.0);
    REQUIRE(ComputeTrayCapsuleLayout(1920.0, 48.0, 900.0, 500.0).width == 0.0);
}

TEST_CASE("Liquid Glass spring motion settles in ~220 ms with slight overshoot") {
    REQUIRE(kLiquidGlassAnimationDurationMs == 220.0);
    REQUIRE(kLiquidGlassSpringDampingRatio == 0.72);
    REQUIRE(kLiquidGlassSpringNaturalFrequency == 36.0);

    REQUIRE(SpringCurve(0.0) == 0.0);
    REQUIRE(SpringCurve(-1.0) == 0.0);
    REQUIRE(SpringCurve(1.0) == 1.0);
    REQUIRE(SpringCurve(2.0) == 1.0);
    REQUIRE(SpringCurve(std::numeric_limits<double>::quiet_NaN()) == 0.0);

    double peak = 0.0;
    double peakProgress = 0.0;
    for (int step = 1; step < 100; ++step) {
        const double progress = static_cast<double>(step) / 100.0;
        const double value = SpringCurve(progress);
        REQUIRE(value > 0.0);
        if (value > peak) {
            peak = value;
            peakProgress = progress;
        }
    }
    // Underdamped zeta 0.72 peaks around ~3.9% overshoot shortly after the midpoint.
    REQUIRE(peak > 1.02);
    REQUIRE(peak < 1.06);
    REQUIRE(std::abs(peakProgress - 0.57) <= 0.03);
    REQUIRE(SpringCurve(0.25) < SpringCurve(0.5));

    const CapsuleLayout from{100.0, 4.0, 200.0, 40.0, 20.0, 4.0};
    const CapsuleLayout to{80.0, 4.0, 260.0, 40.0, 20.0, 4.0};
    const CapsuleLayout midst = InterpolateCapsuleLayout(from, to, 0.5);
    const double t = SpringCurve(0.5);
    REQUIRE(t > 1.0);
    REQUIRE(std::abs(midst.left - (from.left + ((to.left - from.left) * t))) <= 1e-9);
    REQUIRE(std::abs(midst.width - (from.width + ((to.width - from.width) * t))) <= 1e-9);
    REQUIRE(midst.width > to.width);
    REQUIRE(midst.radius == midst.height / 2.0);
    REQUIRE(std::abs(midst.bottom - 4.0) <= 1e-9);
    REQUIRE(InterpolateCapsuleLayout(from, to, 1.0).width == to.width);
    REQUIRE(InterpolateCapsuleLayout(from, to, 0.0).width == from.width);

    const CapsuleLayout trayFrom{1600.0, 4.0, 200.0, 40.0, 20.0, 4.0};
    const CapsuleLayout trayTo{1650.0, 4.0, 256.0, 40.0, 20.0, 4.0};
    const CapsuleLayout trayMid = InterpolateCapsuleLayout(trayFrom, trayTo, 0.5);
    REQUIRE(std::abs(trayMid.left - (trayFrom.left + ((trayTo.left - trayFrom.left) * t))) <= 1e-9);
    REQUIRE(std::abs(trayMid.width - (trayFrom.width + ((trayTo.width - trayFrom.width) * t))) <= 1e-9);
    REQUIRE(InterpolateCapsuleLayout(trayFrom, trayTo, 1.0).left == trayTo.left);
}

TEST_CASE("Liquid Glass active pill spring glides continuously between distant buttons") {
    REQUIRE(kLiquidGlassPillTickMs == 16.0);
    REQUIRE(kLiquidGlassPillSpringDampingRatio == 1.0);
    REQUIRE(kLiquidGlassPillSpringNaturalFrequency == 23.0);
    REQUIRE(kLiquidGlassPillSpringSettleEpsilon == 0.5);
    REQUIRE(kLiquidGlassPillMissingGraceMs == 250.0);
    REQUIRE(kLiquidGlassPillMotionExpansion == 6.0);
    REQUIRE(kLiquidGlassPillStretchPerVelocity == 0.002);

    PillSpringState spring = MakePillSpringState(100.0, 48.0);
    REQUIRE(spring.pillCurrentLeft == 100.0);
    REQUIRE(spring.pillCurrentWidth == 48.0);
    REQUIRE(spring.pillTargetLeft == 100.0);
    REQUIRE(spring.pillTargetWidth == 48.0);
    REQUIRE(spring.pillVelocityLeft == 0.0);
    REQUIRE(spring.pillVelocityWidth == 0.0);

    // Simulates switching from Chrome to Steam (~360 px apart) without ever
    // teleporting the pill to the destination.
    SetPillSpringTarget(spring, 460.0, 48.0);
    REQUIRE(spring.pillCurrentLeft == 100.0);
    REQUIRE(spring.pillTargetLeft == 460.0);

    const PillLayout geometry{0.0, 7.0, 48.0, 34.0, 17.0, 7.0};
    int settleTicks = 0;
    double previousLeft = spring.pillCurrentLeft;
    for (int tick = 1; tick <= 60; ++tick) {
        const bool moving = AdvancePillSpring(spring, kLiquidGlassPillTickMs);
        if (tick == 1) {
            REQUIRE(spring.pillCurrentLeft > previousLeft);
            REQUIRE(spring.pillCurrentLeft < 200.0);
            REQUIRE(spring.pillCurrentLeft < 460.0);
            REQUIRE(spring.pillVelocityLeft > 0.0);
            const double stretch = PillVelocityStretch(spring.pillVelocityLeft);
            REQUIRE(stretch > 0.0);
            REQUIRE(stretch <= kLiquidGlassPillMotionExpansion);
            const PillLayout composed = ComposePillSpringLayout(geometry, spring);
            REQUIRE(IsUsablePill(composed));
            REQUIRE(composed.left < spring.pillCurrentLeft);
            REQUIRE(composed.width > spring.pillCurrentWidth);
            REQUIRE(composed.width <= spring.pillCurrentWidth + kLiquidGlassPillMotionExpansion + 1e-9);
            REQUIRE(composed.height > geometry.height);
            REQUIRE(std::abs(composed.radius - (composed.height / 2.0)) <= 1e-9);
        }
        if (!moving) {
            settleTicks = tick;
            break;
        }
        REQUIRE(spring.pillCurrentLeft >= previousLeft);
        REQUIRE(spring.pillCurrentLeft <= 460.0);
        REQUIRE(spring.pillCurrentWidth == 48.0);
        previousLeft = spring.pillCurrentLeft;
    }
    REQUIRE(settleTicks > 0);
    const double settleMs = settleTicks * kLiquidGlassPillTickMs;
    REQUIRE(settleTicks >= 20);
    REQUIRE(settleMs >= 360.0);
    REQUIRE(settleMs <= 440.0);
    REQUIRE(std::abs(spring.pillCurrentLeft - 460.0) <= 0.5);
    REQUIRE(spring.pillCurrentLeft == spring.pillTargetLeft);
    REQUIRE(spring.pillCurrentWidth == spring.pillTargetWidth);
    REQUIRE(spring.pillVelocityLeft == 0.0);
    REQUIRE(spring.pillVelocityWidth == 0.0);
    REQUIRE(IsPillSpringSettled(spring));
    REQUIRE_FALSE(AdvancePillSpring(spring, kLiquidGlassPillTickMs));
    REQUIRE(spring.pillCurrentLeft == 460.0);

    // Width changes use the same spring and settle smoothly as well.
    PillSpringState widthSpring = MakePillSpringState(300.0, 44.0);
    SetPillSpringTarget(widthSpring, 300.0, 60.0);
    bool widthSettled = false;
    for (int tick = 0; tick < 60; ++tick) {
        widthSettled = !AdvancePillSpring(widthSpring, kLiquidGlassPillTickMs);
        REQUIRE(widthSpring.pillCurrentWidth >= 44.0);
        REQUIRE(widthSpring.pillCurrentWidth <= 60.0 + 1e-9);
        if (widthSettled) {
            break;
        }
    }
    REQUIRE(widthSettled);
    REQUIRE(widthSpring.pillCurrentWidth == 60.0);
    REQUIRE(widthSpring.pillVelocityWidth == 0.0);
}

TEST_CASE("Liquid Glass active pill redirects mid-flight without restarting from zero") {
    PillSpringState spring = MakePillSpringState(100.0, 48.0);
    SetPillSpringTarget(spring, 460.0, 48.0);
    for (int tick = 0; tick < 4; ++tick) {
        REQUIRE(AdvancePillSpring(spring, kLiquidGlassPillTickMs));
    }
    const double intermediateLeft = spring.pillCurrentLeft;
    const double intermediateVelocity = spring.pillVelocityLeft;
    REQUIRE(intermediateLeft > 100.0);
    REQUIRE(intermediateLeft < 460.0);
    REQUIRE(intermediateVelocity > 0.0);

    // Third app clicked mid-flight: only the target changes. Position and
    // velocity stay continuous, so the next tick moves smoothly rather than
    // teleporting or resetting the spring from zero.
    SetPillSpringTarget(spring, 160.0, 48.0);
    REQUIRE(spring.pillCurrentLeft == intermediateLeft);
    REQUIRE(spring.pillVelocityLeft == intermediateVelocity);
    REQUIRE(spring.pillTargetLeft == 160.0);

    REQUIRE(AdvancePillSpring(spring, kLiquidGlassPillTickMs));
    REQUIRE(std::abs(spring.pillCurrentLeft - intermediateLeft) < 40.0);
    REQUIRE(spring.pillCurrentLeft > 160.0);
    REQUIRE(spring.pillVelocityLeft < intermediateVelocity);

    bool settled = false;
    for (int tick = 0; tick < 90; ++tick) {
        if (!AdvancePillSpring(spring, kLiquidGlassPillTickMs)) {
            settled = true;
            break;
        }
        REQUIRE(spring.pillTargetLeft == 160.0);
    }
    REQUIRE(settled);
    REQUIRE(spring.pillCurrentLeft == 160.0);
    REQUIRE(spring.pillTargetWidth == spring.pillCurrentWidth);
    REQUIRE(IsPillSpringSettled(spring));

    // Invalid targets are ignored and invalid geometry fails closed.
    const double keptTarget = spring.pillTargetLeft;
    SetPillSpringTarget(spring, std::numeric_limits<double>::quiet_NaN(), 60.0);
    SetPillSpringTarget(spring, 200.0, 0.0);
    REQUIRE(spring.pillTargetLeft == keptTarget);
    REQUIRE_FALSE(IsUsablePill(ComposePillSpringLayout(PillLayout{}, spring)));
    REQUIRE(PillVelocityStretch(std::numeric_limits<double>::quiet_NaN()) == 0.0);
    REQUIRE(PillVelocityStretch(0.0) == 0.0);
    REQUIRE(PillVelocityStretch(100000.0) == kLiquidGlassPillMotionExpansion);
    REQUIRE(std::abs(PillVelocityStretch(100000.0) - 6.0) <= 1e-9);

    // A stale tick delta must never teleport the pill in a single step.
    PillSpringState capped = MakePillSpringState(100.0, 48.0);
    SetPillSpringTarget(capped, 460.0, 48.0);
    REQUIRE(AdvancePillSpring(capped, 5000.0));
    REQUIRE(capped.pillCurrentLeft > 100.0);
    REQUIRE(capped.pillCurrentLeft < 240.0);
}

TEST_CASE("Liquid Glass ignores intermediate shell windows for foreground rechecks") {
    REQUIRE(IsIgnoredForegroundWindowClass(L"Shell_TrayWnd"));
    REQUIRE(IsIgnoredForegroundWindowClass(L"Shell_SecondaryTrayWnd"));
    REQUIRE(IsIgnoredForegroundWindowClass(L"XamlExplorerHostIslandWindow"));
    REQUIRE_FALSE(IsIgnoredForegroundWindowClass(L"Chrome_WidgetWin_1"));
    REQUIRE_FALSE(IsIgnoredForegroundWindowClass(L""));
}

TEST_CASE("Liquid Glass 2.0 refraction, glints, vibrance and depth recipes match the optical layers") {
    REQUIRE(kLiquidGlassRefractionWidth == 8.0);
    REQUIRE(kLiquidGlassGlintLength == 18.0);
    REQUIRE(kLiquidGlassTrayGlintLength == 14.0);
    REQUIRE(kLiquidGlassPillGlintLength == 9.0);
    REQUIRE(kLiquidGlassGlintThickness == 1.8);
    REQUIRE(kLiquidGlassPillGlintThickness == 1.25);
    REQUIRE(kLiquidGlassGlintAngleDegrees == -45.0);
    REQUIRE(kLiquidGlassButtonElevationZ == 8.0);
    REQUIRE(kLiquidGlassRunningIndicatorOpacity == 0.82);

    REQUIRE(kLiquidGlassRefractionStopCount == 3);
    REQUIRE(kLiquidGlassRefractionStopPositions[0] == 0.0);
    REQUIRE(kLiquidGlassRefractionStopPositions[1] == 0.4);
    REQUIRE(kLiquidGlassRefractionStopPositions[2] == 1.0);
    REQUIRE(kLiquidGlassRefractionLeftLightStops[0] == 0x3AFFFFFFu);
    REQUIRE(kLiquidGlassRefractionLeftLightStops[1] == 0x16FFFFFFu);
    REQUIRE(kLiquidGlassRefractionLeftLightStops[2] == 0x00FFFFFFu);
    REQUIRE(kLiquidGlassRefractionRightLightStops[0] == 0x2AFFFFFFu);
    REQUIRE(kLiquidGlassRefractionRightDarkStops[0] == 0x24FFFFFFu);
    REQUIRE(((LiquidGlassRefractionArgb(FillMode::LiquidGlassLight, false, 0) >> 24) & 0xFFu) ==
            kLiquidGlassRefractionLeftLightPeakAlpha);
    REQUIRE(((LiquidGlassRefractionArgb(FillMode::LiquidGlassLight, true, 0) >> 24) & 0xFFu) ==
            kLiquidGlassRefractionRightLightPeakAlpha);
    REQUIRE(LiquidGlassRefractionArgb(FillMode::LiquidGlassLight, false, 0, 0.5) == 0x1DFFFFFF);
    REQUIRE(LiquidGlassRefractionArgb(FillMode::Acrylic, false, 0) == 0u);
    REQUIRE(LiquidGlassRefractionArgb(FillMode::LiquidGlassDark, true, 1, 0.0) == 0x00FFFFFFu);
    REQUIRE(LiquidGlassRefractionArgb(FillMode::LiquidGlassDark, true, 3) == 0u);

    REQUIRE(kLiquidGlassGlintStopCount == 3);
    REQUIRE(kLiquidGlassGlintStopOffsets[0] == 0.0);
    REQUIRE(kLiquidGlassGlintStopOffsets[1] == 0.5);
    REQUIRE(kLiquidGlassGlintStopOffsets[2] == 1.0);
    REQUIRE(kLiquidGlassGlintUpperLeftStops[1] == 0xE6FFFFFFu);
    REQUIRE(kLiquidGlassGlintLowerRightStops[1] == 0xA8FFFFFFu);
    REQUIRE(((kLiquidGlassGlintUpperLeftStops[1] >> 24) & 0xFFu) ==
            kLiquidGlassGlintUpperLeftPeakAlpha);
    REQUIRE(((kLiquidGlassGlintLowerRightStops[1] >> 24) & 0xFFu) ==
            kLiquidGlassGlintLowerRightPeakAlpha);
    REQUIRE(LiquidGlassGlintArgb(true, 1, 0.5) == 0x73FFFFFFu);
    REQUIRE(LiquidGlassGlintArgb(false, 1, 1.0) == 0xA8FFFFFFu);
    REQUIRE(LiquidGlassGlintArgb(true, 0, 1.0) == 0x00FFFFFFu);
    REQUIRE(LiquidGlassGlintArgb(true, 4, 1.0) == 0u);

    REQUIRE(kLiquidGlassVibranceStopCount == 3);
    REQUIRE(kLiquidGlassVibranceStopOffsets[0] == 0.0);
    REQUIRE(kLiquidGlassVibranceStopOffsets[1] == 0.5);
    REQUIRE(kLiquidGlassVibranceStopOffsets[2] == 1.0);
    REQUIRE(kLiquidGlassVibranceLightStops[0] == kLiquidGlassVibranceLightLeadArgb);
    REQUIRE(((LiquidGlassVibranceArgb(FillMode::LiquidGlassDark, 0) >> 24) & 0xFFu) == 0x2C);
    REQUIRE(LiquidGlassVibranceArgb(FillMode::LiquidGlassLight, 0, 0.5) == 0x12FF8AD8u);
    REQUIRE(LiquidGlassVibranceArgb(FillMode::Acrylic, 0) == 0u);
    REQUIRE(LiquidGlassVibranceArgb(FillMode::LiquidGlassLight, 3) == 0u);

    REQUIRE(kLiquidGlassDepthGlowPeakAlpha == 0x28);
    REQUIRE(kLiquidGlassDepthGlowHalfWidth == 0.34);
    REQUIRE(DepthGlowVerticalAttenuation(0.5) == 1.0);
    REQUIRE(std::abs(DepthGlowVerticalAttenuation(0.0) - 0.55) <= 1e-9);
    REQUIRE(std::abs(DepthGlowVerticalAttenuation(1.0) - 0.55) <= 1e-9);
    REQUIRE(DepthGlowVerticalAttenuation(0.25) > DepthGlowVerticalAttenuation(0.0));
    REQUIRE(DepthGlowVerticalAttenuation(2.0) == DepthGlowVerticalAttenuation(1.0));
    REQUIRE(DepthGlowVerticalAttenuation(-1.0) == DepthGlowVerticalAttenuation(0.0));
    REQUIRE(DepthGlowVerticalAttenuation(-0.0) == 0.55);
}

TEST_CASE("Liquid Glass 2.0 glint anchors sit on the upper-left and lower-right arcs") {
    const CapsuleLayout capsule{788.0, 2.0, 344.0, 44.0, 22.0, 2.0};
    const double diagonal = 22.0 * 0.70710678118654752440;
    const GlintAnchor upperLeft = ComputeCapsuleGlintAnchor(capsule, false);
    REQUIRE(upperLeft.valid);
    REQUIRE(std::abs(upperLeft.centerX - (788.0 + 22.0 - diagonal)) <= 1e-9);
    REQUIRE(std::abs(upperLeft.centerY - (2.0 + 22.0 - diagonal)) <= 1e-9);
    REQUIRE(upperLeft.angleDegrees == kLiquidGlassGlintAngleDegrees);

    const GlintAnchor lowerRight = ComputeCapsuleGlintAnchor(capsule, true);
    REQUIRE(lowerRight.valid);
    REQUIRE(std::abs(lowerRight.centerX - (788.0 + 344.0 - 22.0 + diagonal)) <= 1e-9);
    REQUIRE(std::abs(lowerRight.centerY - (2.0 + 22.0 + diagonal)) <= 1e-9);
    REQUIRE(std::abs(lowerRight.centerX - upperLeft.centerX) > 300.0);

    const PillLayout pill = ComputePillLayout(capsule, 800.0, 848.0);
    const GlintAnchor pillUpperLeft = ComputePillGlintAnchor(pill, false);
    const GlintAnchor pillLowerRight = ComputePillGlintAnchor(pill, true);
    REQUIRE(pillUpperLeft.valid);
    REQUIRE(pillLowerRight.valid);
    const double pillDiagonal = pill.radius * 0.70710678118654752440;
    REQUIRE(std::abs(pillUpperLeft.centerX - (pill.left + pill.radius - pillDiagonal)) <= 1e-9);
    REQUIRE(std::abs(pillLowerRight.centerY - (pill.top + pill.radius + pillDiagonal)) <= 1e-9);

    const GlintAnchor invalid =
        ComputeGlintAnchor(0.0, 0.0, 0.0, 44.0, 22.0, false);
    REQUIRE_FALSE(invalid.valid);
    REQUIRE_FALSE(ComputeCapsuleGlintAnchor(CapsuleLayout{}, true).valid);
}

TEST_CASE("Liquid Glass renderer spacing and pointer constants match the optical recipe") {
    REQUIRE(kLiquidGlassCapsuleVerticalMargin == 2.0);
    REQUIRE(kLiquidGlassCapsuleHorizontalPadding == 12.0);
    REQUIRE(kLiquidGlassTrayHorizontalPadding == 10.0);
    REQUIRE(kLiquidGlassInnerBevelInset == 1.8);
    REQUIRE(kLiquidGlassPillInset == 3.0);
    REQUIRE(kLiquidGlassPillHighlightInset == 1.15);
    REQUIRE(kLiquidGlassPillMotionExpansion == 6.0);
    REQUIRE(kLiquidGlassPointerSmoothingMs == 55.0);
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
    REQUIRE(IsTaskbarTrayMarkerClass(L"SystemTray.SystemTrayFrame"));
    REQUIRE(IsTaskbarTrayMarkerClass(L"SystemTray.OmniButton"));
    REQUIRE(IsTaskbarTrayMarkerClass(L"SystemTray.ChevronIconView"));
    REQUIRE(IsTaskbarTrayMarkerClass(L"SystemTray.IconView"));
    REQUIRE(IsTaskbarTrayMarkerClass(L"SystemTray.NotificationAreaIcons"));
    REQUIRE(IsTaskbarTrayMarkerClass(L"Taskbar.NotificationArea"));
    REQUIRE(IsTaskbarTrayMarkerClass(L"Taskbar.Chevron"));
    REQUIRE_FALSE(IsTaskbarTrayMarkerClass(L"Taskbar.TaskListButton"));
    REQUIRE_FALSE(IsTaskbarTrayMarkerClass(L"Taskbar.SystemTrayThumbnail"));
    REQUIRE_FALSE(IsTaskbarTrayMarkerClass(L"SystemTray.SystemTrayFlyout"));
    REQUIRE_FALSE(IsTaskbarTrayMarkerClass(L""));

    REQUIRE(IsTaskbarShowDesktopElement(L"ShowDesktopStack"));
    REQUIRE(IsTaskbarShowDesktopElement(L"Taskbar.ShowDesktopButton"));
    REQUIRE_FALSE(IsTaskbarShowDesktopElement(L"SystemTray.SystemTrayFrame"));
    REQUIRE_FALSE(IsTaskbarShowDesktopElement(L""));

    REQUIRE(IsTaskbarTrayInteractiveClass(L"Taskbar.ClockButton"));
    REQUIRE(IsTaskbarTrayInteractiveClass(L"Taskbar.SystemTrayIcon"));
    REQUIRE(IsTaskbarTrayInteractiveClass(L"SystemTray.OmniButton"));
    REQUIRE(IsTaskbarTrayInteractiveClass(L"SystemTray.IconView"));
    REQUIRE(IsTaskbarTrayInteractiveClass(L"SystemTray.ChevronIconView"));
    REQUIRE_FALSE(IsTaskbarTrayInteractiveClass(L"SystemTray.SystemTrayFrame"));
    REQUIRE_FALSE(IsTaskbarTrayInteractiveClass(L"SystemTray.Stack"));
    REQUIRE_FALSE(IsTaskbarTrayInteractiveClass(L"SystemTray.TextIconContent"));
    REQUIRE_FALSE(IsTaskbarTrayInteractiveClass(L"SystemTray.NotificationAreaIcons"));
    REQUIRE_FALSE(IsTaskbarTrayInteractiveClass(L"Taskbar.TaskListButton"));

    REQUIRE(IsTaskbarButtonClass(L"Taskbar.TaskListButton"));
    REQUIRE(IsTaskbarButtonClass(L"Taskbar.ClockButton"));
    REQUIRE_FALSE(IsTaskbarButtonClass(L"Taskbar.TaskbarFrame"));
    REQUIRE_FALSE(IsTaskbarButtonClass(L"Taskbar.TaskListButtonPanel"));

    REQUIRE(IsTaskListButtonClass(L"Taskbar.TaskListButton"));
    REQUIRE(IsTaskListButtonClass(L"TaskListButton"));
    REQUIRE_FALSE(IsTaskListButtonClass(L"Taskbar.ExperienceToggleButton"));
    REQUIRE_FALSE(IsTaskListButtonClass(L"Taskbar.TaskListButtonPanel"));
    REQUIRE_FALSE(IsTaskListButtonClass(L"Taskbar.ClockButton"));

    REQUIRE(IsExperienceToggleButtonClass(L"Taskbar.ExperienceToggleButton"));
    REQUIRE(IsExperienceToggleButtonClass(L"ExperienceToggleButton"));
    REQUIRE_FALSE(IsExperienceToggleButtonClass(L"Taskbar.TaskListButton"));
    REQUIRE_FALSE(IsExperienceToggleButtonClass(L"Taskbar.ExperienceToggleButtonPanel"));
    REQUIRE(IsLiquidGlassButtonHostClass(L"Taskbar.TaskListButton"));
    REQUIRE(IsLiquidGlassButtonHostClass(L"Taskbar.ExperienceToggleButton"));
    REQUIRE_FALSE(IsLiquidGlassButtonHostClass(L"Taskbar.StartButton"));
    REQUIRE_FALSE(IsLiquidGlassButtonHostClass(L"Taskbar.SearchButton"));
    REQUIRE(IsIconVisualClassName(L"Microsoft.UI.Xaml.Controls.Image"));
    REQUIRE(IsIconVisualClassName(L"Microsoft.UI.Xaml.Controls.FontIcon"));
    REQUIRE(IsIconVisualClassName(L"Microsoft.UI.Xaml.Controls.PathIcon"));
    REQUIRE_FALSE(IsIconVisualClassName(L"Microsoft.UI.Xaml.Shapes.Rectangle"));
    REQUIRE_FALSE(IsIconVisualClassName(L"Microsoft.UI.Xaml.Controls.Border"));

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

    REQUIRE(IsRunningIndicatorElementName(L"RunningIndicator"));
    REQUIRE(IsRunningIndicatorElementName(L"RunningIndicatorElement"));
    REQUIRE(IsRunningIndicatorElementName(L"AppRunningIndicator"));
    REQUIRE_FALSE(IsRunningIndicatorElementName(L""));
    REQUIRE_FALSE(IsRunningIndicatorElementName(L"BackgroundElement"));
    REQUIRE_FALSE(IsRunningIndicatorElementName(L"AppIcon"));

    REQUIRE(IsTaskListBackgroundElementName(L"BackgroundElement"));
    REQUIRE(IsTaskListBackgroundElementName(L"HoverBackground"));
    REQUIRE(IsTaskListBackgroundElementName(L"SelectionBackground"));
    REQUIRE(IsTaskListBackgroundElementName(L"PointerOverBackground"));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L""));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L"RunningIndicator"));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L"RunningIndicatorBackground"));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L"AppIcon"));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L"IconBackground"));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L"ImageBackground"));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L"GlyphBackground"));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L"BackgroundText"));
}

TEST_CASE("Liquid Glass background plate rules cover deep button descendants") {
    REQUIRE(IsTaskListBackgroundElementName(L"FocusVisual"));
    REQUIRE(IsTaskListBackgroundElementName(L"HighlightPlate"));
    REQUIRE(IsTaskListBackgroundElementName(L"HoverFill"));
    REQUIRE(IsTaskListBackgroundElementName(L"SelectionStroke"));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L"IconFill"));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L"RunningIndicatorFill"));
    REQUIRE_FALSE(IsTaskListBackgroundElementName(L"ContentSelection"));
    REQUIRE(IsBackgroundPlateExcludedName(L"RunningIndicator"));
    REQUIRE(IsBackgroundPlateExcludedName(L"IconContainer"));
    REQUIRE_FALSE(IsBackgroundPlateExcludedName(L""));

    REQUIRE(IsBackgroundPlateContentClass(L"Windows.UI.Xaml.Controls.Image"));
    REQUIRE(IsBackgroundPlateContentClass(L"Windows.UI.Xaml.Controls.IconSourceElement"));
    REQUIRE(IsBackgroundPlateContentClass(L"Windows.UI.Xaml.Controls.ContentPresenter"));
    REQUIRE(IsBackgroundPlateContentClass(L"Windows.UI.Xaml.Controls.TextBlock"));
    REQUIRE_FALSE(IsBackgroundPlateContentClass(L"Windows.UI.Xaml.Controls.Border"));
    REQUIRE_FALSE(IsBackgroundPlateContentClass(L"Windows.UI.Xaml.Shapes.Rectangle"));
    REQUIRE_FALSE(IsBackgroundPlateContentClass(L"Windows.UI.Xaml.Controls.Grid"));

    REQUIRE(IsBackgroundPlateElementClass(L"Windows.UI.Xaml.Controls.Border"));
    REQUIRE(IsBackgroundPlateElementClass(L"Windows.UI.Xaml.Shapes.Rectangle"));
    REQUIRE(IsBackgroundPlateElementClass(L"Windows.UI.Xaml.Controls.Grid"));
    REQUIRE_FALSE(IsBackgroundPlateElementClass(L"Windows.UI.Xaml.Controls.Image"));

    // Named plates are detected even before layout gives them dimensions.
    REQUIRE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Controls.Border",
                                       L"BackgroundElement",
                                       0.0,
                                       0.0,
                                       40.0,
                                       40.0));
    REQUIRE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Shapes.Rectangle",
                                       L"SelectionHighlight",
                                       36.0,
                                       36.0,
                                       40.0,
                                       40.0));
    REQUIRE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Controls.Grid",
                                       L"FocusPlate",
                                       40.0,
                                       40.0,
                                       40.0,
                                       40.0));
    // Unnamed Border/Rectangle near the button footprint are plates; generic
    // Grid layout roots and small icon rectangles are not.
    REQUIRE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Controls.Border",
                                       L"",
                                       40.0,
                                       40.0,
                                       40.0,
                                       40.0));
    REQUIRE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Shapes.Rectangle",
                                       L"",
                                       36.0,
                                       36.0,
                                       40.0,
                                       40.0));
    REQUIRE_FALSE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Controls.Grid",
                                             L"RootGrid",
                                             40.0,
                                             40.0,
                                             40.0,
                                             40.0));
    REQUIRE_FALSE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Shapes.Rectangle",
                                             L"",
                                             16.0,
                                             16.0,
                                             40.0,
                                             40.0));
    REQUIRE_FALSE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Controls.Border",
                                             L"RunningIndicator",
                                             40.0,
                                             40.0,
                                             40.0,
                                             40.0));
    REQUIRE_FALSE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Controls.Image",
                                             L"AppIcon",
                                             40.0,
                                             40.0,
                                             40.0,
                                             40.0));
    REQUIRE_FALSE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Controls.ContentPresenter",
                                             L"ContentPresenter",
                                             40.0,
                                             40.0,
                                             40.0,
                                             40.0));
    REQUIRE_FALSE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Controls.TextBlock",
                                             L"",
                                             40.0,
                                             40.0,
                                             40.0,
                                             40.0));
    REQUIRE_FALSE(IsBackgroundPlateCandidate(L"Windows.UI.Xaml.Controls.Border",
                                             L"IconContainer",
                                             40.0,
                                             40.0,
                                             40.0,
                                             40.0));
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
