#include "zge/node_looks.h"
#include "zge/graphic_object.h"
#include "zge/math.h"
#include "zge/original.h"

namespace xmn::zge {
using guest::ref;
namespace {
struct NodeView {                                       // one for each view, at +130 of a node
    uint32_t unknown_00[4];
    addr mesh;                                          // +10, of the chosen level
    addr material;                                      // +14
    uint32_t detail;                                    // +18: upper 4 bits the level, bit 27: drawn, below it the frame it was drawn in
    uint32_t unknown_1c;
};
static_assert(sizeof(NodeView) == 0x20);

uint32_t variant_of(addr node) { return ref<uint32_t>(node + 0x1c) >> 4 & 0x3f; }
// The variants of a mesh: pointers at +0, their number at +8. Numbers behind the end give 0.
addr material_of(addr mesh, uint32_t variant) {
    const addr variants = ref<addr>(mesh + 0x36);
    return variants && variant < ref<uint16_t>(variants + 8) ? ref<addr>(ref<addr>(variants) + variant * 4) : 0;
}
} // namespace

int set_node_detail(addr node, int32_t level) {
    const addr set = ref<addr>(node + 0x18);
    NodeView& view = ref<NodeView>(node + 0x130 + ref<uint32_t>(original::kNotCurrentCamera) * sizeof(NodeView));
    if (level >= (ref<uint8_t>(set + 1) & 0xf)) return 1;
    view.detail = (view.detail & 0x0fffffff) | uint32_t(level) << 28;
    const addr part = ref<addr>(set + 0x14 + level * 4);
    if (!part) {
        view.mesh = 0;
        return 0;
    }
    view.mesh = ref<addr>(part + 6);
    if (ref<uint16_t>(view.mesh) == 0) view.material = material_of(view.mesh, variant_of(node));
    return 1;
}
addr node_material(addr node) {
    const addr levels = ref<addr>(ref<addr>(node + 0xc) + 3);
    const uint32_t level = ref<uint8_t>(node + 0x1c) & 0xf;
    const addr chosen = level < ref<uint16_t>(levels + 8) ? ref<addr>(ref<addr>(levels) + level * 4) : 0;
    return material_of(ref<addr>(ref<addr>(chosen + 0x14) + 6), variant_of(node));
}
int64_t node_sort_depth(addr node, float distance, float range) {
    static const float kNear = 32.0f, kRange = 64.0f, kOne = 1.0f, kDepths = 65535.0f;
    const int32_t bias = int32_t(ref<uint32_t>(node + 4) << 18) >> 28; // bits 10 to 13, signed: a power of two
    float shift = 0;
    if (bias > 0) shift = ref<float>(original::kSortBiasScale) * float(int32_t(1u << bias));
    else if (bias < 0) shift = ref<float>(original::kSortBiasScale) * (0.0f - float(int32_t(1u << -bias)));
    float part = (distance - shift + kNear) / (range + kRange);
    if (0.0f > part) part = 0;
    else if (part > kOne) part = kOne;
    return whole_towards_zero(x87(part) * kDepths);
}
void set_sort_bias_scale(float scale) { ref<float>(original::kSortBiasScale) = scale; }

int is_node_unseen(GraphicObject* o) {
    const int32_t views = ref<int32_t>(original::kWorldCameras);
    const uint32_t frame = ref<uint32_t>(ref<addr>(original::kLevelGrid) + 0x58);
    addr node = guest::to_guest(o);
    if (GraphicObject* const top = topmost(o); top != o && (ref<uint8_t>(guest::to_guest(top)) & 0x40)) node = guest::to_guest(top); // one look for the whole tree
    const auto* const look = guest::ptr<const NodeView>(node + 0x130);
    for (int32_t i = 0; i < views; ++i)
        if ((look[i].detail & 0x7ffffff) == frame && (look[i].detail & 0x8000000)) return 0;
    return 1;
}
int gather_unseen(GraphicObject* o, int* all) {
    *all &= is_node_unseen(o);
    return 1;
}
int is_unseen(GraphicObject* o) {
    const port::Temporary<int> all;
    *all = 1;
    visit_tree(o, {0x42f300}, &*all);                    // gather_unseen()
    return *all;
}
} // namespace xmn::zge
