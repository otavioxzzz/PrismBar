#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <limits>

#include "liquid_glass_layout.h"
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

TEST_CASE("Liquid Glass optical recipes scale from zero with low tint opacity and high luminosity") {
    REQUIRE(IsLiquidGlassMode(FillMode::LiquidGlassLight));
    REQUIRE(IsLiquidGlassMode(FillMode::LiquidGlassDark));
    REQUIRE_FALSE(IsLiquidGlassMode(FillMode::Default));
    REQUIRE_FALSE(IsLiquidGlassMode(FillMode::Clear));
    REQUIRE_FALSE(IsLiquidGlassMode(FillMode::Blur));
    REQUIRE_FALSE(IsLiquidGlassMode(FillMode::Acrylic));

    REQUIRE(LiquidGlassTintRgb(FillMode::LiquidGlassLight) == kLiquidGlassLightTintRgb);
    REQUIRE(LiquidGlassTintRgb(FillMode::LiquidGlassDark) == kLiquidGlassDarkTintRgb);
    REQUIRE(LiquidGlassTintRgb(FillMode::Acrylic) == 0u);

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
    REQUIRE(std::abs(lightMid.tintOpacity - 0.09) <= 1e-9);
    REQUIRE(std::abs(lightMid.tintLuminosityOpacity - 0.45) <= 1e-9);
    REQUIRE(lightMid.usesStroke);

    const OpticalRecipe lightFull = ComputeOpticalRecipe(FillMode::LiquidGlassLight, 1.0);
    REQUIRE(std::abs(lightFull.tintOpacity - 0.18) <= 1e-9);
    REQUIRE(std::abs(lightFull.tintLuminosityOpacity - 0.90) <= 1e-9);
    REQUIRE(lightFull.usesStroke);

    const OpticalRecipe darkMid = ComputeOpticalRecipe(FillMode::LiquidGlassDark, 0.5);
    REQUIRE(std::abs(darkMid.tintOpacity - 0.16) <= 1e-9);
    REQUIRE(std::abs(darkMid.tintLuminosityOpacity - 0.36) <= 1e-9);
    REQUIRE(darkMid.usesStroke);

    const OpticalRecipe darkFull = ComputeOpticalRecipe(FillMode::LiquidGlassDark, 4.0);
    REQUIRE(std::abs(darkFull.tintOpacity - 0.32) <= 1e-9);
    REQUIRE(std::abs(darkFull.tintLuminosityOpacity - 0.72) <= 1e-9);
    REQUIRE(darkFull.usesStroke);

    REQUIRE(ComputeFallbackAlpha(FillMode::LiquidGlassLight, lightFull.tintOpacity) == 46);
    REQUIRE(ComputeFallbackAlpha(FillMode::LiquidGlassDark, darkFull.tintOpacity) == 82);
}

TEST_CASE("Liquid Glass specular rim peaks at opposite corners and is soft in the middle") {
    for (const FillMode mode : {FillMode::LiquidGlassLight, FillMode::LiquidGlassDark}) {
        const std::uint8_t topLeft = LiquidGlassSpecularAlpha(mode, 0.0);
        const std::uint8_t middle = LiquidGlassSpecularAlpha(mode, 0.5);
        const std::uint8_t bottomRight = LiquidGlassSpecularAlpha(mode, 1.0);

        REQUIRE(topLeft > middle);
        REQUIRE(bottomRight > middle);
        REQUIRE(topLeft > bottomRight);
        REQUIRE(LiquidGlassSpecularAlpha(mode, -1.0) == topLeft);
        REQUIRE(LiquidGlassSpecularAlpha(mode, 2.0) == bottomRight);
    }

    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 0.0) > LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 0.0));
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 0.5) > LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 0.5));
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::LiquidGlassLight, 1.0) > LiquidGlassSpecularAlpha(FillMode::LiquidGlassDark, 1.0));
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::Acrylic, 0.0) == 0);
    REQUIRE(LiquidGlassSpecularAlpha(FillMode::Default, 0.5) == 0);
}

TEST_CASE("Capsule layout wraps measured buttons with floating margin and half-height radius") {
    const CapsuleLayout layout = ComputeCapsuleLayout(1920.0, 48.0, 800.0, 1120.0);
    REQUIRE(std::abs(layout.width - 340.0) <= 1e-9);
    REQUIRE(std::abs(layout.height - 40.0) <= 1e-9);
    REQUIRE(std::abs(layout.radius - 20.0) <= 1e-9);
    REQUIRE(std::abs(layout.top - 4.0) <= 1e-9);
    REQUIRE(std::abs(layout.left - 790.0) <= 1e-9);
    REQUIRE(layout.radius == layout.height / 2.0);

    const CapsuleLayout offCenter = ComputeCapsuleLayout(1920.0, 48.0, 100.0, 260.0);
    REQUIRE(std::abs(offCenter.left - 90.0) <= 1e-9);
    REQUIRE(std::abs(offCenter.width - 180.0) <= 1e-9);
}

TEST_CASE("Capsule layout enforces minimum width, clamps inside the parent and rejects invalid input") {
    const CapsuleLayout narrow = ComputeCapsuleLayout(1920.0, 48.0, 500.0, 520.0);
    REQUIRE(std::abs(narrow.width - kLiquidGlassMinimumWidth) <= 1e-9);
    REQUIRE(std::abs(narrow.left - 490.0) <= 1e-9);

    const CapsuleLayout nearEdge = ComputeCapsuleLayout(1920.0, 48.0, 10.0, 60.0);
    REQUIRE(std::abs(nearEdge.left - kLiquidGlassCapsuleSideInset) <= 1e-9);
    REQUIRE(std::abs(nearEdge.width - kLiquidGlassMinimumWidth) <= 1e-9);

    const CapsuleLayout clamped = ComputeCapsuleLayout(300.0, 48.0, 20.0, 280.0);
    REQUIRE(clamped.left >= kLiquidGlassCapsuleSideInset);
    REQUIRE(clamped.left + clamped.width <= 300.0 - kLiquidGlassCapsuleSideInset + 1e-9);

    const CapsuleLayout tinyParent = ComputeCapsuleLayout(60.0, 48.0, 20.0, 40.0);
    REQUIRE(tinyParent.width <= 60.0 - (2.0 * kLiquidGlassCapsuleSideInset) + 1e-9);
    REQUIRE(tinyParent.radius == tinyParent.height / 2.0);

    const CapsuleLayout zeroMarginHeight = ComputeCapsuleLayout(300.0, 6.0, 100.0, 200.0);
    REQUIRE(zeroMarginHeight.top == 0.0);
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

    const CapsuleLayout from{100.0, 4.0, 200.0, 40.0, 20.0};
    const CapsuleLayout to{80.0, 4.0, 260.0, 40.0, 20.0};
    const CapsuleLayout midst = InterpolateCapsuleLayout(from, to, 0.5);
    REQUIRE(std::abs(midst.left - 82.5) <= 1e-9);
    REQUIRE(std::abs(midst.width - 252.5) <= 1e-9);
    REQUIRE(std::abs(midst.radius - 20.0) <= 1e-9);
    REQUIRE(InterpolateCapsuleLayout(from, to, 1.0).width == to.width);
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
