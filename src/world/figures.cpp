#include "zge/director.h"
#include "zge/libraries.h"
#include "world/figures.h"
#include "zge/animation.h"
#include "zge/chunk_file.h"
#include "zge/director.h"
#include "zge/entity.h"
#include "zge/graphic_object.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/model.h"
#include "zge/scene.h"
#include "zge/text.h"

namespace xmn::world {
namespace old = original;
addr load_figure(const char* path, uint32_t name, uint32_t new_name, int kind) {
    constexpr uint32_t kFigureMemory = 0x10000;
    zge::Pack* const pack = zge::open_pack(path);
    zge::select(pack, name);
    const uint32_t alignment = zge::alignment_of_selected(pack), size = zge::size_of_selected(pack);
    const addr memory = old::allocate_high(alignment, (size + alignment - 1) / alignment * alignment, kFigureMemory, path);
    zge::read_selected(pack, guest::ptr(memory), 0);
    const addr figure = guest::to_guest(zge::figure_from_memory(kind, new_name, guest::ptr<void>(memory), size));
    old::release_memory(guest::ptr(memory));
    zge::close(pack);
    return figure;
}
zge::SceneObject* figure_of_object(zge::GraphicObject* object) {
    const Matrix at = guest::ref<Matrix>(guest::to_guest(object) + 0x60);
    xmn::zge::set_matrix(guest::ptr<zge::GraphicObject>(guest::to_guest(object)), reinterpret_cast<const zge::Matrix*>(&old::unit_matrix()));
    const addr figure = old::scene_object_of(guest::to_guest(object), 1);
    Local<Matrix> matrix;
    *matrix = at;
    old::turn_model(figure, &*matrix);
    old::move_figure(figure, &matrix->position);
    return guest::ptr<zge::SceneObject>(figure);
}
uint32_t spawned_object(const EffectInstance* e) {
    constexpr uint32_t kDefinitionFlags = 0x24;
    uint32_t object = 0;
    for (uint32_t i = 0; i < e->count; ++i)
        if (const uint8_t* const d = e->definitions.get()[i].get(); d && (guest::ref<uint32_t>(guest::to_guest(d) + kDefinitionFlags) & zge::ScriptObject::KindMask) == zge::ScriptObject::Spawned)
            object = e->objects.get()[i];
    return object;
}
void reset_figure(zge::SceneObject* figure) {
    enum Kind : int32_t { Model = 1, Emitter = 4 };
    const auto kind = [figure] { return guest::ref<int32_t>(guest::to_guest(figure)) << 27 >> 27; };
    Local<Matrix> axes;
    zge::BonePose* bone = nullptr;
    const int32_t of = kind();
    if (of == Emitter) {
        const addr emitter = old::skeleton_of(guest::to_guest(figure));
        bone = zge::find_bone(figure, zge::name_hash(0, zge::text_of(figure)));
        *axes = guest::ref<Matrix>(emitter + 0x20);
        old::move_emitter(emitter, &old::unit_matrix());
    } else if (of == Model) {
        const addr model = old::skeleton_of(guest::to_guest(figure)), root = model ? old::mesh_of_skeleton(model) : 0;
        const addr parts = old::parts_of_model(model);
        const uint32_t name = parts ? old::name_of_bone(model, parts) : guest::ref<uint32_t>(guest::ref<addr>(root + 0xc) + 0x58);
        bone = zge::find_bone(figure, name);
        zge::bring_up_to_date(guest::ptr<zge::GraphicObject>(root));
        *axes = guest::ref<Matrix>(root + 0x60);
    }
    Local<Vec> rotation;
    old::identity_rotation(&*rotation);
    xmn::zge::set_turn(bone, reinterpret_cast<const zge::Quaternion*>(&*rotation));
    xmn::zge::set_place(bone, reinterpret_cast<const zge::Vector*>(&old::zero_place()));
    old::move_figure(guest::to_guest(figure), &axes->position);
    axes->position = {0, 0, 0, 1};
    old::rotation_of(&*rotation, &*axes);
    old::turn_figure(guest::to_guest(figure), &*rotation);
}
} // namespace xmn::world
