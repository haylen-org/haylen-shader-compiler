// The shafts of light of a 3D view, the rays that a bright light casts through a dusty or hazy air past the edges of what hides it. The program `shafts3d_mask` draws, into an image of half the size of the view, the light that the open sky around a light gives off: the light times a glow that fades from its place, where no surface hides it, by the share of the four pixels of the depth image under each pixel. The program `shafts3d_blur` spreads that light along the line from each pixel toward the light with eight lookups, each nearer to the light than the one before by the same share of the distance that is left, and three passes, each of whose steps spans the eight lookups of the pass before, so the lookups of the three passes follow each other without gaps at every distance from the light and add up to the shafts. The weight of each lookup is a power of its share of the distance to the light, which fades smoothly toward the light and multiplies across the passes, so the edge of a surface that the lookups of a pixel cross changes its shafts smoothly and no band ends them. The program `shafts3d_combine` adds the shafts to the light of the view, expanding and compressing again the light of a view of 8 bits. Every program also compiles with `stereo`, which draws both eyes of a view of two eyes at once, each in its own layer of the images, with the place of each light on each eye.
@include haylen/3d/stereo3d.glsl
@include haylen/3d/view3d.glsl
@include haylen/3d/tone3d.glsl

@fs shafts3d_mask_fs
@include_block haylen_stereo3d
// The light: its place on the images as a share of their size, as they lie in memory, its distance along the camera, or 0 for a light at infinity, and 1 for a light with a place. The color of the light times the intensity of the shafts. The glow: the radius of the glow around the light as a share of the height of the view, which a tile of a capture scales to the height of the whole image, the aspect of the view and the depth that the depth image holds where no surface drew. The area: 1 over the size of the image of half the size. The numbers of the view that turn a depth into a distance, whose size row holds the size of the view in pixels.
// With `stereo`, the block holds these eight rows for each eye, the first eye first.
layout(binding=0) uniform haylen_shafts3d_mask_params {
#ifdef HAYLEN_STEREO
    vec4 eye_mask[16];
#else
    vec4 light;
    vec4 light_color;
    vec4 glow;
    vec4 area;
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
#endif
};
#ifdef HAYLEN_STEREO
#define light eye_mask[haylen_eye * 8]
#define light_color eye_mask[haylen_eye * 8 + 1]
#define glow eye_mask[haylen_eye * 8 + 2]
#define area eye_mask[haylen_eye * 8 + 3]
#define view_size eye_mask[haylen_eye * 8 + 4]
#define view_offsets eye_mask[haylen_eye * 8 + 6]
#define view_depth eye_mask[haylen_eye * 8 + 7]
#endif
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture depth_image;
layout(binding=0) uniform sampler depth_sampler;

out vec4 frag_color;

@include_block haylen_view3d

// Whether no surface hides the light at a pixel of the depth image: no surface drew there, or for a light with a place, the surface there lies past the light.
float sees(ivec2 pixel) {
    float depth = texelFetch(haylen_layer_sampler(depth_image, depth_sampler), haylen_layer_texel(min(pixel, ivec2(view_size.xy) - 1)), 0).r;
    bool past = light.w > 0.5 && haylen_view_distance(depth, view_size, view_offsets, view_depth) >= light.z;
    return depth == glow.z || past ? 1.0 : 0.0;
}

void main() {
    ivec2 first = ivec2(gl_FragCoord.xy) * 2;
    float seen = (sees(first) + sees(first + ivec2(1, 0)) + sees(first + ivec2(0, 1)) + sees(first + ivec2(1, 1))) * 0.25;
    vec2 place = gl_FragCoord.xy * area.xy;
    float reach = clamp(1.0 - length((place - light.xy) * vec2(glow.y, 1.0)) / glow.x, 0.0, 1.0);
    frag_color = vec4(light_color.rgb * seen * reach * reach, 1.0);
}
@end

@fs shafts3d_blur_fs
@include_block haylen_stereo3d
// The light: its place on the images as a share of their size. The settings: 1 over the size of the images, and the share of the stride that each lookup of the pass moves by, which each pass multiplies by 8. The way: the power of the share of the distance to the light that weighs each lookup, the share of the way to the light that the lookups stop short of, and the most pixels of the images that a lookup lands away from its pixel, 0 for no bound.
// With `stereo`, the block holds these three rows for each eye, the first eye first.
layout(binding=0) uniform haylen_shafts3d_blur_params {
#ifdef HAYLEN_STEREO
    vec4 eye_blur[6];
#else
    vec4 light;
    vec4 settings;
    vec4 way;
#endif
};
#ifdef HAYLEN_STEREO
#define light eye_blur[haylen_eye * 3]
#define settings eye_blur[haylen_eye * 3 + 1]
#define way eye_blur[haylen_eye * 3 + 2]
#endif
layout(binding=0) uniform haylen_layer_texture source_image;
layout(binding=0) uniform sampler source_sampler;

out vec4 frag_color;

void main() {
    // A tile of a capture gathers the glow at most its reach away, which shortens the way of a pixel far from the light alike in every tile.
    vec2 place = gl_FragCoord.xy * settings.xy;
    vec2 away = place - light.xy;
    float share = 1.0 - way.y;
    if (way.z > 0.0) {
        share = min(share, way.z / max(length(away / settings.xy), 1e-4));
    }
    float stride = -log(1.0 - share) * 0.125 * settings.z;

    // A lookup at a share of the distance to the light weighs that share to the power of the way, so the weights of the three passes multiply into the weight of each of the 512 places.
    vec3 sum = vec3(0.0);
    float weights = 0.0;
    for (int index = 0; index < 8; ++index) {
        float steps = stride * float(index);
        float weight = exp(-steps * way.x);
        sum += textureLod(haylen_layer_sampler(source_image, source_sampler), haylen_layer_point(light.xy + away * exp(-steps)), 0.0).rgb * weight;
        weights += weight;
    }
    frag_color = vec4(sum / weights, 1.0);
}
@end

@fs shafts3d_combine_fs
@include_block haylen_stereo3d
// The settings: 1 for a view whose light is compressed as x / (1 + x), as in a view of 8 bits, and 1 over the size of the view.
layout(binding=0) uniform shafts3d_combine_params {
    vec4 settings;
};
@sampler_type light_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;
layout(binding=1) uniform haylen_layer_texture shafts_image;
layout(binding=1) uniform sampler shafts_sampler;

out vec4 frag_color;

@include_block haylen_tone3d

void main() {
    vec4 light = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0);
    vec3 shafts = textureLod(haylen_layer_sampler(shafts_image, shafts_sampler), haylen_layer_point(gl_FragCoord.xy * settings.yz), 0.0).rgb;
    vec3 color = settings.x > 0.5 ? haylen_expand_light(light.rgb) : light.rgb;
    color += shafts;
    if (settings.x > 0.5) {
        color = color / (1.0 + color);
    }
    frag_color = vec4(color, light.a);
}
@end

@program shafts3d_mask stereo3d_vs shafts3d_mask_fs
@program shafts3d_blur stereo3d_vs shafts3d_blur_fs
@program shafts3d_combine stereo3d_vs shafts3d_combine_fs
@variants shafts3d_mask [stereo]
@variants shafts3d_blur [stereo]
@variants shafts3d_combine [stereo]
