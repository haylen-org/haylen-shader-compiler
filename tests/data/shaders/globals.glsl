// Global variables of a stage: one that every function reads, and one that the stage only writes.
@vs globals_vs
in vec4 position;
out vec2 uv;

void main() {
    uv = position.xy;
    gl_Position = position;
}
@end

@fs globals_fs
in vec2 uv;
out vec4 frag_color;
vec3 shared_color;
float written_alone;

void fill() {
    shared_color = vec3(uv, 0.5);
    written_alone = uv.x * 2.0;
}

void main() {
    fill();
    frag_color = vec4(shared_color, 1.0);
}
@end

@program globals globals_vs globals_fs
