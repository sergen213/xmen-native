#include "zge/library_math.h"
#include <gtest/gtest.h>

using namespace xmn::zge;
namespace {
void expect_row(const Vector& r, float x, float y, float z, float w) {
    EXPECT_NEAR(r.x, x, 1e-5f);
    EXPECT_NEAR(r.y, y, 1e-5f);
    EXPECT_NEAR(r.z, z, 1e-5f);
    EXPECT_NEAR(r.w, w, 1e-5f);
}

// The missions use neither of these two: only levels with a mirror do.
TEST(LibraryMath, APlaneThroughAPointMirrorsAcrossIt) {
    const Vector point{0, 3, 0, 0}, normal{0, 1, 0, 0};
    Vector plane;
    library::plane_from_point_normal(&plane, &point, &normal);
    expect_row(plane, 0, 1, 0, -3);
    Matrix mirror;
    library::reflect(&mirror, &plane);
    Vector seen{2, 5, 7, 0};
    library::transform_point(&seen, &seen, &mirror);
    EXPECT_NEAR(seen.x, 2, 1e-4f);
    EXPECT_NEAR(seen.y, 1, 1e-4f);
    EXPECT_NEAR(seen.z, 7, 1e-4f);
}
TEST(LibraryMath, TheMirrorNormalisesTheWholePlane) {
    const Vector plane{0, 0, 4, -8};
    Matrix mirror;
    library::reflect(&mirror, &plane);
    expect_row(mirror.row[0], 1, 0, 0, 0);
    expect_row(mirror.row[2], 0, 0, -1, 0);
    expect_row(mirror.row[3], 0, 0, 4, 1);
}
TEST(LibraryMath, ThePlaneMayBeWrittenOverThePoint) {
    Vector point{1, 2, 3, 0};
    const Vector normal{1, 0, 0, 0};
    library::plane_from_point_normal(&point, &point, &normal);
    // The normal is written first, so the distance is that of the normal to itself: the order of the original.
    expect_row(point, 1, 0, 0, -1);
}
}
