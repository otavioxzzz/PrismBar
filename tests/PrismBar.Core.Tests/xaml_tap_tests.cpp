#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <limits>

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

TEST_CASE("Blur optical recipe uses dense matte luminosity, strong tint and no stroke") {
    const OpticalRecipe atZero = ComputeOpticalRecipe(FillMode::Blur, 0.0);
    REQUIRE(std::abs(atZero.tintOpacity - 0.15) <= 1e-9);
    REQUIRE(std::abs(atZero.tintLuminosityOpacity - 0.80) <= 1e-9);
    REQUIRE_FALSE(atZero.usesStroke);

    const OpticalRecipe midpoint = ComputeOpticalRecipe(FillMode::Blur, 0.5);
    REQUIRE(std::abs(midpoint.tintOpacity - 0.525) <= 1e-9);
    REQUIRE(std::abs(midpoint.tintLuminosityOpacity - 0.80) <= 1e-9);

    const OpticalRecipe atOne = ComputeOpticalRecipe(FillMode::Blur, 1.0);
    REQUIRE(std::abs(atOne.tintOpacity - 0.90) <= 1e-9);
    REQUIRE(std::abs(atOne.tintLuminosityOpacity - 0.80) <= 1e-9);
    REQUIRE_FALSE(atOne.usesStroke);

    const OpticalRecipe outOfRange = ComputeOpticalRecipe(FillMode::Blur, 4.0);
    REQUIRE(std::abs(outOfRange.tintOpacity - 0.90) <= 1e-9);

    const OpticalRecipe nanRecipe =
        ComputeOpticalRecipe(FillMode::Blur, std::numeric_limits<double>::quiet_NaN());
    REQUIRE(std::abs(nanRecipe.tintOpacity - 0.15) <= 1e-9);
}

TEST_CASE("Acrylic optical recipe uses translucent luminosity, light tint and stroke") {
    const OpticalRecipe atZero = ComputeOpticalRecipe(FillMode::Acrylic, 0.0);
    REQUIRE(std::abs(atZero.tintOpacity - 0.08) <= 1e-9);
    REQUIRE(std::abs(atZero.tintLuminosityOpacity - 0.20) <= 1e-9);
    REQUIRE(atZero.usesStroke);

    const OpticalRecipe midpoint = ComputeOpticalRecipe(FillMode::Acrylic, 0.5);
    REQUIRE(std::abs(midpoint.tintOpacity - 0.315) <= 1e-9);
    REQUIRE(std::abs(midpoint.tintLuminosityOpacity - 0.20) <= 1e-9);

    const OpticalRecipe atOne = ComputeOpticalRecipe(FillMode::Acrylic, 1.0);
    REQUIRE(std::abs(atOne.tintOpacity - 0.55) <= 1e-9);
    REQUIRE(std::abs(atOne.tintLuminosityOpacity - 0.20) <= 1e-9);
    REQUIRE(atOne.usesStroke);

    for (const double slider : {0.0, 0.5, 1.0}) {
        const OpticalRecipe blur = ComputeOpticalRecipe(FillMode::Blur, slider);
        const OpticalRecipe acrylic = ComputeOpticalRecipe(FillMode::Acrylic, slider);
        REQUIRE(blur.tintOpacity > acrylic.tintOpacity);
        REQUIRE(blur.tintLuminosityOpacity > acrylic.tintLuminosityOpacity);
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
    REQUIRE(ComputeFallbackAlpha(FillMode::Blur, 0.15) == 38);
    REQUIRE(ComputeFallbackAlpha(FillMode::Blur, 0.90) == 230);
    REQUIRE(ComputeFallbackAlpha(FillMode::Acrylic, 0.08) == 0x80);
    REQUIRE(ComputeFallbackAlpha(FillMode::Acrylic, 0.55) == 140);
    REQUIRE(ComputeFallbackAlpha(FillMode::Clear, 0.90) == 0);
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
