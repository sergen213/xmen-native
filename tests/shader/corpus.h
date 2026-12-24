#pragma once
// Valid shaders that the malformed-bytecode tests start from. Together they hold every kind of operand and block.
namespace xmn::shader::test {
constexpr const char* kCorpus[] = {
    "vs_1_1\ndef c5, 1, 2, 3, 4\ndcl_position v0\ndcl_blendindices v1\nmov a0.x, v1.x\nm4x4 oPos, v0, c[a0.x + 1]\nmad r0, v0, c5, -v1.y\nlit r1, r0\nexpp r2.x, r0.x\n"
    "logp r2.y, r0.x\ndst r3, r0, r2\nmov oD0, r3\nmov oD1.xyz, r2\nmin oFog, r0.x, c2.x\nmov oPts, r0.x\nmov oT0, v0\nmov oT3.xy, r1",
    "ps_1_1\ndef c1, 5, 0.5, 0, 1\ntex t0\ntexm3x3pad t1, t0_bx2\ntexm3x3pad t2, t0_bx2\ntexm3x3spec t3, t0_bx2, c0\nmul_x2_sat r0.rgb, t0_bias, 1-v0\n+mov_d2 r0.a, -v1.a\n"
    "lrp r0, r0.a, t3, c1\ncnd r0, r0.a, r0, v0",
    "ps_1_3\ntex t0\ntexbeml t1, t0\ntexm3x2pad t2, t0\ntexm3x2depth t3, t0\ndp4 r1, t1, v0\ncmp r0, r1, t0, c0",
    "ps_1_4\ntexld r0, t0_dw.xyw\ntexcrd r1.xyz, t1\nphase\ntexkill r1\ntexld r2, r1_dz.xyz\nbem r0.xy, r0, r2_x2\nmov r0.a, r0.b\n+mov r0.rgb, r0.a\nmov r5, r2\ntexdepth r5",
    "vs_2_x\ndefi i1, 3, 0, 1, 0\ndefb b2, true\ndcl_position v0\nloop aL, i1\nif_lt v0.x, c1.x\nmov r1, c[aL + 2]\nbreak_ne r1.x, c1.y\nelse\nadd r1, r1, v0\nendif\nendloop\nrep i2\n"
    "call l1\ncallnz l2, !b3\nendrep\nsetp_gt p0, r1, c0\n(!p0) mov oPos, r1\nif p0.x\nmova a0.y, r1\nmov oT1, c[a0.y]\nendif\nret\nlabel l1\nnrm r1, v0\ncall l2\nret\nlabel l2\nrcp r1, r1.x\npow r2, r1.x, r1.x\n"
    "crs r1.xyz, r1, r2\nret",
    "ps_2_x\ndcl t0\ndcl v0\ndcl_2d s0\ndcl_cube s1\ntexldp r0, t0, s0\ntexldb r1, t0, s1\nsincos r2.xy, r0.x, c0, c1\ndp2add r2, r0, r1, r2.x\ndsx r3, r2\ntexldd r3, r2, s0, r3, r3\n"
    "if b0\ntexkill r2\nendif\nmov oC0, r3\nmov oC1, r0\nmov oDepth, r1.x",
    "vs_3_0\ndcl_position v0\ndcl_position o0\ndcl_texcoord5 o1.xy\ndcl_texcoord6 o1.zw\ndcl_normal o2\ndcl_fog o3.x\ndcl_psize o4\ndcl_2d s0\nmov o0, v0\ntexldl r0, v0, s0\nmova a0.x, r0\n"
    "mov o[a0.x + 1], v[a0.x]\nmov o3, r0.x\nmov o4, r0",
    "ps_3_0\ndcl_texcoord0_centroid v0.xy\ndcl_texcoord1 v0.zw\ndcl_normal v1\ndcl_fog v2.x\ndcl vPos.xy\ndcl vFace\ndcl_volume s3\ndefi i0, 4, 0, 1, 0\nmov r0, c3\nloop aL, i0\nmad r0, r0, v[aL], vPos\nendloop\n"
    "texldl r1, v1, s3\nadd_sat r0, r1, vFace\nmov oC0, r0\nmov oC3, v2.x",
};
} // namespace xmn::shader::test
