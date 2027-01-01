// The vertex shaders, step by step (see shader_steps.h). The registers hand values from one step to the next.
#include "zge/shader_registers.h"
#include "zge/shader_steps.h"

namespace xmn::zge {
namespace {
using namespace reg;
using shader::Usage;
using shader::build::Program;
using shader::build::coordinate_output;
using shader::build::colour_output;
using shader::build::kAddress;
using shader::build::kFog;
using shader::build::kPosition;

struct Writer {
    Program p{Program::Vertex};
    const Constants& c;
    explicit Writer(const Constants& constants) : c(constants) {}
    const Register halves = c.halves, zero = halves["x"], half = halves["y"], one = halves["z"], two = halves["w"];

    void fog_of(Register depth) { p.min(kFog, depth, c.fog["x"]); }
    // The place on the screen by the four rows of the matrix, the third first: the fog is by it. The scratch register holds it, as the
    // order of the operations is what makes a graphics card give the same bits.
    void matrix_to_screen(Register place) {
        const Register depth = temp(0);
        p.dp4(depth, place, constant(c.to_screen.index + 2));
        p.mov(kScreen, depth);
        p.dp4(kScreen["x"], place, c.to_screen);
        p.dp4(kScreen["y"], place, constant(c.to_screen.index + 1));
        p.dp4(kScreen["w"], place, constant(c.to_screen.index + 3));
        fog_of(depth["z"]);
    }

    // ---- where the vertex is ----------------------------------------------------------------------------------------------------------
    void place() {
        p.mov(kPlace, kVertex);
        matrix_to_screen(kPlace);
    }
    void place_by_matrix() {
        const Register screen = temp(0);
        p.mov(kPlace, kVertex);
        p.m4x4(screen, kVertex, c.to_screen);
        fog_of(screen["z"]);
        p.mov(kScreen, screen);
    }
    // The place of the vertex as four bones move it, each by its weight: kPlace.
    void blend_bones() {
        const Register moved = temp(2);
        const Register weights[4] = {kWeights["x"], kWeights["y"], kWeights["z"], kWeights["w"]};
        const Register bones[4] = {kBones["x"], kBones["y"], kBones["z"], kBones["w"]};
        p.mov(kAddress, bones[0]);
        for (uint32_t bone = 0; bone < 4; ++bone) {
            bone_rows([&](uint32_t row, Register to) { p.dp4(moved[to_part(row)], kVertex, to); });
            if (bone < 3) p.mov(kAddress, bones[bone + 1]);
            if (bone) p.mad(kPlace["xyz"], moved["xyz"], weights[bone], kPlace["xyz"]);
            else p.mul(kPlace["xyz"], moved["xyz"], weights[bone]);
        }
        p.mov(kPlace["w"], one);
    }
    static std::string_view to_part(uint32_t row) { return row == 0 ? "x" : row == 1 ? "y" : "z"; }
    template <class Use> void bone_rows(const Use& use) {
        for (uint32_t row = 0; row < 3; ++row) use(row, constant(c.bones).at_address(row));
    }
    // The original leaves the place on the screen where the unmoved vertex is; only the fog and the light know of the bones.
    void place_skinned() {
        blend_bones();
        p.m4x4(kScreen, kVertex, c.to_screen);
        const Register moved = temp(2);
        p.dp4(moved, kPlace, constant(c.to_screen.index + 2));
        fog_of(moved["z"]);
    }
    void flat() {
        p.mov(colour_output(0), kColourIn);
        p.mov(coordinate_output(0), kCoordinates);
    }
    void flat_opaque() {
        p.mov(colour_output(0), one);
        p.mov(coordinate_output(0), kCoordinates);
    }
    // A point of the picture to the screen: the size of the viewport is in kViewportSize and kViewportScale.
    void viewport() {
        p.sub(kScreen["xyz"], kScreen, kViewportSize);
        p.mul(kScreen["xyz"], kScreen, kScreen["w"]);
        p.mul(kScreen["xyz"], kScreen, kViewportScale);
    }
    void place_flat() {
        p.mov(kPlace, kVertex);
        p.add(kScreen, kVertex, kSmall["yyzw"]);
        p.mov(kFog, zero);
        viewport();
    }
    void place_screen() {
        const Register lift = constant(7);               // 0, 0.15, 0.4, 0.75
        p.add(kPlace, kVertex, lift["xxzx"]);            // 0.4 in front, so that z = 0 is not cut off
        p.dp4(kScreen["x"], kVertex, c.to_world);
        p.dp4(kScreen["y"], kVertex, constant(c.to_world.index + 1));
        p.sub(kPlace["z"], -kPlace["z"], constant(c.to_world.index + 2)["w"]);
        p.dp4(kScreen["z"], kPlace, constant(kViewProjection.index + 2));
        p.dp4(kScreen["w"], kPlace, constant(kViewProjection.index + 3));
        p.add(kScreen, kScreen, kSmall["yyzw"]);
        p.mov(kFog, zero);
        viewport();
    }
    void place_billboard() {                             // to_world holds object to view here
        const Register corner = temp(0), depth = temp(1);
        p.mov(kPlace, kVertex);
        p.m4x4(corner, kPlace, c.to_world);
        p.add(corner, corner, kCoordinatesSecond);
        p.dp4(kScreen["z"], corner, constant(kViewProjection.index + 2));
        p.dp4(depth["z"], corner, constant(kViewProjection.index + 2));
        p.min(kFog, depth["z"], c.fog["x"]);
        p.dp4(kScreen["x"], corner, kViewProjection);
        p.dp4(kScreen["y"], corner, constant(kViewProjection.index + 1));
        p.dp4(kScreen["w"], corner, constant(kViewProjection.index + 2));
    }
    void place_ripple() {
        p.mov(kPlace, kVertex);
        p.m4x4(kWaveWorld, kPlace, c.to_world);
        p.m4x4(kScreen, kWaveWorld, kViewProjection);
        p.mov(kFog, kScreen["z"]);
    }

    // ---- the normal ------------------------------------------------------------------------------------------------------------------
    void normal() {
        p.mov(kNormal, kNormalIn);
        p.m3x3(kWorldNormal, kNormal, c.to_world);
    }
    void normal_skinned() {                              // the normal in the world is the unmoved one, as in the original
        const Register turned = temp(0);
        p.mov(kAddress, kBones["x"]);
        bone_rows([&](uint32_t row, Register to) { p.dp3(turned[to_part(row)], kNormalIn, to); });
        p.mul(kNormal, turned["xyzx"], halves["zzzx"]);
        p.m3x3(kWorldNormal, kNormalIn, c.to_world);
    }
    void normal_flipped() {
        p.mov(kWorldNormal["xyz"], -kWorldNormal["xyz"]);
        p.mov(kNormal["xyz"], -kNormal["xyz"]);
    }
    void normal_normalized() {
        const Register length = temp(0);
        p.dp3(length["z"], kNormal, kNormal);
        p.rsq(length["w"], length["z"]);
        p.mul(kNormal["xyz"], -length["www"], kNormal["xyz"]);
    }

    // ---- light -----------------------------------------------------------------------------------------------------------------------
    void no_light() { p.mov(kLight, halves["xxxx"]); }
    void light_colour() { p.mul(kLight["xyz"], kLight, c.material); }
    void light_to_colour() { p.mov(colour_output(0), kLight); }
    void colour_from_vertex() {
        p.add(kLight["xyz"], kLight, kColourIn);
        p.mul(kLight["w"], kColourIn["w"], c.ambient["w"]);
        p.mov(colour_output(0), kLight);
    }
    void colour_from_ambient() {
        p.add(kLight["xyz"], kLight, c.ambient);
        p.mov(kLight["w"], c.ambient["w"]);
        p.mov(colour_output(0), kLight);
    }
    // The first light sets the colour, the others add to it.
    void shine(uint32_t n, Register amount, Register colour) {
        if (n) p.mad(kLight["xyz"], amount, colour, kLight);
        else p.mul(kLight["xyz"], amount, colour);
    }
    void far_light(uint32_t n) {
        const Register facing = temp(0);
        p.dp3(facing["x"], kNormal, -c.light(n, 0));
        p.max(facing["x"], zero, facing["x"]);
        if (n) {
            shine(n, facing["xxx"], c.light(n, c.colour));
            return;
        }
        const Register first = temp(1);
        p.mul(first["xyz"], facing["xxx"], c.light(n, c.colour));
        p.mov(kLight["xyz"], first);
    }
    // Direction and distance to a light at a point: r1.xyz unit vector, r1.w 1 / distance, r0.w distance squared.
    void towards(uint32_t n) {
        const Register to = temp(0), direction = temp(1);
        p.sub(to, c.light(n, c.position), kPlace);
        p.dp3(to["w"], to, to);
        p.rsq(direction["w"], to["w"]);
        p.mul(direction["xyz"], to["xyz"], direction["w"]);
    }
    void point_light(uint32_t n, Register numbers) {
        const Register to = temp(0), direction = temp(1), outside = temp(2), powers = temp(4);
        towards(n);
        const Register falloff = c.light(n, c.attenuation);
        p.rcp(to["w"], direction["w"]);                  // the distance from the lamp's surface, at least numbers.w
        p.add(outside["w"], to["w"], -falloff["w"]);
        p.max(to["w"], outside["w"], numbers["w"]);
        p.mul(outside["w"], to["w"], to["w"]);
        p.rsq(to["x"], outside["w"]);
        p.dst(powers, outside["w"], to["x"]);            // 1, d, d squared
        p.dp3(powers["w"], powers["xyz"], falloff["xyz"]);
        p.rcp(to["y"], powers["w"]);
        p.min(to["y"], one, to["y"]);
        p.dp3(to["x"], kNormal, direction);
        p.mul(to["x"], to["y"], to["x"]);
        p.max(to["x"], zero, to["x"]);
        shine(n, to["xxx"], c.light(n, c.colour));
    }
    void spot_light(uint32_t n) {
        const Register to = temp(0), direction = temp(1), cone = temp(2), ramp = temp(3), powers = temp(4);
        towards(n);
        const Register aim = c.light(n, 0), falloff = c.light(n, c.attenuation);
        p.dst(powers, to["w"], direction["w"]);          // 1, d, d squared
        p.dp3(powers["w"], powers["xyz"], falloff["xyz"]);
        if (n) p.mul(powers["w"], powers["w"], half);    // only the first spot light of the four is not doubled
        p.rcp(to["y"], powers["w"]);
        p.min(to["y"], one, to["y"]);
        // inside the cone 1, outside 0, between them by the cosine of the angle
        p.dp3(cone["w"], direction, -aim);
        p.mov(cone["x"], aim["w"]);
        p.mov(cone["y"], falloff["w"]);
        p.sub(ramp["xy"], cone["wy"], cone["xx"]);
        p.rcp(ramp["z"], ramp["y"]);
        p.mad(ramp["w"], ramp["x"], ramp["z"], one);
        p.max(ramp["w"], zero, ramp["w"]);
        p.min(ramp["w"], one, ramp["w"]);
        p.dp3(cone["x"], kNormal, direction);
        p.max(cone["x"], zero, cone["x"]);
        p.min(cone["x"], one, cone["x"]);
        p.mul(cone["x"], cone["x"], to["y"]);
        p.mul(cone["x"], cone["x"], ramp["w"]);
        shine(n, cone["xxx"], c.light(n, c.colour));
    }
    void fade_with_distance() {                          // kScreenConstant: near, 1 / (far - near), 0, 1
        const Register fade = temp(0);
        p.sub(fade["w"], kScreen["w"], kScreenConstant["x"]);
        p.max(fade["w"], fade["w"], kScreenConstant["z"]);
        p.mul(fade["w"], fade["w"], kScreenConstant["y"]);
        p.min(fade["w"], fade["w"], kScreenConstant["w"]);
        p.add(fade["w"], -fade["w"], kScreenConstant["w"]);
        p.mul(colour_output(0)["w"], fade["w"], kColourIn["w"]);
    }
    void colour_times_material() { p.mul(colour_output(0), c.material, kColourIn); }
    void ice_light() {                                   // kFilterA.z, .w: from where on and how fast; .y: the least
        const Register angle = temp(0);
        p.dp3(angle["x"], -c.camera, kWorldNormal);
        p.add(angle["x"], angle["x"], -kFilterA["z"]);
        p.mul(angle["x"], angle["x"], kFilterA["w"]);
        p.max(angle["y"], angle["x"], kFilterA["y"]);
        p.min(angle["z"], angle["y"], one);
        p.mov(kLight["w"], angle["z"]);
    }

    // ---- texture coordinates ----------------------------------------------------------------------------------------------------------
    void texture() { p.mov(coordinate_output(0), kCoordinates); }
    void texture_moved() {
        const Register moved = temp(0);
        p.dp4(moved["x"], kCoordinates, kTextureMatrix);
        p.dp4(moved["y"], kCoordinates, constant(kTextureMatrix.index + 1));
        p.mul(coordinate_output(0)["xy"], moved["xy"], c.texture_scale["xy"]);
    }
    void second_texture_moved() {
        const Register moved = temp(0);
        p.dp4(moved["z"], kCoordinates, kSecondTextureMatrix);
        p.dp4(moved["w"], kCoordinates, constant(kSecondTextureMatrix.index + 1));
        p.mul(coordinate_output(1)["xy"], moved["zw"], c.texture_scale["zw"]);
    }
    void second_texture_same() { p.mul(coordinate_output(1)["xy"], kCoordinates["xy"], c.texture_scale["zw"]); }
    void particle_texture(bool indirect) {
        p.mul(coordinate_output(0)["xy"], kCoordinates["xy"], c.texture_scale["xy"]);
        p.mov(coordinate_output(0)["z"], indirect ? kFilterA["x"] : kCoordinates["z"]);
    }
    // The view from the camera mirrored at the surface, to length one: r4.
    void reflection() {
        const Register world = temp(0), normal_of_world = temp(1), view = temp(2), twice = temp(3), mirrored = temp(4);
        p.m4x4(world, kPlace, c.to_world);
        p.m3x3(normal_of_world, kNormal, c.to_world);
        p.sub(twice, world, c.camera);
        p.dp3(view["w"], twice, twice);
        p.rsq(view["w"], view["w"]);
        p.mul(view, twice, view["w"]);
        p.dp3(twice, view, normal_of_world);
        p.add(twice, twice, twice);
        p.mad(mirrored["xyz"], normal_of_world, -twice, view);
        p.dp3(mirrored["w"], mirrored, mirrored);
        p.rsq(mirrored["w"], mirrored["w"]);
        p.mul(mirrored, mirrored, mirrored["w"]);
    }
    void reflection_sphere() { p.mad(coordinate_output(1)["xy"], temp(4)["xy"], half, half); }
    void distortion_heat() {
        const Register rising = temp(1);
        p.mul(coordinate_output(0)["xy"], kCoordinates["xy"], c.texture_scale["xy"]);
        p.mul(coordinate_output(3)["xy"], kCoordinates["xy"], kOtherTextureScale["zw"]);
        p.mul(rising["xy"], kCoordinates["xy"], kFilterA["zz"]);
        p.add(rising["xy"], rising["xy"], kTime["xw"]);
        p.mul(coordinate_output(2)["xy"], rising["xy"], kOtherTextureScale["xy"]);
    }
    void distortion_depth() {
        p.mul(coordinate_output(0)["xy"], kCoordinates["xy"], c.texture_scale["xy"]);
        p.mul(coordinate_output(2)["xy"], kCoordinates["xy"], kOtherTextureScale["xy"]);
    }
    void colour_matrix_textures() {                      // the matrix goes on to the pixel shader as coordinates
        p.mul(coordinate_output(0)["xy"], kCoordinates["xy"], c.texture_scale["xy"]);
        p.mov(coordinate_output(1)["xyz"], kFilterA["xyz"]);
        p.mov(coordinate_output(2)["xyz"], kFilterB["xyz"]);
        p.mov(coordinate_output(3)["xyz"], kFilterC["xyz"]);
    }
    void curved_colour_textures() {
        p.mul(coordinate_output(0)["xy"], kCoordinates["xy"], kFilterA["xy"]);
        p.mul(coordinate_output(1)["xy"], kCoordinates["xy"], kFilterB["xy"]);
        p.mul(coordinate_output(2)["xy"], kCoordinates["xy"], kFilterC["xy"]);
    }
    void bloom_textures() {
        p.mul(coordinate_output(0)["xy"], kCoordinates["xy"], c.texture_scale["xy"]);
        p.mul(coordinate_output(1)["xy"], kCoordinates["xy"], c.texture_scale["zw"]);
    }
    void blur_copy() {
        const Register corners[4] = {kCoordinates, kCoordinatesSecond, kCoordinatesThird, kCoordinatesFourth};
        for (uint32_t i = 0; i < 4; ++i) p.mov(coordinate_output(i), corners[i]);
        p.mov(kPlace, kVertex);
        p.add(kScreen, kVertex, kSmall["yyzw"]);
        p.mov(kFog, zero);
    }

    // ---- sine and cosine -------------------------------------------------------------------------------------------------------------
    // The series of Direct3D's "sincos" macro for 1.1: of work.x (an angle) result.x is the cosine, result.y the sine. It splits the turn
    // into quarters and takes a polynomial in the square. work and quarters are overwritten; result.zw keep the powers of the squares.
    void sine_cosine(Register work, Register quarters, Register result) {
        p.mul(work["x"], kSineB["w"], work["x"]);        // in turns
        p.expp(work["y"], work["x"]);                    // the part behind the point
        p.slt(quarters, work["yyyy"], kQuarters);
        p.add(quarters["yzw"], quarters["xyzw"], -quarters["xxyz"]); // one flag for each quarter
        p.dp3(work["z"], quarters["yzwx"], kQuarters["yywx"]);       // shift for the cosine
        p.dp4(work["w"], quarters, kQuarters["xxzz"]);               // and for the sine
        p.add(result["xz"], work["yyyy"], -work["zzww"]);
        p.mul(result["xz"], result["xxzz"], result["xxzz"]);
        p.mul(result["yw"], result["xxzz"], result["xxzz"]);
        p.mad(work, kSineA["xyxy"], result["yyww"], kSineA["zwzw"]);
        p.mad(work, work, result["yyww"], kSineB["xyxy"]);
        p.mad(work["xz"], work, result["xxzz"], work["yyww"]);
        p.dp4(result["x"], quarters, kSineB["yzzy"]);
        p.dp4(result["y"], quarters, kSineB["yyzz"]);
        p.mul(result["xy"], result["xyww"], work["xzww"]);
    }

    // ---- waves -----------------------------------------------------------------------------------------------------------------------
    // r4: the wave's phase, length, height and steepness; r3: direction or centre, and the frequency
    const Register wave_shape = temp(4), wave_place = temp(3);
    void wave_detail() {                                 // less height far away, by kWaveDistance
        p.dp4(kWaveDirection, kPlace, constant(c.to_screen.index + 3));
        p.sub(kWaveDirection["w"], kWaveDistance, kWaveDirection);
        p.mul(kWaveDirection["w"], kWaveDirection["w"], kWaveDistance["z"]);
        p.max(kWaveDirection["w"], kWaveDirection["w"], zero);
        p.min(kWaveDirection["w"], kWaveDirection["w"], one);
    }
    void wave_start() {
        p.mov(kPlace, kVertex);
        p.m4x4(kWaveWorld, kPlace, c.to_world);
    }
    void wave_numbers(uint32_t n) {
        p.mov(wave_shape, constant(kRipple.index + n));
        p.mov(wave_place, constant(kWave.index + n));
    }
    void wave_from_direction() { p.mov(kWaveDirection["xyz"], wave_place); }
    void wave_from_place() {
        const Register length = temp(0);
        p.sub(kWaveDirection["xyz"], wave_place, kWaveWorld);
        p.dp3(length["z"], kWaveDirection, kWaveDirection);
        p.rsq(length["w"], length["z"]);
        p.mul(kWaveDirection["xyz"], length["wwww"], kWaveDirection);
    }
    // A Gerstner wave: the vertex moves in a circle. The series writes its result over the direction and the distance factor, which the lines
    // behind it read as the original does: the move along the ground is the cosine times the steepness, the height the sine.
    void wave_move() {
        const Register angle = temp(0), quarters = temp(1), move = temp(2);
        p.dp3(angle, kWaveDirection, kWaveWorld);
        p.mul(angle["x"], angle["x"], wave_place["w"]);
        p.add(angle["x"], angle["x"], wave_shape["x"]);
        sine_cosine(angle, quarters, kWaveDirection);
        p.mul(angle["xyz"], kWaveDirection["xxx"], wave_shape["www"]);
        p.mul(move, kWaveDirection, angle);
        p.mul(move["y"], kWaveDirection["y"], -wave_shape["z"]);
        p.mad(kWaveWorld["xyz"], move["xyz"], kWaveDirection["w"], kWaveWorld["xyz"]);
    }
    void wave_normal_start() { p.mov(kNormal["xyz"], halves["xzx"]); }
    void wave_normal() {
        const Register slope = temp(0);
        p.mul(slope, kWaveDirection, wave_place["wwww"]);
        p.mul(slope, slope, wave_shape["zzzz"]);
        p.mul(slope, slope, kWaveDirection["w"]);
        p.mad(kNormal["xz"], kWaveDirection["xx"], slope["xz"], kNormal["xz"]);
    }
    void wave_normal_end() { p.mov(kNormal["y"], kQuarters["y"]); }
    void wave_end() {
        p.m4x4(kScreen, kWaveWorld, kViewProjection);
        fog_of(kScreen["z"]);
    }
    // A ring that runs out from the middle of the object, and texture coordinates from where the vertex lands on the screen.
    void ripple_end() {
        const Register square = temp(8), root = temp(9), angle = temp(10), shape = temp(6), sine = temp(0), decay = temp(1), phase = temp(2), screen = temp(4);
        p.dp3(square, kPlace, kPlace);
        p.rsq(root, square);
        p.rcp(angle, root);                              // the distance from the middle
        p.mov(shape, kRipple);                           // time, frequency, height, phase
        p.mad(angle["x"], shape["y"], angle["y"], shape["w"]);
        p.mov(phase, angle);
        sine_cosine(angle, decay, sine);
        p.mul(decay["x"], constant(kRipple.index + 1)["x"], phase["y"]);
        p.sub(decay["x"], one, decay["x"]);
        p.max(decay["x"], zero, decay["x"]);
        p.mul(sine["z"], shape["z"], sine["y"]);
        p.mul(sine["z"], kRipple["x"], sine["z"]);
        p.mul(sine["z"], decay["x"], sine["z"]);
        p.add(kWaveWorld["z"], kWaveWorld["z"], sine["z"]);
        p.m4x4(screen, kWaveWorld, kViewProjection);
        p.mul(screen["xyz"], screen, kViewportScale);
        p.rcp(decay["x"], screen["w"]);
        p.mad(screen["xyz"], screen, decay["x"], kViewportSize);
        p.mul(coordinate_output(0)["xy"], kScreenConstant["xy"], screen["xy"]);
    }

    // ---- particles -------------------------------------------------------------------------------------------------------------------
    // The vertex carries where the particle began, its age (in the colour) and its first velocity (in the normal). Out: kPlace in the object,
    // r0 in the view, kLight its colour, r1 its size.
    void particle() {
        const Register motion = temp(0), size = temp(1), pull = temp(2), age = temp(3);
        const Register force = constant(40), colours = constant(41), sizes = constant(30), numbers = constant(22), size_factors = constant(68);
        const Register old = kColourIn["x"];
        p.min(age, old, numbers["w"]);                   // it moves no longer than this
        p.mad(pull, -kNormalIn, force["w"], force);
        p.dp3(motion["w"], kNormalIn, kNormalIn);
        p.rsq(motion["w"], motion["w"]);
        p.mul(motion["xyz"], kNormalIn, motion["w"]);
        p.mad(pull, motion, sizes["w"], pull);
        p.mul(motion, pull, half);                       // where it is: start + velocity * age + pull * age squared / 2
        p.mad(motion, motion, age, kNormalIn);
        p.mad(kPlace, motion, age, kVertex);
        p.mov(kPlace["w"], one);
        p.mul(motion, numbers["y"], old);                // place in the tables of eight colours and sizes
        p.mov(kAddress, motion["x"]);
        p.expp(motion, motion["w"]);                     // motion.y: the part behind the point
        p.mad(size, -motion["yyyy"], colours.at_address(0), colours.at_address(0));
        p.mad(kLight, colours.at_address(1), motion["yyyy"], size);
        p.mul(kLight["w"], kLight["w"], numbers["z"]);
        p.mad(size, old, size_factors["xy"], size_factors["zw"]);
        p.mad(pull, -motion["y"], sizes.at_address(0)["x"], sizes.at_address(0)["x"]);
        p.mad(pull, sizes.at_address(1)["x"], motion["y"], pull);
        p.mul(size, size, pull);
        p.m4x4(motion, kPlace, c.to_world);
    }
    // The corner of the square, -1 or 1 in each direction.
    void corner(Register to) { p.mad(to["xy"], kCoordinates["zw"], two, -one); }
    void billboard() {
        const Register view = temp(0), size = temp(1), at = temp(2);
        corner(at);
        p.mad(view["xy"], size, at, view);
    }
    void billboard_angle() {
        const Register size = temp(1), turn = temp(2), age = temp(3), at = temp(4), angle = temp(5);
        const Register spin = constant(24);              // xy: the middle of the turn, z: half the acceleration, w: the speed
        corner(at);
        p.mul(at["xy"], size, at);
        p.mad(at["xy"], size, spin, at);
        p.min(age, kColourIn["x"], constant(22)["x"]);   // the turn comes to a stop
        p.mad(angle["x"], spin["z"], age, spin["w"]);
        p.mad(angle["x"], age, angle["x"], kCoordinatesSecond["x"]);
        sine_cosine(angle, age, turn);
    }
    void billboard_turn_z() {
        const Register view = temp(0), size = temp(1), turn = temp(2), at = temp(4);
        p.mad(view["x"], at["x"], turn["x"], view["x"]);
        p.mad(view["x"], at["y"], turn["y"], view["x"]);
        p.mad(view["y"], at["x"], -turn["y"], view["y"]);
        p.mad(view["y"], at["y"], turn["x"], view["y"]);
        p.mad(view["xy"], size, -constant(24), view);
    }
    void billboard_turn_x() {
        const Register view = temp(0), size = temp(1), turn = temp(2), at = temp(4);
        p.add(view["x"], view["x"], at["x"]);
        p.mad(view["y"], at["y"], turn["y"], view["y"]);
        p.mad(view["z"], at["y"], turn["x"], view["z"]);
        p.mad(view["xy"], size, -constant(24), view);
    }
    void billboard_turn_y() {
        const Register view = temp(0), size = temp(1), turn = temp(2), at = temp(4);
        p.mad(view["x"], at["x"], turn["y"], view["x"]);
        p.add(view["y"], view["y"], at["y"]);
        p.mad(view["z"], at["x"], turn["x"], view["z"]);
        p.mad(view["xy"], size, -constant(24), view);
    }
    void particle_project() {
        const Register view = temp(0);
        p.m4x4(kScreen, view, kViewProjection);
        p.min(kFog, view["z"], c.fog["x"]);
    }

    // ---- which step is which ----------------------------------------------------------------------------------------------------------
    void step(Step s) {
        if (s >= Step::Light1Far && s <= Step::Light4Spot) {
            const uint32_t n = (uint32_t(s) - uint32_t(Step::Light1Far)) / 3;
            switch (LightKind((uint32_t(s) - uint32_t(Step::Light1Far)) % 3 + 1)) {
            case LightKind::Far: far_light(n); return;
            case LightKind::Point: point_light(n, kSmall); return;
            default: spot_light(n); return;
            }
        }
        switch (s) {
        case Step::Declarations: case Step::Finish: case Step::Count: break;
        case Step::Flat: flat(); break;
        case Step::FlatOpaque: flat_opaque(); break;
        case Step::PlaceFlat: place_flat(); break;
        case Step::PlaceScreen: place_screen(); break;
        case Step::Place: place(); break;
        case Step::PlaceByMatrix: place_by_matrix(); break;
        case Step::PlaceSkinned: place_skinned(); break;
        case Step::PlaceBillboard: place_billboard(); break;
        case Step::PlaceRipple: place_ripple(); break;
        case Step::Normal: normal(); break;
        case Step::NormalSkinned: normal_skinned(); break;
        case Step::NormalFlipped: normal_flipped(); break;
        case Step::NormalRipple: normal(); break;
        case Step::NormalNormalized: normal_normalized(); break;
        case Step::NoLight: case Step::Light1None: no_light(); break;
        case Step::LightColour: light_colour(); break;
        case Step::Light2None: case Step::Light3None: case Step::Light4None: case Step::LightToColour: light_to_colour(); break;
        case Step::ColourFromVertex: colour_from_vertex(); break;
        case Step::ColourFromAmbient: colour_from_ambient(); break;
        case Step::FadeWithDistance: fade_with_distance(); break;
        case Step::ColourTimesMaterial: colour_times_material(); break;
        case Step::IceLight: ice_light(); break;
        case Step::Texture: texture(); break;
        case Step::TextureMoved: texture_moved(); break;
        case Step::SecondTextureMoved: second_texture_moved(); break;
        case Step::SecondTextureSame: second_texture_same(); break;
        case Step::ParticleTexture: particle_texture(false); break;
        case Step::ParticleTextureIndirect: particle_texture(true); break;
        case Step::Reflection: reflection(); break;
        case Step::ReflectionSphere: reflection_sphere(); break;
        case Step::DistortionHeat: distortion_heat(); break;
        case Step::DistortionDepth: distortion_depth(); break;
        case Step::ColourMatrixTextures: colour_matrix_textures(); break;
        case Step::CurvedColourTextures: curved_colour_textures(); break;
        case Step::BloomTextures: bloom_textures(); break;
        case Step::BlurCopy: blur_copy(); break;
        case Step::WaveDetail: wave_detail(); break;
        case Step::WaveStart: wave_start(); break;
        case Step::WaveOne: case Step::WaveTwo: case Step::WaveThree: case Step::WaveFour: wave_numbers(uint32_t(s) - uint32_t(Step::WaveOne)); break;
        case Step::WaveFromDirection: wave_from_direction(); break;
        case Step::WaveFromPlace: wave_from_place(); break;
        case Step::WaveMove: wave_move(); break;
        case Step::WaveNormalStart: wave_normal_start(); break;
        case Step::WaveNormal: wave_normal(); break;
        case Step::WaveNormalEnd: wave_normal_end(); break;
        case Step::WaveEnd: wave_end(); break;
        case Step::RippleEnd: ripple_end(); break;
        case Step::Particle: particle(); break;
        case Step::Billboard: billboard(); break;
        case Step::BillboardAngle: billboard_angle(); break;
        case Step::BillboardTurnX: billboard_turn_x(); break;
        case Step::BillboardTurnY: billboard_turn_y(); break;
        case Step::BillboardTurnZ: billboard_turn_z(); break;
        case Step::ParticleProject: particle_project(); break;
        default: break;                                  // the lights, above
        }
    }
    std::vector<uint32_t> finish() {
        p.mov(kPosition, kScreen);
        return std::move(p).code();
    }
};
// What the device reads of each element of the vertex goes into the register that the steps expect there.
void declare(Program& p, const VertexElement& e) {
    enum : uint8_t { Position = 0, BlendWeight = 1, BlendIndices = 2, Normal = 3, TextureCoordinate = 5, Tangent = 6, TransformedPosition = 9, Colour = 10 };
    switch (e.usage) {
    case Position: case TransformedPosition: p.declare(Usage::Position, 0, kVertex); break;
    case BlendWeight: p.declare(Usage::BlendWeight, 0, kWeights); break;
    case BlendIndices: p.declare(Usage::BlendIndices, 0, kBones); break;
    case Normal: p.declare(Usage::Normal, 0, kNormalIn); break;
    case Colour: p.declare(Usage::Color, 0, kColourIn); break;
    case TextureCoordinate: if (e.index < 4) p.declare(Usage::TexCoord, e.index, input(kCoordinates.index + e.index)); break;
    case Tangent: if (e.index < 2) p.declare(Usage::Color, e.index, input(kSecondCorner.index + e.index)); break; // named colours, as the original does
    default: break;
    }
}
} // namespace

std::vector<uint32_t> vertex_shader_code(std::span<const VertexElement> format, std::span<const Step> steps) {
    Writer w(kUsual);
    for (const VertexElement& e : format) {
        if (e.stream == 0xff) break;
        declare(w.p, e);
    }
    for (const Step s : steps) w.step(s);
    return w.finish();
}
std::vector<uint32_t> replacement_shader_code() {
    static constexpr VertexElement kFormat[] = {{0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 3, 0}, {0, 0, 0, 0, 10, 0}, {0, 0, 0, 0, 5, 0}}; // place, normal, colour, coordinates
    static constexpr Step kSteps[] = {Step::Place, Step::NoLight, Step::ColourFromVertex, Step::Texture};
    return vertex_shader_code(kFormat, kSteps);
}
std::vector<uint32_t> nothing_shader_code() {
    Program p(Program::Vertex);
    p.declare(Usage::Position, 0, kVertex);
    p.mov(kPosition, kVertex);
    return std::move(p).code();
}
std::vector<uint32_t> lit_shader_code(uint32_t lights, bool ambient, bool textured, bool reflects, bool sphere) {
    Writer w(kLitConstants);
    Program& p = w.p;
    p.declare(Usage::Position, 0, kVertex);
    p.declare(Usage::BlendWeight, 0, kWeights);
    p.declare(Usage::Normal, 0, kNormalIn);
    p.declare(Usage::Color, 0, kColourIn);
    p.declare(Usage::TexCoord, 0, kCoordinates);
    p.declare(Usage::BlendIndices, 0, kBones);
    // Unlike the steps of a material, place and normal follow the bones all the way.
    w.blend_bones();
    const Register turned = temp(0);
    w.matrix_to_screen(kPlace);
    p.mov(kNormal, w.halves["xxxx"]);
    p.mov(kAddress, kBones["x"]);
    w.bone_rows([&](uint32_t row, Register to) { p.dp3(turned[Writer::to_part(row)], kNormalIn, to); });
    p.mul(kNormal["xyz"], turned["xyz"], w.halves["zzz"]);
    p.m3x3(kWorldNormal["xyz"], kNormal, kLitConstants.to_world);
    for (uint32_t n = 0; n < lights; ++n) w.point_light(n, kLitNumbers);
    if (lights) w.light_colour();
    else w.no_light();
    if (ambient) w.colour_from_ambient();
    else w.colour_from_vertex();
    if (textured) w.texture();
    if (reflects) w.reflection();
    if (sphere) w.reflection_sphere();
    return w.finish();
}
std::vector<uint32_t> shadow_shader_code() {
    // Its constants have other places: kFilterA the light, kFilterB.y how far the shadow goes, c2 the halves, c3 the matrix, c7 the colour.
    static constexpr Constants kShadow{constant(0), constant(2), constant(0), constant(3), constant(0), constant(0), constant(0), constant(7), constant(0), 0, 0, 0, 0, 0};
    Writer w(kShadow);
    Program& p = w.p;
    p.declare(Usage::Position, 0, kVertex);
    p.declare(Usage::BlendWeight, 0, kWeights);
    p.declare(Usage::BlendIndices, 0, kBones);
    p.declare(Usage::Color, 0, kSecondCorner);
    p.declare(Usage::Color, 1, kThirdCorner);
    // The three corners of the triangle, each as its bone moves it.
    const Register second = temp(0), third = temp(1);
    const std::pair<Register, Register> corners[3] = {{kPlace, kVertex}, {second, kSecondCorner}, {third, kThirdCorner}};
    const Register bones[3] = {kBones["x"], kBones["y"], kBones["z"]};
    for (uint32_t i = 0; i < 3; ++i) {
        p.mov(kAddress, bones[i]);
        w.bone_rows([&](uint32_t row, Register to) { p.dp4(corners[i].first[Writer::to_part(row)], corners[i].second, to); });
    }
    const Register away = temp(2), edge = temp(3), moved = temp(1), facing = temp(0), extrude = temp(3);
    p.sub(away["xyz"], second, kPlace);
    p.sub(edge["xyz"], third, second);
    p.mul(kNormal["xyz"], away["zxy"], edge["yzx"]);
    p.mad(kNormal["xyz"], away["yzx"], edge["zxy"], -kNormal);
    p.add(away["xyz"], kPlace["xyz"], -kFilterA["xyz"]);
    p.mul(away["xyz"], away["xyz"], kFilterB["yyy"]);
    p.mov(moved["w"], kShadow.halves["z"]);
    p.dp3(facing["x"], away, -kNormal);
    p.slt(extrude["x"], facing["x"], kFilterB["w"]);    // the side away from the light goes on
    p.mad(moved["xyz"], away["xyz"], extrude["xxx"], kPlace["xyz"]);
    p.m4x4(kScreen, moved, kShadow.to_screen);
    p.mov(shader::build::colour_output(0), kShadow.material);
    return w.finish();
}
} // namespace xmn::zge
