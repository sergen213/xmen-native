void main() { gl_Position = vec4(float((VERTEX_INDEX & 1) * 4 - 1), float((VERTEX_INDEX >> 1) * 4 - 1), 0.5, 1.0); }
