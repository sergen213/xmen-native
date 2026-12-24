#include "tone.h"
#include <gtest/gtest.h>

using namespace xmn::audio;
namespace {
double db(float gain) { return 20 * std::log10(double(gain)); }
Matrix matrix(const Gain& g, const Format& f, int outputs) { Matrix m; speaker_matrix(g, f, outputs, m); return m; }
constexpr Format kMono{48000, 1, 16};
} // namespace

TEST(DirectSound3D, VolumeUnitsAreHundredthsOfADecibel) {
    EXPECT_EQ(amplitude(0), 1.f);
    EXPECT_NEAR(db(amplitude(-600)), -6, 1e-4);
    EXPECT_NEAR(db(amplitude(-4000)), -40, 1e-4);
    EXPECT_EQ(amplitude(-10000), 0.f);
}
TEST(DirectSound3D, VolumeHalvesWithEveryDoublingOfTheMinimumDistance) {
    Source3D s;
    s.min_distance = 2; s.max_distance = 64;
    for (const auto& [distance, gain] : {std::pair{1.f, 1.f}, {2.f, 1.f}, {4.f, 0.5f}, {8.f, 0.25f}, {64.f, 1 / 32.f}, {500.f, 1 / 32.f}}) {
        s.position = {0, 0, distance};
        EXPECT_NEAR(hear(s, {}).gain, gain, 1e-6) << distance;
    }
    s.mute_at_max = true;
    EXPECT_EQ(hear(s, {}).gain, 0.f);
}
TEST(DirectSound3D, RolloffScalesTheDistanceBeyondTheMinimum) {
    Source3D s;
    s.position = {3, 0, 0};
    EXPECT_NEAR(hear(s, {.rolloff = 0}).gain, 1.f, 1e-6);
    EXPECT_NEAR(hear(s, {.rolloff = 2}).gain, 1 / 5.f, 1e-6);
}
TEST(DirectSound3D, TheGamesZeroDistancesMeanNoAttenuationButStillADirection) {
    Source3D s;
    s.min_distance = s.max_distance = 0;
    s.position = {250, 0, 0};
    for (const float rolloff : {0.f, 1.f}) {
        const Heard h = hear(s, {.rolloff = rolloff, .doppler = 0});
        EXPECT_EQ(h.gain, 1.f);
        EXPECT_EQ(h.pitch, 1.f);
        EXPECT_NEAR(h.direction.x, 1, 1e-6);
    }
}
TEST(DirectSound3D, ConesFadeBetweenTheInsideAndOutsideAngles) {
    Source3D s;
    s.position = {0, 0, 1};                         // straight ahead, one minimum distance away
    s.inside_angle = 90; s.outside_angle = 270; s.cone_outside_volume = -2000;
    s.cone = {0, 0, -1};                            // towards the listener
    EXPECT_NEAR(hear(s, {}).gain, 1.f, 1e-5);
    s.cone = {1, 0, 0};                             // 90 degrees off, a whole cone of 180: halfway
    EXPECT_NEAR(db(hear(s, {}).gain), -10, 0.02);
    s.cone = {0, 0, 1};
    EXPECT_NEAR(db(hear(s, {}).gain), -20, 1e-3);
}
TEST(DirectSound3D, DopplerFollowsTheApproachSpeed) {
    Source3D s;
    s.position = {0, 0, 100};
    s.velocity = {0, 0, -34.3f};                    // a tenth of the speed of sound, coming closer
    EXPECT_NEAR(hear(s, {}).pitch, 1 / 0.9, 1e-5);
    EXPECT_NEAR(hear(s, {.doppler = 2}).pitch, 1 / 0.8, 1e-5);
    EXPECT_NEAR(hear(s, {.distance_factor = 0.5f}).pitch, 1 / 0.95, 1e-5);
    s.velocity = {};
    EXPECT_NEAR(hear(s, {.velocity = {0, 0, 34.3f}}).pitch, 1.1, 1e-5);
    EXPECT_NEAR(hear(s, {.velocity = {34.3f, 0, 0}}).pitch, 1, 1e-6);
}
TEST(DirectSound3D, ModesChooseTheFrameOfReference) {
    const Listener3D turned{.position = {10, 0, 0}, .front = {1, 0, 0}}; // looks along x, so -z is on the right
    Source3D s;
    s.position = {10, 0, -5};
    EXPECT_NEAR(hear(s, turned).direction.x, 1, 1e-6);
    s.mode = Mode3D::HeadRelative;
    s.position = {0, 0, -5};
    EXPECT_NEAR(hear(s, turned).direction.z, -1, 1e-6);
    EXPECT_NEAR(hear(s, turned).gain, 1 / 5.f, 1e-6);
    s.mode = Mode3D::Disable;
    EXPECT_FALSE(hear(s, turned).spatial);
    EXPECT_EQ(hear(s, turned).gain, 1.f);
}

TEST(Speakers, PanAttenuatesOnlyTheOtherSide) {
    const auto m = matrix({.volume = 0.5f, .left = amplitude(-1000), .right = 1}, kMono, 2);
    EXPECT_NEAR(db(m[0][0] / 0.5f), -10, 1e-3);
    EXPECT_EQ(m[1][0], 0.5f);
}
TEST(Speakers, StereoPanningOfA3DSourceIsUnityInFrontAndHardAtTheSides) {
    const auto front = matrix({.spatial = true, .direction = {0, 0, 1}}, kMono, 2), side = matrix({.spatial = true, .direction = {1, 0, 0}}, kMono, 2);
    EXPECT_NEAR(front[0][0], 1, 1e-6); EXPECT_NEAR(front[1][0], 1, 1e-6);
    EXPECT_NEAR(side[0][0], 0, 1e-6); EXPECT_NEAR(side[1][0], 1, 1e-6);
}
TEST(Speakers, SurroundUsesTheTwoNearestSpeakers) {
    for (const int outputs : {6, 8}) for (int degrees = 0; degrees < 360; degrees += 5) {
        const float a = float(degrees) * std::numbers::pi_v<float> / 180;
        const auto m = matrix({.spatial = true, .direction = {std::sin(a), 0, std::cos(a)}}, kMono, outputs);
        int used = 0;
        float right = 0;
        for (int o = 0; o < outputs; ++o) { used += m[size_t(o)][0] > 1e-5f; right += (o % 2 ? 1.f : -1.f) * (o == 2 || o == 3 ? 0 : m[size_t(o)][0]); }
        EXPECT_GE(used, 1); EXPECT_LE(used, 2);
        EXPECT_EQ(m[2][0], 0.f); EXPECT_EQ(m[3][0], 0.f);
        if (degrees > 5 && degrees < 175) { EXPECT_GT(right, 0) << degrees; }
        if (degrees > 185 && degrees < 355) { EXPECT_LT(right, 0) << degrees; }
        EXPECT_EQ(m[0][0] + m[1][0] < 1e-5f, degrees >= 110 && degrees <= 250 ? true : outputs == 8 && degrees >= 90 && degrees <= 270) << outputs << " " << degrees;
    }
}
TEST(Speakers, MultichannelSourcesKeepTheirPlacesOrFoldDown) {
    const Format six{48000, 6, 16};
    const auto same = matrix({}, six, 6);
    for (size_t o = 0; o < 6; ++o) for (size_t s = 0; s < 6; ++s) EXPECT_EQ(same[o][s], o == s ? 1.f : 0.f);
    const auto stereo = matrix({}, six, 2);
    EXPECT_EQ(stereo[0][0], 1.f);
    EXPECT_NEAR(db(stereo[0][2]), -3.01, 0.01); EXPECT_NEAR(db(stereo[1][2]), -3.01, 0.01);
    EXPECT_EQ(stereo[0][3], 0.f);
    EXPECT_NEAR(db(stereo[0][4]), -3.01, 0.01); EXPECT_EQ(stereo[1][4], 0.f);
    const auto sides = matrix({}, {48000, 2, 16, false, SideLeft | SideRight}, 8);
    EXPECT_EQ(sides[6][0], 1.f); EXPECT_EQ(sides[7][1], 1.f); EXPECT_EQ(sides[0][0], 0.f);
}
TEST(Binaural, TheNearEarHearsItFirstAndLouder) {
    Binaural b;
    std::vector<float> click(256), out(512);
    click[0] = 1;
    b.add(click.data(), {1, 0, 0}, 1, out.data(), 256);
    const auto first = [&](size_t ear) { for (size_t i = 0; i < 256; ++i) if (std::abs(out[i * 2 + ear]) > 0.02f) return int(i); return -1; };
    EXPECT_NEAR(first(0) - first(1), 31, 2);        // (1 + pi/2) head radii: 0.66 ms
    float left = 0, right = 0;
    for (size_t i = 0; i < 256; ++i) { left += out[i * 2] * out[i * 2]; right += out[i * 2 + 1] * out[i * 2 + 1]; }
    EXPECT_GT(right, 4 * left);
    Binaural c;
    std::vector<float> ahead(512);
    c.add(click.data(), {0, 0, 1}, 1, ahead.data(), 256);
    for (size_t i = 0; i < 256; ++i) ASSERT_FLOAT_EQ(ahead[i * 2], ahead[i * 2 + 1]);
}
