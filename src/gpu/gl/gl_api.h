#pragma once
// OpenGL entry points, loaded at run time. A missing one fails the creation of the device.
#define GL_GLEXT_PROTOTYPES // declarations only, for decltype; every call goes through Api
#include <GL/glcorearb.h>

namespace xmn::gpu::gl {
using Proc = void (*)();
using GetProc = Proc (*)(const char*);

#define XMN_GL_FUNCTIONS(X) \
    X(AttachShader) X(BeginQuery) X(BindBuffer) X(BindBufferRange) X(BindFramebuffer) X(BindImageTexture) X(BindSampler) \
    X(BindTextureUnit) X(BindVertexArray) X(BindVertexBuffer) X(BlendColor) X(BlendEquationSeparatei) X(BlendFuncSeparatei) \
    X(BlitFramebuffer) X(BlitNamedFramebuffer) X(CheckNamedFramebufferStatus) X(ClearNamedFramebufferfi) \
    X(ClearNamedFramebufferfv) X(ClearNamedFramebufferiv) X(ClearNamedFramebufferuiv) X(ClearTexImage) X(ClientWaitSync) \
    X(ClipControl) X(ColorMaski) X(CompileShader) X(CompressedTextureSubImage2D) X(CompressedTextureSubImage3D) \
    X(CopyImageSubData) X(CopyNamedBufferSubData) X(CreateBuffers) X(CreateFramebuffers) X(CreateProgram) X(CreateQueries) \
    X(CreateSamplers) X(CreateShader) X(CreateTextures) X(CreateVertexArrays) X(CullFace) X(DebugMessageCallback) \
    X(DeleteBuffers) X(DeleteFramebuffers) X(DeleteProgram) X(DeleteShader) X(DeleteSync) X(DeleteTextures) X(DepthFunc) \
    X(DepthMask) X(DepthRangef) X(Disable) X(Disablei) X(DispatchCompute) X(DrawArrays) X(DrawArraysInstanced) \
    X(DrawElementsBaseVertex) X(DrawElementsInstancedBaseVertex) X(Enable) X(EnableVertexArrayAttrib) X(Enablei) X(EndQuery) \
    X(FenceSync) X(Finish) X(Flush) X(FrontFace) X(GenTextures) X(GenerateTextureMipmap) X(GetError) X(GetFloatv) \
    X(GetGraphicsResetStatus) X(GetIntegerv) X(GetProgramBinary) X(GetProgramInfoLog) X(GetProgramInterfaceiv) X(GetProgramResourceiv) X(GetProgramiv) \
    X(GetQueryObjectui64v) X(GetShaderInfoLog) X(GetShaderiv) X(GetString) X(GetStringi) X(GetTextureSubImage) \
    X(GetCompressedTextureSubImage) X(InvalidateNamedFramebufferData) X(LinkProgram) X(MapNamedBufferRange) X(MemoryBarrier) \
    X(NamedBufferStorage) X(NamedFramebufferDrawBuffers) X(NamedFramebufferTexture) X(NamedFramebufferTextureLayer) \
    X(ObjectLabel) X(PixelStorei) X(PointParameteri) X(PolygonMode) X(PolygonOffset) X(PopDebugGroup) X(ProgramBinary) \
    X(ProgramParameteri) X(ProgramUniform4f) X(ProvokingVertex) X(PushDebugGroup) X(QueryCounter) X(SampleMaski) \
    X(SamplerParameterf) X(SamplerParameterfv) X(SamplerParameteri) X(Scissor) X(ShaderSource) X(StencilFuncSeparate) \
    X(StencilMaskSeparate) X(StencilOpSeparate) X(TextureParameteriv) X(TextureStorage2D) X(TextureStorage2DMultisample) \
    X(TextureStorage3D) X(TextureStorage3DMultisample) X(TextureSubImage2D) X(TextureSubImage3D) X(TextureView) X(UseProgram) \
    X(VertexArrayAttribBinding) X(VertexArrayAttribFormat) X(VertexArrayBindingDivisor) X(VertexArrayElementBuffer) \
    X(VertexArrayVertexBuffer) X(ViewportIndexedf)

struct Api {
#define X(n) decltype(&::gl##n) n = nullptr;
    XMN_GL_FUNCTIONS(X)
#undef X
    const char* load(GetProc get) { // returns the first missing function
#define X(n) if (!(n = reinterpret_cast<decltype(n)>(get("gl" #n)))) return "gl" #n;
        XMN_GL_FUNCTIONS(X)
#undef X
        return nullptr;
    }
};
} // namespace xmn::gpu::gl
