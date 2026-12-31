#include "havok/files.h"
#include "zge/physics_memory.h"
#include <algorithm>
#include <cstring>

namespace xmn::havok {
namespace {
using guest::to_guest;
constexpr addr kReaderTable = 0x7f0e20, kArchiveTable = 0x7f0e50, kCodeTable = 0x7f3a8c;
constexpr uint32_t kOfStreams = 0x17, kOfCode = 0x25;
constexpr uint32_t kReaderRead = 3;                        // the virtual function of a stream reader

struct TreeCode {                                          // hkMoppCode
    Counted head;
    uint32_t unused_08[2];
    uint32_t placement[4];                                 // the corner and the scale of its grid
    Array bytes;
    uint32_t unused_2c;
};
static_assert(sizeof(TreeCode) == 0x30);
} // namespace

MemoryReader* MemoryReader::open(addr data, uint32_t bytes, uint32_t whose) {
    head.users = 1;
    head.table = kReaderTable;
    position = 0, size = bytes, mark = -1, ownership = whose;
    if (whose == 0) {
        block = allocate(bytes, kOfStreams);
        std::memcpy(guest::ptr(block), guest::ptr(data), bytes);
    } else block = data;
    return this;
}
void MemoryReader::close() {
    head.table = kReaderTable;
    if (ownership <= 1) release_block(block);
    head.table = kCountedTable;
}
MemoryReader* MemoryReader::destroy(uint32_t release) {
    close();
    if (release & 1) release_chunk(to_guest(this), head.bytes, kOfStreams);
    return this;
}
bool* MemoryReader::is_ok(bool* result) const {
    *result = position != size + 1;
    return result;
}
int32_t MemoryReader::read(addr to, int32_t bytes) {
    if (position == size + 1) return 0;
    const int32_t some = std::min(bytes, int32_t(size - position));
    std::memcpy(guest::ptr(to), guest::ptr(block + position), uint32_t(some));
    position += uint32_t(some);
    if (some == 0 && bytes != 0) position = size + 1;
    return some;
}

Archive* Archive::open(addr stream_reader, uint32_t swap_bytes) {
    head.users = 1;
    head.table = kArchiveTable;
    reader = stream_reader;
    swap = uint8_t(swap_bytes);
    add_user(reader);
    return this;
}
void Archive::close() {
    head.table = kArchiveTable;
    if (reader) drop_user(reader);
    head.table = kCountedTable;
}
Archive* Archive::destroy(uint32_t release) {
    close();
    if (release & 1) release_chunk(to_guest(this), head.bytes, kOfStreams);
    return this;
}
void Archive::read_items(addr to, int32_t bytes_each, int32_t count) {
    port::virtual_call<int32_t>(guest::ptr(reader), kReaderRead, to, bytes_each * count);
    if (!swap || (bytes_each != 2 && bytes_each != 4 && bytes_each != 8)) return;
    uint8_t* item = guest::ptr<uint8_t>(to);
    for (int32_t i = 0; i < count; ++i, item += bytes_each) std::reverse(item, item + bytes_each);
}
int32_t Archive::read_bytes(addr to, int32_t bytes) { return port::virtual_call<int32_t>(guest::ptr(reader), kReaderRead, to, bytes); }

addr read_tree_code(Archive* archive) {
    struct Head { uint32_t length, placement[4]; };
    const port::Temporary<Head> head;
    for (uint32_t& value : head->placement) archive->read_items(to_guest(&value), 4, 1);
    archive->read_items(to_guest(&head->length), 4, 1);
    const addr made = allocate_chunk(sizeof(TreeCode), kOfCode);
    TreeCode& code = ref<TreeCode>(made);
    code.head.bytes = sizeof(TreeCode), code.head.users = 1, code.head.table = kCodeTable;
    code.bytes = {0, 0, 0x80000000};
    std::memset(code.placement, 0, sizeof code.placement);
    const auto length = int32_t(head->length), room = int32_t(code.bytes.room & 0x3fffffff);
    if (room < length) zge::reserve_array(&code.bytes, std::max(2 * room, length), 1);
    code.bytes.count = length;
    std::memcpy(code.placement, head->placement, sizeof code.placement);
    archive->read_bytes(code.bytes.items, length);
    return made;
}
} // namespace xmn::havok
