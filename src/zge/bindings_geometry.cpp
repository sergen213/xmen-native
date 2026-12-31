// Geometries, meshes and their files.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/geometry.h"
#include "zge/geometry_file.h"

namespace xmn::zge {
void start_buffer(Buffer*, const BufferForm*);
int start_details();
int end_details();
int start_geometries();
int end_geometries();
int start_meshes();
int end_meshes();
int start_mesh_uses();
int end_mesh_uses();
void copy_part_of(const Mesh*, Mesh*, uint32_t, uint32_t);
MaterialSet* create_material_set(uint32_t);
void find_kinds(MaterialSet*);
uint32_t geometry_has_changing_material(const Geometry*);
void* copy_drawable(const Mesh*, uint32_t);
MeshUse* copy_mesh_use(const MeshUse*, uint32_t);
int release_use(MeshUse*);
void share_shadow_of(const Detail*, Detail*);
void prepare_detail(Detail*);
uint32_t count_uses(const Detail*);
MeshUse* use_of(const Detail*, uint32_t);
Mesh* shadow_of(const Detail*);
void prepare_geometry(const Geometry*);
Mesh* mesh_of(const Geometry*, int32_t, int32_t);
addr exchange_geometry_call(addr);
int read_geometry(ChunkReader*, GeometryReading*);
int read_geometry_header(ChunkReader*, GeometryReading*);
int read_detail(ChunkReader*, GeometryReading*);
int read_geometry_values(ChunkReader*, GeometryReading*);
int read_mesh_values(ChunkReader*, GeometryReading*, uint32_t);
int read_buffer_14(ChunkReader*, GeometryReading*);
int read_buffer_12(ChunkReader*, GeometryReading*);
int read_picture(ChunkReader*, void*);
void join(Mesh*, Mesh*);
void share_pivots(Mesh*, Mesh*);
int read_mesh(ChunkReader*, GeometryReading*);
int read_mesh_header(ChunkReader*, GeometryReading*);
int read_mesh_use(ChunkReader*, GeometryReading*);
int read_positions(ChunkReader*, GeometryReading*);
int read_normals(ChunkReader*, GeometryReading*);
int read_part_6(ChunkReader*, GeometryReading*);
int read_places(ChunkReader*, GeometryReading*);
int read_weights(ChunkReader*, GeometryReading*);
int read_faces(ChunkReader*, GeometryReading*);
int read_face_normals(ChunkReader*, GeometryReading*);
int read_strips(ChunkReader*, GeometryReading*);
int read_pivot(ChunkReader*, GeometryReading*);
int read_values(ChunkReader*, GeometryReading*);
int read_indices_8(ChunkReader*, GeometryReading*);
int read_indices_16(ChunkReader*, GeometryReading*);
int read_indexed_normals(ChunkReader*, GeometryReading*);
int read_indexed_part_6(ChunkReader*, GeometryReading*);
int read_indexed_places(ChunkReader*, GeometryReading*);
int read_indexed_face_normals(ChunkReader*, GeometryReading*);
void give_geometries();
namespace {
using port::At;
using port::function;
using port::registers;
constexpr port::Binding kGeometries[] = {
    registers<&create_buffer, At::Eax, At::Esi>(0x4347b0, "zge::create_buffer"),
    registers<pick<Buffer*(Buffer*)>(&release), At::Eax, At::Esi>(0x434820, "zge::release_buffer"),
    registers<&start_buffer, At::None, At::Eax, At::Edx>(0x434850, "zge::start_buffer"),
    registers<pick<Buffer*(const Buffer*)>(&copy), At::Eax, At::Ebx>(0x4348c0, "zge::copy_buffer"),
    function<&geometry_has_changing_material>(0x42d5b0, "zge::has_changing_material"),
    function<&start_details>(0x44f810, "zge::start_details"),
    function<&end_details>(0x44f840, "zge::end_details"),
    function<pick<int(Detail*)>(&release)>(0x44f880, "zge::release_detail"),
    registers<&share_shadow_of, At::None, At::Ecx, At::Edx>(0x44f990, "zge::share_shadow"),
    registers<pick<Detail*(const Detail*, uint32_t)>(&copy), At::Eax, At::Edi, At::Eax>(0x44fa10, "zge::copy_detail"),
    registers<&prepare_detail, At::None, At::Eax>(0x44fb40, "zge::prepare_detail"),
    function<&use_of>(0x44fcc0, "zge::use_of"),
    function<&count_uses>(0x44fcd0, "zge::count_uses"),
    function<&shadow_of>(0x44fce0, "zge::shadow_of"),
    function<&start_geometries>(0x44fd00, "zge::start_geometries"),
    function<&end_geometries>(0x44fd30, "zge::end_geometries"),
    function<&create_geometry>(0x44fd70, "zge::create_geometry"),
    function<pick<int(Geometry*)>(&release)>(0x44fdd0, "zge::release_geometry"),
    registers<pick<Geometry*(Geometry*, uint32_t)>(&copy), At::Eax, At::Eax>(0x44fe80, "zge::copy_geometry"),
    registers<&prepare_geometry, At::None, At::Edi>(0x450000, "zge::prepare_geometry"),
    function<&detail_of>(0x450030, "zge::detail_of"),
    function<&count_details>(0x450050, "zge::count_details"),
    function<&mesh_of>(0x450060, "zge::mesh_of"),
    function<&start_pictures>(0x4500f0, "zge::start_pictures"),
    function<&end_pictures>(0x4501b0, "zge::end_pictures"),
    registers<&part_of, At::Eax, At::Eax, At::Ecx>(0x4506a0, "zge::part_of"),
    registers<&set_part, At::None, At::Ecx, At::Edx, At::Eax>(0x450730, "zge::set_part"),
    function<&release_part>(0x450800, "zge::release_part"),
    function<&start_meshes>(0x450990, "zge::start_meshes"),
    function<&end_meshes>(0x4509c0, "zge::end_meshes"),
    function<pick<int(Mesh*)>(&release)>(0x450a00, "zge::release_mesh"),
    function<&release_use>(0x46cca0, "zge::release_mesh_use"),
    function<pick<Mesh*(Mesh*, uint32_t)>(&copy)>(0x450d10, "zge::copy_mesh"),
    registers<&create_part, At::Eax, At::Eax>(0x4510a0, "zge::create_part"),
    registers<&copy_part_of, At::None, At::Eax>(0x4513b0, "zge::copy_part"),
    registers<&join, At::None, At::Ecx, At::Edx>(0x451860, "zge::join_meshes"),
    function<&share_pivots>(0x4518a0, "zge::share_pivots"),
    registers<&create_drawable, At::Eax, At::Ebx>(0x451cd0, "zge::create_drawable"),
    function<&has_part>(0x451e10, "zge::has_part"),
    registers<&copy_drawable, At::Eax, At::Eax>(0x451eb0, "zge::copy_drawable"),
    registers<pick<int(MaterialSet*)>(&release), At::Eax, At::Edi>(0x46ca60, "zge::release_material_set"),
    registers<&find_kinds, At::None, At::Esi>(0x46c940, "zge::find_kinds"),
    registers<&create_material_set, At::Eax, At::Eax>(0x46c9d0, "zge::create_material_set"),
    registers<pick<MaterialSet*(const MaterialSet*, uint32_t)>(&copy), At::Eax, At::Eax>(0x46cac0, "zge::copy_material_set"),
    function<&start_mesh_uses>(0x46cc30, "zge::start_mesh_uses"),
    function<&end_mesh_uses>(0x46cc60, "zge::end_mesh_uses"),
    registers<&copy_mesh_use, At::Eax, At::Eax, At::Ebx>(0x46ccd0, "zge::copy_mesh_use"),
};
constexpr port::Binding kGeometryFiles[] = {
    function<&exchange_geometry_call>(0x447660, "zge::exchange_geometry_call"),
    function<&read_geometry>(0x447670, "zge::read_geometry"),
    function<&read_geometry_header>(0x4476c0, "zge::read_geometry_header"),
    function<&read_detail>(0x447780, "zge::read_detail"),
    function<&read_geometry_values>(0x447860, "zge::read_geometry_values"),
    function<&read_mesh_use>(0x4478f0, "zge::read_mesh_use"),
    function<&read_mesh>(0x447a00, "zge::read_mesh"),
    function<&read_mesh_header>(0x447a60, "zge::read_mesh_header"),
    registers<&finish_table, At::Eax, At::Ecx>(0x447b40, "zge::finish_table"),
    function<&read_values>(0x447c30, "zge::read_values"),
    function<&read_indices_8>(0x447cc0, "zge::read_indices_8"),
    function<&read_indices_16>(0x447d50, "zge::read_indices_16"),
    function<&read_positions>(0x447de0, "zge::read_positions"),
    function<&read_normals>(0x447f40, "zge::read_normals"),
    function<&read_indexed_normals>(0x447fa0, "zge::read_indexed_normals"),
    function<&read_part_6>(0x447ff0, "zge::read_part_6"),
    function<&read_indexed_part_6>(0x448070, "zge::read_indexed_part_6"),
    function<&read_places>(0x4480b0, "zge::read_places"),
    function<&read_indexed_places>(0x448130, "zge::read_indexed_places"),
    function<&read_weights>(0x448170, "zge::read_weights"),
    function<&read_pivot>(0x4481f0, "zge::read_pivot"),
    function<&read_faces>(0x4482c0, "zge::read_faces"),
    function<&read_face_normals>(0x448380, "zge::read_face_normals"),
    function<&read_indexed_face_normals>(0x448420, "zge::read_indexed_face_normals"),
    function<&read_strips>(0x448470, "zge::read_strips"),
    registers<&read_mesh_values, At::Eax, At::Eax>(0x448530, "zge::read_mesh_values"),
    function<&read_buffer_14>(0x4486b0, "zge::read_buffer_14"),
    function<&read_buffer_12>(0x4486d0, "zge::read_buffer_12"),
    function<&give_geometries>(0x4487f0, "zge::give_geometries"),
    function<&read_picture>(0x450420, "zge::read_picture"),
};
} // namespace
std::vector<std::span<const port::Binding>> geometry_bindings() { return {kGeometries, kGeometryFiles}; }
} // namespace xmn::zge
