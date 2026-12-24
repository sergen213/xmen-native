#pragma once
// Shared by the numeric tests: assemble, translate, compile for both interfaces, run.
#include "asm.h"
#include "harness.h"
#include <cmath>
#include <gtest/gtest.h>

namespace xmn::shader::test {
class Numeric : public testing::Test {
protected:
    void SetUp() override {
        std::string why;
        if (!available(why)) GTEST_SKIP() << why;
    }
};
inline std::vector<uint32_t> bytecode(const std::string& text) {
    std::string error;
    std::vector<uint32_t> r = assemble(text, error);
    EXPECT_FALSE(r.empty()) << error << "\n" << text;
    return r;
}
inline testing::AssertionResult close(const Vec4& got, const Vec4& want, float tolerance = 1e-4f) {
    for (int n = 0; n < 4; ++n)
        if (!(got[n] == want[n] || std::abs(got[n] - want[n]) <= tolerance * std::max(1.0f, std::abs(want[n]))))
            return testing::AssertionFailure() << "got (" << got[0] << ", " << got[1] << ", " << got[2] << ", " << got[3] << "), want (" << want[0] << ", " << want[1]
                                               << ", " << want[2] << ", " << want[3] << ")";
    return testing::AssertionSuccess();
}
struct ShaderInt { int32_t i[16][4]; uint32_t b[4]; };
} // namespace xmn::shader::test
