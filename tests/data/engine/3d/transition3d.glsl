// The scene transitions of 3D, which mix the outgoing and the incoming images of a change by how far the surfaces of the incoming scene lie from its camera: `depthBlend` brings the incoming scene in from its nearest surfaces to its farthest ones through a soft edge, `depthWipe` sweeps a front with a glowing edge in the color of the transition through the depth of both scenes, and `depthDissolve` brings its pixels in in random order, the nearest surfaces first.
@include haylen/screen.glsl
@include haylen/3d/view3d.glsl

@fs transition3d_fs
// The settings: the kind, 0 for `depthBlend`, 1 for `depthWipe` and 2 for `depthDissolve`, the eased progress from 0 to 1 and the share of the depth that a soft edge spans, then the color of the edge of a wipe. Each image then takes four rows: the size, the offsets and the depth of `ViewEffect3D::Reconstruction` of the last 3D view that drew into it, and its range: the nearest and the farthest distances of its surfaces, the depth where no surface drew and 1 when a 3D view filled its depth.
layout(binding=0) uniform transition3d_params {
    vec4 settings;
    vec4 color;
    vec4 outgoing_size;
    vec4 outgoing_offsets;
    vec4 outgoing_depth;
    vec4 outgoing_range;
    vec4 incoming_size;
    vec4 incoming_offsets;
    vec4 incoming_depth;
    vec4 incoming_range;
};
layout(binding=0) uniform texture2D outgoing_image;
layout(binding=0) uniform sampler outgoing_sampler;
layout(binding=1) uniform texture2D incoming_image;
layout(binding=1) uniform sampler incoming_sampler;
@sample_type outgoing_depth_image depth
@sampler_type outgoing_depth_sampler nonfiltering
layout(binding=2) uniform texture2D outgoing_depth_image;
layout(binding=2) uniform sampler outgoing_depth_sampler;
@sample_type incoming_depth_image depth
@sampler_type incoming_depth_sampler nonfiltering
layout(binding=3) uniform texture2D incoming_depth_image;
layout(binding=3) uniform sampler incoming_depth_sampler;

in vec2 uv;
out vec4 frag_color;

@include_block haylen_view3d

// The share of the depth of a scene where a pixel lies: 0 at its nearest surface and 1 at its farthest one, and 1 where no surface drew or no 3D view filled its depth, so the sky and the scenes of 2D come last.
float depth_share(float depth, vec4 size, vec4 offsets, vec4 numbers, vec4 range) {
    if (range.w < 0.5 || depth == range.z) {
        return 1.0;
    }
    float distance = haylen_view_distance(depth, size, offsets, numbers);
    return clamp((distance - range.x) / max(range.y - range.x, 0.001), 0.0, 1.0);
}

// Interleaved gradient noise, which spreads the order of the pixels of a dissolve evenly over the screen.
float pixel_noise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

void main() {
    ivec2 outgoing_texel = ivec2(uv * vec2(textureSize(sampler2D(outgoing_depth_image, outgoing_depth_sampler), 0)));
    ivec2 incoming_texel = ivec2(uv * vec2(textureSize(sampler2D(incoming_depth_image, incoming_depth_sampler), 0)));
    float outgoing_depth_value = texelFetch(sampler2D(outgoing_depth_image, outgoing_depth_sampler), outgoing_texel, 0).r;
    float incoming_depth_value = texelFetch(sampler2D(incoming_depth_image, incoming_depth_sampler), incoming_texel, 0).r;
    float outgoing_share = depth_share(outgoing_depth_value, outgoing_size, outgoing_offsets, outgoing_depth, outgoing_range);
    float incoming_share = depth_share(incoming_depth_value, incoming_size, incoming_offsets, incoming_depth, incoming_range);
    vec4 before = texture(sampler2D(outgoing_image, outgoing_sampler), uv);
    vec4 after = texture(sampler2D(incoming_image, incoming_sampler), uv);

    // The front runs from just before the nearest surfaces to just past the farthest ones, so each end of the progress shows one scene alone.
    float progress = settings.y;
    float edge = settings.z;
    float front = progress * (1.0 + 2.0 * edge) - edge;
    int kind = int(settings.x + 0.5);
    if (kind == 2) {
        float order = mix(pixel_noise(gl_FragCoord.xy), incoming_share, 0.6);
        frag_color = order < progress ? after : before;
        return;
    }
    if (kind == 1) {
        float revealed = 1.0 - smoothstep(front - edge * 0.25, front + edge * 0.25, incoming_share);
        float shown_share = mix(outgoing_share, incoming_share, revealed);
        float glow = (1.0 - smoothstep(0.0, edge, abs(shown_share - front))) * color.a;
        frag_color = mix(mix(before, after, revealed), vec4(color.rgb, 1.0), glow);
        return;
    }
    float revealed = 1.0 - smoothstep(front - edge, front + edge, incoming_share);
    frag_color = mix(before, after, revealed);
}
@end

@program transition3d screen_vs transition3d_fs
