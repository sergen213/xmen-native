#include "zge/engine.h"
#include "zge/chunk_file.h"
#include "zge/entity.h"
#include "zge/frame.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/renderer.h"
#include "zge/scene.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
int start_packs();
namespace {
constexpr uint32_t kLoadingPictureShown = 4;
enum ObjectState : uint32_t { NotPlaced = 0x4000000, NotTurned = 0x8000000 }; // GraphicObject::unknown_00[0]
struct DesignReader : TreeNode { ReadDesign read; };
}

int read_arguments(uint32_t count, const Ptr<const char>* arguments) {
    static constexpr char kName[] = "/SceneFile=";
    char* const file = ptr<char>(original::kSceneFileText);
    for (int32_t i = int32_t(count) - 1; i > 0; --i) {
        const char* from = arguments[i].get();
        if (::strncasecmp(kName, from, sizeof kName - 1) != 0) continue;
        from += sizeof kName - 1;
        const size_t length = std::strcspn(from, " ");
        std::memcpy(file, from, length);
        file[length] = 0;
        if (!*file) continue;
        ref<addr>(original::kSceneFile) = original::kSceneFileText;
        break;
    }
    return 1;
}
int start_engine(uint32_t argument_count, const Ptr<const char>* arguments) {
    ref<uint32_t>(original::kEngineOn) = 1;
    ref<uint32_t>(original::kFramesRun) = 0;
    if (!read_arguments(argument_count, arguments) || !start_pools() || !start_array_pool()) return 0;
    ref<addr>(original::kTexturesAllocate) = original::kAllocateTexture;
    ref<addr>(original::kTexturesAllocate + 4) = original::kRelease;
    ref<uint32_t>(original::kTexturesReady) = 1;
    start_files();
    if (!start_chunks() || !start_packs() || !start_renderer()) return 0;
    struct Picture { Ptr<const char> file; uint32_t bits, height, width; };
    const port::Temporary<Picture> p;
    original::loading_picture(&p->file, &p->width, &p->height, &p->bits);
    if (p->file) {
        ref<uint32_t>(original::kEngineFlags) |= kLoadingPictureShown;
        original::show_loading_picture(p->file.get(), p->width, p->height, p->bits);
    }
    if (!original::start_menus() || !start_scene()) return 0;
    ref<uint32_t>(original::kLevelsReady) = 1;
    if (!original::start_levels() || !original::start_physics(ptr<char>(ref<addr>(original::kSceneFile)))) return 0;
    ref<addr>(original::kUpdateGame) = original::kGameUpdate;
    return 1;
}
int end_engine() {
    if (!ref<uint32_t>(original::kEngineOn)) return 1;
    if (!original::end_physics()) return 0;
    ref<uint32_t>(original::kLevelsReady) = 0;
    if (!original::end_scene_objects() || !original::end_models() || !original::end_menus() || !end_renderer()) return 0;
    if (ref<uint32_t>(original::kPacksReady)) {
        destroy(ptr<Pool>(ref<addr>(original::kPackPool)));
        ref<uint32_t>(original::kPacksReady) = 0;
    }
    destroy(ptr<Pool>(ref<addr>(original::kChunkHandlerPool)));
    destroy(ptr<Pool>(ref<addr>(original::kChunkReaderPool)));
    ref<uint32_t>(original::kChunksReady) = 0;
    if (!end_files()) return 0;
    ref<uint32_t>(original::kTexturesReady) = 0;
    if (!end_array_pool() || !end_pools()) return 0;
    ref<uint32_t>(original::kEngineOn) = 0;
    return 1;
}
void set_frame_time(float seconds) { ref<float>(original::kFrameTime) = 0 >= seconds ? 0 : seconds; }
float frame_time() {
    float& t = ref<float>(original::kFrameTime);
    if (0 >= t) t = 0;
    return t;
}
int place_object(GraphicObject* o, void*) {             // the first time that it is updated
    uint32_t& state = o->unknown_00[0];
    if (!(state & NotPlaced)) return 1;
    port::call_at_depth(4);                              // its first half stands here in the original
    original::place_new_object(o);
    port::call_at_depth(8);
    original::find_sectors_of(o);
    state &= ~uint32_t(NotPlaced);
    return 1;
}
int run_engine(float seconds) {
    ++ref<uint32_t>(original::kFramesRun);
    set_frame_time(seconds);
    ref<float>(original::kWantedFrameTime) = seconds;
    float& second = ref<float>(original::kSecond);
    float so_far = second;
    if (ref<uint32_t>(original::kFirstFrame)) {
        ref<uint32_t>(original::kFirstFrame) = 0;
        original::visit_graphic_objects(original::kObjectNew, nullptr);
        ref<float>(original::kFrameRate) = 0;
        so_far = 0;
    }
    uint32_t& frames = ref<uint32_t>(original::kFramesOfSecond);
    ++frames;
    second = so_far + seconds;
    if (second >= 1) {
        ref<float>(original::kFrameRate) = float(frames);
        frames = 0;
        second -= 1;
    }
    run_frame_list(FrameList::Files);
    if (const Callback<int(float)> update{ref<addr>(original::kUpdateGame)}; update && !update(seconds)) {
        ref<uint32_t>(original::kGameEnds) = 1;
        return 0;
    }
    run_frame_list(FrameList::Scene);
    run_frame_list(FrameList::Last);
    return 1;
}
void forget_scene() {
    original::forget_shadows();
    original::forget_models();
    original::forget_named();
}
uint32_t loading_picture_shown() { return ref<uint32_t>(original::kEngineFlags) >> 2 & 1; }
void set_loading_picture_shown(uint32_t shown) {
    uint32_t& flags = ref<uint32_t>(original::kEngineFlags);
    flags = (flags & ~kLoadingPictureShown) | (shown ? kLoadingPictureShown : 0u);
}

void start_design_readers() {
    create(ptr<Tree>(original::kDesignReaders), original::kKeyLess, 0);
    add_design_reader("inst", original::kReadNewObject);
    add_design_reader("spline", original::kReadSpline);
}
void add_design_reader(const char* tag, addr read) {
    auto* const r = static_cast<DesignReader*>(engine_heap().allocate(16, sizeof(DesignReader)));
    r->key = name_hash(0, tag);
    r->read = {read};
    insert(ptr<Tree>(original::kDesignReaders), r);
}
} // namespace xmn::zge
