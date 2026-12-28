#include "zge/rotations.h"
#include <gtest/gtest.h>
#include <cmath>

using namespace xmn::zge;
using namespace xmn::zge::rotations;
namespace {
void expect_near(const Vector& a, const Vector& b) {
    EXPECT_NEAR(a.x, b.x, 1e-4);
    EXPECT_NEAR(a.y, b.y, 1e-4);
    EXPECT_NEAR(a.z, b.z, 1e-4);
}
Matrix turned(const Vector& axis, float angle) {
    Quaternion q;
    turn_around(&q, &axis, angle);
    Matrix m{};
    set_turn(&m, &q);
    m.row[3] = {1, 2, 3, 1};
    return m;
}
TEST(Rotations, HalfTurnsHaveNoPositiveSumOfTheDiagonal) {
    for (const Vector axis : {Vector{1, 0, 0, 0}, Vector{0, 1, 0, 0}, Vector{0, 0, 1, 0}}) {
        const Matrix m = turned(axis, 3.1f);
        Quaternion q;
        turn_of(&q, &m);
        Matrix again{};
        set_turn(&again, &q);
        for (int i = 0; i < 3; ++i) expect_near(again.row[i], m.row[i]);
    }
}
TEST(Rotations, SplitsAMatrixWithScale) {
    const Matrix m = turned({0.6f, 0, 0.8f, 0}, 1);
    Matrix scaled = m;
    for (Vector* const v : {&scaled.row[0], &scaled.row[1], &scaled.row[2]}) *v = {v->x * 2, v->y * 2, v->z * 2, 0};
    BonePlace b;
    b.split_any(&scaled);
    expect_near(b.place, {1, 2, 3, 0});
    expect_near(b.scale, {2, 2, 2, 0});
    Matrix back{};
    set_turn(&back, &b.turn);
    for (int i = 0; i < 3; ++i) expect_near(back.row[i], m.row[i]);
}
TEST(Rotations, TheOppositeOfAPlaceLeadsBack) {
    const Matrix m = turned({0, 0.6f, 0.8f, 0}, 2);
    BonePlace a, none;
    a.set(&m);
    none.multiply_back(&a, &a);
    expect_near(none.place, {0, 0, 0, 0});
    EXPECT_NEAR(std::abs(none.turn.w), 1, 1e-4);
}
} // namespace
