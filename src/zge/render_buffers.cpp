#include "zge/render_buffers.h"
#include "zge/original.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kStarted = 0x8e0374, kIndices = 0x8e0380, kMeshes = 0x8e0390, kPictures = 0x8e03b0, kVertices = 0x8e03c0, kDepths = 0x8e03d0;
constexpr addr kOwnDevice = 0x8e0378, kDevice = 0x8e0b30;
ResourceList& list(addr at) { return ref<ResourceList>(at); }
template <class T> uint32_t release_one(T* r, addr& resource, addr of) {
    const uint32_t users = resource ? device::release(resource) : 0;
    if (!users) resource = 0;
    if constexpr (std::is_same_v<T, RenderBuffer>) if (r->copy) {
        original::c_free(ptr(r->copy));
        r->copy = 0;
    }
    const port::Temporary<addr> value;
    *value = guest::to_guest(r);
    list(of).remove(&*value);
    original::c_free(r);
    return users;
}
RenderBuffer* create_buffer(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool, addr of) {
    constexpr uint32_t kWriteOnly = 8;
    auto* const r = static_cast<RenderBuffer*>(original::c_malloc(sizeof(RenderBuffer)));
    *r = {bytes, usage | kWriteOnly, format, pool, 0, 0};
    list(of).add(guest::to_guest(r));
    return r;
}
} // namespace

ResourceNode* ResourceList::create_head() {
    auto* const n = static_cast<ResourceNode*>(original::c_malloc(sizeof(ResourceNode)));
    n->next = n->previous = ptr_to(n);
    return n;
}
ResourceNode* ResourceList::create_node(ResourceNode* next, ResourceNode* previous, const addr* resource) {
    auto* const n = static_cast<ResourceNode*>(original::c_malloc(sizeof(ResourceNode)));
    *n = {ptr_to(next), ptr_to(previous), *resource};
    return n;
}
void ResourceList::add(addr resource) {
    ResourceNode* const last = head->previous.get(), * const n = create_node(head.get(), last, &resource);
    grow(1);
    head->previous = last->next = ptr_to(const_cast<ResourceNode*>(n));
}
void ResourceList::remove(const addr* resource) {
    for (ResourceNode* n = head->next.get(); n != head.get();) {
        ResourceNode* const next = n->next.get();
        if (n->resource == *resource) {
            n->previous->next = n->next;
            n->next->previous = n->previous;
            original::c_free(n);
            --count;
        }
        n = next;
    }
}

void start_render_buffers() {
    if (ref<addr>(kStarted)) return;
    void* const p = original::c_malloc(1);
    if (p) ref<addr>(kOwnDevice) = ref<addr>(kDevice);
    ref<addr>(kStarted) = guest::to_guest(p);
}
int32_t create_vertices(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool, Ptr<RenderBuffer>* to) {
    RenderBuffer* const r = create_buffer(bytes, usage, format, pool, kVertices);
    const int32_t result = device::create_vertices(r->bytes, r->usage, format, pool, &r->buffer);
    *to = ptr_to(r);
    return result;
}
int32_t create_indices(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool, Ptr<RenderBuffer>* to) {
    RenderBuffer* const r = create_buffer(bytes, usage, format, pool, kIndices);
    const int32_t result = device::create_indices(r->bytes, r->usage, format, pool, &r->buffer);
    *to = ptr_to(r);
    return result;
}
int32_t create_picture(uint32_t width, uint32_t height, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, Ptr<RenderPicture>* to) {
    auto* const r = static_cast<RenderPicture*>(original::c_malloc(sizeof(RenderPicture)));
    r->width = width; r->height = height; r->levels = levels; r->usage = usage; r->format = format; r->pool = pool;
    r->picture = 0;
    for (uint32_t i = 0; i < levels; ++i) {              // all as large as the first one
        r->bytes[i] = original::bits_of_format(format) * width * height / 8;
        r->copies[i] = 0;
    }
    list(kPictures).add(guest::to_guest(r));
    const int32_t result = device::create_texture(width, height, levels, usage, format, pool, &r->picture);
    *to = ptr_to(r);
    return result;
}
int32_t create_depth(uint32_t width, uint32_t height, uint32_t format, uint32_t samples, uint32_t quality, uint32_t discard, Ptr<DepthPicture>* to) {
    auto* const r = static_cast<DepthPicture*>(original::c_malloc(sizeof(DepthPicture)));
    *r = {width, height, format, samples, quality, 0, discard};
    list(kDepths).add(guest::to_guest(r));
    const int32_t result = device::create_depth(width, height, format, samples, quality, discard, &r->picture);
    *to = ptr_to(r);
    return result;
}
int32_t copy_simple_mesh(addr mesh, addr* to) {
    const int32_t result = device::copy_simple_mesh(mesh, to);
    list(kMeshes).add(guest::to_guest(to));
    return result;
}
uint32_t release_vertices(RenderBuffer* r) { return release_one(r, r->buffer, kVertices); }
uint32_t release_indices(RenderBuffer* r) { return release_one(r, r->buffer, kIndices); }
uint32_t release_picture(RenderPicture* r) { return release_one(r, r->picture, kPictures); }
uint32_t release_depth(DepthPicture* r) { return release_one(r, r->picture, kDepths); }
void keep_copy(RenderBuffer* r, const void* from, uint32_t offset, int32_t bytes) {
    if (bytes < 0) bytes = int32_t(r->bytes - offset);
    if (!r->copy) r->copy = guest::to_guest(original::c_malloc(r->bytes));
    std::memcpy(ptr<uint8_t>(r->copy) + offset, from, uint32_t(bytes));
}
} // namespace xmn::zge
