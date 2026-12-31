// Files, chunk files, packs, and the animations that are read from them.
#include "zge/animation_player.h"
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/windows_files.h"
#include "zge/chunk_file.h"

namespace xmn::zge {
// Readers of chunks, which only the table of handlers knows.
int read_other_file(ChunkReader*, void*);
int read_inner(ChunkReader*, void*);
int read_packed(ChunkReader*, void*);
int read_pack_count(ChunkReader*, Pack*);
int read_pack_names(ChunkReader*, Pack*);
int read_pack_sizes(ChunkReader*, Pack*);
int read_pack_places(ChunkReader*, Pack*);
int read_pack_packed_sizes(ChunkReader*, Pack*);
int read_pack_texts(ChunkReader*, Pack*);
int start_packs();
int read_animation(ChunkReader*);
int read_bone_names(ChunkReader*);
int use_wide_rotations(ChunkReader*);
int read_rotations(ChunkReader*);
int read_positions(ChunkReader*);
int read_exact_positions(ChunkReader*);
int read_scales(ChunkReader*);
int read_channel(ChunkReader*);
int read_event_kinds(ChunkReader*);
int read_event_set(ChunkReader*);
int read_events(ChunkReader*);
void add_from_pack(Pack*, uint32_t name, uint32_t bytes, LibraryPlace*);
int is_named(const AnimationName*, NamedSearch*);
int read_library_name(ChunkReader*);
namespace {
using port::At;
using port::function;
using port::function_std;
using port::registers;

uint32_t read_whole(ChunkReader* r, void* to) { return r->read_all(to); }
uint32_t read_part(ChunkReader* r, void* to, uint32_t bytes) { return r->read(to, bytes); }

constexpr port::Binding kFiles[] = {
    function<&queue_work>(0x406170, "zge::queue_file_work"),
    function<&close_pooled_file>(0x406310, "zge::close_pooled_file"),
    function<&close_input_record>(0x41f990, "zge::close_input_record"),
    registers<&set_file_error, At::None, At::Eax>(0x406330, "zge::set_file_error"),
    function<&write>(0x406a40, "zge::File.write"),
    function<&position>(0x406b20, "zge::File.position"),
    function<&not_permitted>(0x409180, "zge::file_function_not_permitted"),
    function<&not_supported>(0x409300, "zge::file_function_not_supported"),
    function<&start_files>(0x406370, "zge::start_files"),
    function<&end_files>(0x406420, "zge::end_files"),
    registers<&path_in_system, At::Eax, At::Eax, At::Stack>(0x406220, "zge::path_in_system"),
    registers<&system_of, At::Eax, At::Ebx>(0x4064a0, "zge::system_of"),
    function<&exists>(0x406670, "zge::exists"),
    function<&open>(0x406770, "zge::open"),
    function<pick<int(File*, addr)>(&close)>(0x406970, "zge::File.close"),
    function<pick<uint32_t(File*, void*, uint32_t, addr)>(&read)>(0x4069d0, "zge::File.read"),
    function<pick<int(File*, int32_t, uint32_t, addr)>(&seek)>(0x406aa0, "zge::File.seek"),
    function<pick<int(File*, uint32_t*, addr)>(&size)>(0x406b60, "zge::File.size"),
    function<&load_file>(0x406bb0, "zge::load_file"),
    registers<&load_file_high, At::Eax, At::Eax, At::Stack>(0x406ca0, "zge::load_file_high"),
    registers<&read_line, At::Eax, At::Esi, At::Stack, At::Stack>(0x406d70, "zge::File.read_line"),
    registers<&folder_of, At::Eax, At::Edi, At::Edx>(0x406e60, "zge::folder_of"),
    registers<&extension_of, At::Eax, At::Edi, At::Edx>(0x406ec0, "zge::extension_of"),
    registers<&base_name_of, At::Eax, At::Eax, At::Ecx>(0x406f20, "zge::base_name_of"),
    function<&open_memory>(0x406fa0, "zge::open_memory"),
    function<&number_in_header>(0x407060, "zge::number_in_header"),
    function<&set_progress>(0x449ee0, "zge::set_progress"),
    function<&start_chunks>(0x449f70, "zge::start_chunks"),
    registers<&open_chunks, At::Eax, At::Esi, At::Stack, At::Stack>(0x449fc0, "zge::open_chunks"),
    registers<pick<void(ChunkReader*)>(&close), At::None, At::Esi>(0x44a0e0, "zge::ChunkReader.close"),
    registers<&read_chunks, At::Eax, At::Esi, At::Stack>(0x44a160, "zge::read_chunks"),
    registers<&handle_chunk, At::Eax, At::Esi, At::Edi>(0x44ad00, "zge::handle_chunk"),
    function<&size_of_selected>(0x458070, "zge::Pack.size_of_selected"),
    function<&alignment_of_selected>(0x4580a0, "zge::Pack.alignment_of_selected"),
    function<&read_chunk_file>(0x44a340, "zge::read_chunk_file"),
    registers<&read_other_file, At::Eax, At::Eax, At::Stack>(0x44a480, "zge::read_other_file"),
    registers<&read_inner, At::Eax, At::Eax, At::Stack>(0x44a620, "zge::read_inner"),
    function<&read_inner>(0x4b6ae0, "zge::read_inner_chunk"), // as a handler of a chunk that only holds chunks
    function<&unpack>(0x4b8530, "zge::unpack"),
    registers<&read_packed, At::Eax, At::Eax, At::Stack>(0x44a760, "zge::read_packed"),
    registers<&add_chunk_handler, At::None, At::Esi, At::Stack>(0x44a970, "zge::add_chunk_handler"),
    registers<&read_header, At::None, At::Eax>(0x44a9c0, "zge::ChunkReader.read_header"),
    registers<&read_whole, At::Eax, At::Edi, At::Stack>(0x44aa50, "zge::ChunkReader.read_all"),
    registers<&read_part, At::Eax, At::Edi, At::Stack, At::Eax>(0x44aaa0, "zge::ChunkReader.read"),
    registers<&seek_chunk, At::Eax, At::Stack, At::Ecx, At::Eax>(0x44aaf0, "zge::seek_chunk"),
    registers<&enter_chunk, At::Eax, At::Eax>(0x44ab90, "zge::enter_chunk"),
    registers<&leave_chunk, At::Eax, At::Esi>(0x44ac70, "zge::leave_chunk"),
    function<&read_pack_count>(0x457900, "zge::read_pack_count"),
    function<&read_pack_names>(0x457950, "zge::read_pack_names"),
    function<&read_pack_sizes>(0x4579b0, "zge::read_pack_sizes"),
    function<&read_pack_places>(0x457a10, "zge::read_pack_places"),
    function<&read_pack_packed_sizes>(0x457a70, "zge::read_pack_packed_sizes"),
    function<&read_pack_texts>(0x457ad0, "zge::read_pack_texts"),
    function<&start_packs>(0x457b30, "zge::start_packs"),
    function<&open_pack>(0x457bc0, "zge::open_pack"),
    function<pick<int(Pack*)>(&close)>(0x457ca0, "zge::Pack.close"),
    function<&select>(0x457d70, "zge::Pack.select"),
    function<&read_selected>(0x457da0, "zge::Pack.read_selected"),
    registers<pick<int(Pack*, Callback<void(Pack*, uint32_t, uint32_t, void*)>, void*)>(&for_each), At::Eax, At::Esi, At::Stack, At::Stack>(0x457fc0, "zge::Pack.for_each"),
};
constexpr port::Binding kLoader[] = {
    function<&read_library_name>(0x401000, "zge::read_library_name"),
    function<&start_players>(0x4012a0, "zge::start_players"),
    function<&open_library>(0x401580, "zge::open_library"),
    function<&add_from_pack>(0x402900, "zge::add_animation_from_pack"),
    function<&keep_loaded>(0x402a90, "zge::keep_loaded_animation"),
    function<&load_animation>(0x403690, "zge::load_animation"),
    function<&read_animation>(0x414f30, "zge::read_animation"),
    function<&read_bone_names>(0x415160, "zge::read_bone_names"),
    function<&use_wide_rotations>(0x415340, "zge::use_wide_rotations"),
    function<&read_rotations>(0x415350, "zge::read_rotations"),
    function<&read_positions>(0x415a00, "zge::read_positions"),
    function<&read_exact_positions>(0x415db0, "zge::read_exact_positions"),
    function<&read_scales>(0x416010, "zge::read_scales"),
    function<&read_channel>(0x4166b0, "zge::read_channel"),
    function<&read_event_kinds>(0x416b20, "zge::read_event_kinds"),
    function<&read_event_set>(0x416f10, "zge::read_event_set"),
    function<&read_events>(0x416f60, "zge::read_events"),
    function<&start_animations>(0x4172c0, "zge::start_animations"),
    only_new_callers(function<&release_work_animation>(0x419670, "zge::release_work_animation")),
    registers<pick<Animation*(ChunkReader*)>(&load), At::Eax, At::Eax>(0x419cb0, "zge::load_animation_chunk"),
    function<&is_named>(0x437430, "zge::AnimationName.is_named"),
};
} // namespace
constexpr port::Binding kWindowsFiles[] = {
    only_new_callers(registers<&report_found_file, At::None, At::Eax, At::Ebx, At::Ecx, At::Esi, At::Stack>(0x48ed40, "zge::report_found_file")),
    function<&start_drives>(0x48ee30, "zge::start_drives"),
    function<&drive_name>(0x48f110, "zge::drive_name"),
    function<&find_windows_file>(0x48f680, "zge::find_windows_file"),
    function<&open_windows_file>(0x48f830, "zge::open_windows_file"),
    function<&close_windows_file>(0x48f8e0, "zge::close_windows_file"),
    function<&read_windows_file>(0x48f940, "zge::read_windows_file"),
    function<&write_windows_file>(0x48fa80, "zge::write_windows_file"),
    function_std<&windows_read_done>(0x48edc0, "zge::windows_read_done"),
    function<&seek_windows_file>(0x48fbc0, "zge::seek_windows_file"),
    function<&size_of_windows_file>(0x48fce0, "zge::size_of_windows_file"),
    registers<&start_windows_files, At::Eax, At::Esi>(0x48fd60, "zge::start_windows_files"),
    function<&end_windows_files>(0x48fda0, "zge::end_windows_files"),
    function<&memory_file_name>(0x48fe80, "zge::memory_file_name"),
    function<&describe_memory_file>(0x48fe90, "zge::describe_memory_file"),
    function<&open_memory_file>(0x48ff60, "zge::open_memory_file"),
    function<&close_memory_file>(0x490050, "zge::close_memory_file"),
    function<&read_memory_file>(0x4900b0, "zge::read_memory_file"),
    function<&write_memory_file>(0x490150, "zge::write_memory_file"),
    function<&seek_memory_file>(0x4901f0, "zge::seek_memory_file"),
    function<&size_of_memory_file>(0x490290, "zge::size_of_memory_file"),
};
std::vector<std::span<const port::Binding>> file_bindings() { return {kFiles, kLoader, kWindowsFiles}; }
} // namespace xmn::zge
