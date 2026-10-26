// The passes of the automatic exposure of a 3D view. The luminance pass takes the light of the view into a small image of the base 2 logarithm of its luminance, each texel the average of 16 lookups across its part of the view, the reduce pass averages 4 by 4 texels of such an image into one, until one texel holds the average light of the view in stops, and the adapt pass moves the exposure of the view, in stops, from its value of the frame before toward the one that takes that light to middle gray. The luminance pass of a view of two eyes takes the variant `layer`, which averages the light of both eyes, so both eyes show one exposure.
@include haylen/screen.glsl
@include haylen/3d/tone3d.glsl

@feature layer HAYLEN_LAYER
@variants exposure3d_luminance [layer]

@fs exposure3d_luminance_fs
// The settings: the distance between the lookups of a texel in the coordinates of the view, a quarter of the part of the view that each texel covers, on each axis, and 1 in the third number for a view of 8 bits, whose image holds its light compressed.
layout(binding=0) uniform exposure3d_luminance_params {
    vec4 settings;
};
#ifdef HAYLEN_LAYER
// The light of both eyes of a view of two eyes, the layers of one image, which share one exposure.
layout(binding=0) uniform texture2DArray view_texture;
#else
layout(binding=0) uniform texture2D view_texture;
#endif
layout(binding=0) uniform sampler view_sampler;

@include_block haylen_tone3d

in vec2 uv;
out vec4 frag_color;

// The logarithm of the luminance of the light at the point, in the layer of an eye of a view of two eyes.
float read_stops(vec2 point, float eye) {
#ifdef HAYLEN_LAYER
    vec3 light = texture(sampler2DArray(view_texture, view_sampler), vec3(point, eye)).rgb;
#else
    vec3 light = texture(sampler2D(view_texture, view_sampler), point).rgb;
#endif
    if (settings.z > 0.5) {
        light = haylen_expand_light(light);
    }
    return log2(max(dot(light, vec3(0.2126, 0.7152, 0.0722)), 0.0001));
}

// A view of two eyes averages the lookups of both eyes, so both eyes take one exposure.
void main() {
    vec2 step = settings.xy;
    float total = 0.0;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            vec2 point = uv + (vec2(float(x), float(y)) - 1.5) * step;
#ifdef HAYLEN_LAYER
            total += 0.5 * (read_stops(point, 0.0) + read_stops(point, 1.0));
#else
            total += read_stops(point, 0.0);
#endif
        }
    }
    frag_color = vec4(total / 16.0, 0.0, 0.0, 1.0);
}
@end

@fs exposure3d_reduce_fs
@sampler_type source_sampler nonfiltering
layout(binding=0) uniform texture2D source_texture;
layout(binding=0) uniform sampler source_sampler;

out vec4 frag_color;

void main() {
    ivec2 first = ivec2(gl_FragCoord.xy) * 4;
    float total = 0.0;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            total += texelFetch(sampler2D(source_texture, source_sampler), first + ivec2(x, y), 0).r;
        }
    }
    frag_color = vec4(total / 16.0, 0.0, 0.0, 1.0);
}
@end

@fs exposure3d_adapt_fs
// The settings: the most stops the exposure moves toward a brighter image and toward a darker one in this frame, and its least and most stops. The target: the stops of middle gray with the compensation, and 1 in its second number for the first frame of the view, which takes its exposure at once.
layout(binding=0) uniform exposure3d_adapt_params {
    vec4 settings;
    vec4 target;
};
@sampler_type exposure_sampler nonfiltering
layout(binding=0) uniform texture2D average_texture;
layout(binding=0) uniform sampler exposure_sampler;
layout(binding=1) uniform texture2D previous_texture;

out vec4 frag_color;

void main() {
    float average = texelFetch(sampler2D(average_texture, exposure_sampler), ivec2(0), 0).r;
    float wanted = clamp(target.x - average, settings.z, settings.w);
    if (target.y > 0.5) {
        frag_color = vec4(wanted, 0.0, 0.0, 1.0);
        return;
    }

    float previous = texelFetch(sampler2D(previous_texture, exposure_sampler), ivec2(0), 0).r;
    float moved = previous + clamp(wanted - previous, -settings.y, settings.x);
    frag_color = vec4(clamp(moved, settings.z, settings.w), 0.0, 0.0, 1.0);
}
@end

@program exposure3d_luminance screen_vs exposure3d_luminance_fs
@program exposure3d_reduce screen_vs exposure3d_reduce_fs
@program exposure3d_adapt screen_vs exposure3d_adapt_fs
