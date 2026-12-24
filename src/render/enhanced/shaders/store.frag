// The finished picture into the game's own target, which may be multisampled.
layout(XMN_TEX(0)) uniform sampler2D picture;
layout(location = 0) out vec4 out_color;
void main() { out_color = vec4(texelFetch(picture, ivec2(gl_FragCoord.xy), 0).rgb, 1.0); }
