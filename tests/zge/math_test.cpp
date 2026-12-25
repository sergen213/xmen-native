#include "zge/math.h"
#include <cmath>
#include <gtest/gtest.h>

using namespace xmn::zge;
namespace {
float length(const Vector& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
void expect_near(const Vector& a, const Vector& b) { EXPECT_NEAR(a.x, b.x, 1e-5f); EXPECT_NEAR(a.y, b.y, 1e-5f); EXPECT_NEAR(a.z, b.z, 1e-5f); }

TEST(Math, NormalizeGivesLengthAndADirectionForZero) {
    Vector v{3, 0, 4, 9};
    EXPECT_EQ(normalize(&v, &v), 5.0f);
    EXPECT_EQ(v.x, 3 * (1.0f / 5));
    EXPECT_EQ(v.w, 9);                                    // padding stays
    const Vector zero{};
    EXPECT_NEAR(normalize(&v, &zero), std::sqrt(3.0f), 1e-6f);
    EXPECT_NEAR(length(v), 1, 1e-6f);
}
TEST(Math, TurnsAreRotationsAndQuaternionsMeanTheSame) {
    const Vector x{1, 0, 0, 0};
    Vector v;
    rotate_y(&v, &x, 0x4000);
    expect_near(v, {0, 0, -1, 0});
    rotate_z(&v, &x, 0x4000);
    expect_near(v, {0, 1, 0, 0});
    for (const Angles a : {Angles{0x1234, 0x2345, 0x3456}, Angles{0x7000, 100, -200}, Angles{5, 0x7100, 9}, Angles{0, -3, 0x7fff}}) {
        Matrix m{};
        set_axes(&m, quaternion_of(a));
        for (int i = 0; i < 3; ++i) EXPECT_NEAR(length(m.row[i]), 1, 1e-5f);
        Matrix again{};
        set_axes(&again, quaternion_of(m));               // each of the four ways to find the quaternion
        for (int i = 0; i < 3; ++i) expect_near(again.row[i], m.row[i]);
        m.row[3] = {1, 2, 3, 0};
        Matrix back{}, twice{};
        invert_rigid(&back, &m);
        invert_rigid(&twice, &back);
        for (int i = 0; i < 4; ++i) expect_near(twice.row[i], m.row[i]);
    }
}
TEST(Math, AxesTowardsADirection) {
    for (const Vector d : {Vector{1, 2, 3, 0}, Vector{0, 5, 0, 0}, Vector{0, -1, 0, 0}}) {
        Matrix m{};
        set_axes_towards(&m, d);
        const float n = length(d);
        expect_near(m.row[2], {d.x / n, d.y / n, d.z / n, 0});
        for (int i = 0; i < 3; ++i) EXPECT_NEAR(length(m.row[i]), 1, 1e-5f);
    }
}
TEST(Math, NearestRoundsHalvesToEven) {
    EXPECT_EQ(nearest(2.5L), 2);
    EXPECT_EQ(nearest(3.5L), 4);
    EXPECT_EQ(nearest(-1.7L), -2);
}
} // namespace
