// Quads that an app draws in batches: attributes of every kind, a uniform block that both stages read and several programs that share a stage.
@include library/color.glsl
@feature tinted SPRITE_TINTED

@block sprite_params
layout(binding=0) uniform sprite_params {
    vec4 clip;
    vec4 tint;
    float opacity;
    float weights[3];
    ivec2 cell;
};
@end

@vs sprite_vs
@include_block sprite_params
in vec2 corner;
in vec4 place;
in vec2 turn;
in uvec2 page;
in int mode;
out vec2 uv;
out vec2 local;
flat out uvec2 layer;
flat out int kind;

void main() {
    mat2 rotation = mat2(turn.x, turn.y, -turn.y, turn.x);
    vec2 point = place.xy + rotation * (corner * place.zw);
    uv = corner * 0.5 + 0.5;
    local = corner;
    layer = page;
    kind = mode + cell.x;
    gl_Position = vec4(point * clip.xy + clip.zw, 0.0, 1.0);
}
@end

@fs sprite_fs
@include_block sprite_params
@include_block luminance
layout(binding=0) uniform texture2DArray sprite_pages;
layout(binding=0) uniform sampler sprite_sampler;
in vec2 uv;
flat in uvec2 layer;
out vec4 frag_color;

void main() {
    vec4 color = texture(sampler2DArray(sprite_pages, sprite_sampler), vec3(uv, float(layer.x)));
#ifdef SPRITE_TINTED
    color.rgb = mix(color.rgb, tint.rgb * luminance(color.rgb), tint.a);
#endif
    frag_color = color * opacity * weights[1];
}
@end

@fs shape_fs
@include_block sprite_params
in vec2 local;
flat in int kind;
out vec4 frag_color;

float edge(vec2 point) {
    switch (kind) {
    case 0:
        return length(point) - 1.0;
    case 1:
    case 2: {
        vec2 outside = abs(point) - vec2(0.8);
        return length(max(outside, 0.0)) + min(max(outside.x, outside.y), 0.0) - 0.2;
    }
    default:
        break;
    }
    return -1.0;
}

void main() {
    float distance_to_edge = edge(local);
    float coverage = clamp(0.5 - distance_to_edge / fwidth(distance_to_edge), 0.0, 1.0);
    frag_color = tint * (coverage * opacity);
}
@end

@program sprite sprite_vs sprite_fs
@program shape sprite_vs shape_fs
@variants sprite [tinted]
