// The passes that keep a 3D view from flashing. The measure pass takes the colors of the display into a small image of their luminance, each texel the average of 16 lookups across its part of the view. The limit pass averages 4 by 4 texels of it into each cell of a coarse grid and keeps next to that average the luminance that the cell may show, which falls with the average at once and rises toward it by a bounded step in each frame. The dim pass scales the colors of each pixel by the share that the cells around it may show. The measure pass of a view of two eyes takes the variant `layer`, which averages both eyes, so both eyes dim alike, and its dim pass the variant `stereo`.
@include haylen/screen.glsl
@include haylen/3d/stereo3d.glsl

@feature layer HAYLEN_LAYER
@variants flash3d_measure [layer]
@variants flash3d_dim [stereo]

@fs flash3d_measure_fs
// The settings: the distance between the lookups of a texel in the coordinates of the view, a quarter of the part of the view that each texel covers.
layout(binding=0) uniform flash3d_measure_params {
    vec4 settings;
};
#ifdef HAYLEN_LAYER
layout(binding=0) uniform texture2DArray view_texture;
#else
layout(binding=0) uniform texture2D view_texture;
#endif
layout(binding=0) uniform sampler view_sampler;

in vec2 uv;
out vec4 frag_color;

float read_luminance(vec2 point, float eye) {
#ifdef HAYLEN_LAYER
    vec3 light = texture(sampler2DArray(view_texture, view_sampler), vec3(point, eye)).rgb;
#else
    vec3 light = texture(sampler2D(view_texture, view_sampler), point).rgb;
#endif
    return max(dot(light, vec3(0.2126, 0.7152, 0.0722)), 0.0);
}

void main() {
    float total = 0.0;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            vec2 point = uv + (vec2(float(x), float(y)) - 1.5) * settings.xy;
#ifdef HAYLEN_LAYER
            total += 0.5 * (read_luminance(point, 0.0) + read_luminance(point, 1.0));
#else
            total += read_luminance(point, 0.0);
#endif
        }
    }
    frag_color = vec4(total / 16.0, 0.0, 0.0, 1.0);
}
@end

@fs flash3d_limit_fs
// The settings: the most that the luminance of a cell rises in this frame, and 1 in the second number for a frame that shows its light at once, such as the first one of a view.
layout(binding=0) uniform flash3d_limit_params {
    vec4 settings;
};
@sampler_type cell_sampler nonfiltering
layout(binding=0) uniform texture2D measured_texture;
layout(binding=0) uniform sampler cell_sampler;
layout(binding=1) uniform texture2D previous_texture;

out vec4 frag_color;

void main() {
    ivec2 cell = ivec2(gl_FragCoord.xy);
    float total = 0.0;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            total += texelFetch(sampler2D(measured_texture, cell_sampler), cell * 4 + ivec2(x, y), 0).r;
        }
    }

    float average = total / 16.0;
    if (settings.y > 0.5) {
        frag_color = vec4(average, average, 0.0, 1.0);
        return;
    }

    float previous = texelFetch(sampler2D(previous_texture, cell_sampler), cell, 0).r;
    frag_color = vec4(min(average, previous + settings.x), average, 0.0, 1.0);
}
@end

@fs flash3d_dim_fs
// The size: 1 over the size of the view in pixels.
layout(binding=0) uniform flash3d_dim_params {
    vec4 size;
};

@include_block haylen_stereo3d

@sampler_type light_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;
layout(binding=1) uniform texture2D limit_texture;
layout(binding=1) uniform sampler limit_sampler;

out vec4 frag_color;

const float kDarkest = 0.0005;

void main() {
    vec4 light = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0);
    vec2 cell = textureLod(sampler2D(limit_texture, limit_sampler), gl_FragCoord.xy * size.xy, 0.0).rg;
    float share = min((cell.r + kDarkest) / (cell.g + kDarkest), 1.0);
    frag_color = vec4(light.rgb * share, light.a);
}
@end

@program flash3d_measure screen_vs flash3d_measure_fs
@program flash3d_limit screen_vs flash3d_limit_fs
@program flash3d_dim stereo3d_vs flash3d_dim_fs
