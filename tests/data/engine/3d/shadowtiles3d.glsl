// The programs that keep the tiles of the shadow atlas of 3D: `shadowtiles3d_clear` sets a tile to the farthest depth before its casters draw into it, since the atlas keeps the tiles that did not change from frame to frame, `shadowtiles3d_white` sets the part of a tile in the transmittance map to white and the farthest depth before its transparent casters draw into it, and `shadowtiles3d_blur` blurs the moments of the depths of a tile of a variance filter along one direction.
@include haylen/screen.glsl
@vs shadowtiles3d_clear_vs
// The depth that the clear writes, the farthest of clip space, in its first number.
layout(binding=0) uniform shadowtiles3d_clear_params {
    vec4 clear_depth;
};

void main() {
    // A single triangle covers the viewport, which the renderer sets to the tile it clears.
    vec2 corner = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    gl_Position = vec4(corner * 2.0 - 1.0, clear_depth.x, 1.0);
}
@end

@fs shadowtiles3d_clear_fs
void main() {
}
@end

@fs shadowtiles3d_white_fs
out vec4 frag_transmittance;

void main() {
    // The triangle lies at the farthest depth, which the fragment keeps beside the light that passes whole.
    frag_transmittance = vec4(1.0, 1.0, 1.0, gl_FragCoord.z);
}
@end

@fs shadowtiles3d_blur_fs
// The blur of the moments of a tile along one direction: the step between two lookups in texels, the radius of the blur in texels in the third number and 1 in the fourth for the moments of the variance filter, which keep each moment in two parts, and the first pixel of the tile in the image it writes, in the rows of the device, in the settings.
layout(binding=0) uniform shadowtiles3d_blur_params {
    vec4 blur_settings;
    vec4 blur_origin;
};

@sampler_type moments_sampler nonfiltering
layout(binding=0) uniform texture2D moments_source;
layout(binding=0) uniform sampler moments_sampler;

out vec4 frag_moments;

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy - blur_origin.xy);
    ivec2 last = textureSize(sampler2D(moments_source, moments_sampler), 0) - 1;
    ivec2 step = ivec2(blur_settings.xy);
    float radius = blur_settings.z;
    int reach = int(ceil(radius));

    // The weights fall as a Gaussian whose deviation is half the radius, and the lookups past the edge of the tile repeat its edge.
    float spread = max(radius * 0.5, 0.5);
    vec4 sum = texelFetch(sampler2D(moments_source, moments_sampler), clamp(pixel, ivec2(0), last), 0);
    float total = 1.0;
    for (int index = 1; index <= 8; ++index) {
        if (index > reach) {
            break;
        }

        float weight = exp(-float(index * index) / (2.0 * spread * spread));
        vec4 ahead = texelFetch(sampler2D(moments_source, moments_sampler), clamp(pixel + step * index, ivec2(0), last), 0);
        vec4 behind = texelFetch(sampler2D(moments_source, moments_sampler), clamp(pixel - step * index, ivec2(0), last), 0);
        sum += weight * (ahead + behind);
        total += 2.0 * weight;
    }
    vec4 blurred = sum / total;
    if (blur_settings.w < 0.5) {
        frag_moments = blurred;
        return;
    }

    // The parts of each moment add up, and the sum splits again into the half float nearest to it and what that half float misses.
    vec2 moments = blurred.xy + blurred.zw;
    vec2 nearest = unpackHalf2x16(packHalf2x16(moments));
    frag_moments = vec4(nearest, moments - nearest);
}
@end

@program shadowtiles3d_clear shadowtiles3d_clear_vs shadowtiles3d_clear_fs
@program shadowtiles3d_white shadowtiles3d_clear_vs shadowtiles3d_white_fs
@program shadowtiles3d_blur screen_vs shadowtiles3d_blur_fs
