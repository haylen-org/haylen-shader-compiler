// The flares of a lens over a 3D view, the rings and spots that a bright light scatters inside a lens along the line from the light through the middle of the view. The program `flare3d_visibility` measures, into one texel of an image for each light, the share of points around the light where the depth of the view sees past it, so a light fades out as a surface slides in front of it. The program `flare3d` draws one element of the flare of one light as a square that the blend of its pipeline adds to an image of the flares, faded by the texel of its light, and `flare3d_combine` adds that image to the light of the view, expanding and compressing again the light of a view of 8 bits. An element lies along the line by its distance, 0 at the light, 1 at the middle and 2 at the mirror of the light, sized as a share of the height of the view, with an image of its own or a soft disc. The line runs through the middle of the whole image that a tile of a capture draws a part of, and each tile draws the part of each element that falls inside it. Every program takes `stereo` for a view of two eyes, which draws both eyes in each pass of two views into images that are arrays of two layers, the image of what the view sees of each light among them, with the place, the color and the numbers of the view of each eye in arrays that the eye picks.
@include haylen/3d/stereo3d.glsl
@include haylen/3d/view3d.glsl
@include haylen/3d/tone3d.glsl

@vs flare3d_vs
@requires multiview feature=stereo
// The light: its place in the clip space of the whole image divided by w. The color of the light times the intensity of the flare. The element: its distance along the line, its size, the aspect of the whole image and 1 for an element with an image. The place: the scale and the middle of the view in the clip space of the whole image, which take a place of the whole image into the clip space of the view. The texel of the light in the image of what the view sees of each light. A view of two eyes holds the place and the color of the light for each eye, and reads what each eye sees in the layer of the eye.
layout(binding=1) uniform haylen_flare3d_vs_params {
#ifdef HAYLEN_STEREO
    vec4 eye_light[2];
    vec4 eye_light_color[2];
#else
    vec4 light;
    vec4 light_color;
#endif
    vec4 element;
    vec4 place;
    vec4 seen_at;
};
@sample_type seen_image float
@sampler_type seen_sampler nonfiltering
#ifdef HAYLEN_STEREO
layout(binding=1) uniform texture2DArray seen_image;
#define light eye_light[gl_ViewIndex]
#define light_color eye_light_color[gl_ViewIndex]
#else
layout(binding=1) uniform texture2D seen_image;
#endif
layout(binding=1) uniform sampler seen_sampler;

out vec2 uv;
out vec4 flare_color;

void main() {
#ifdef HAYLEN_STEREO
    float seen = texelFetch(sampler2DArray(seen_image, seen_sampler), ivec3(int(seen_at.x), 0, int(gl_ViewIndex)), 0).r;
#else
    float seen = texelFetch(sampler2D(seen_image, seen_sampler), ivec2(int(seen_at.x), 0), 0).r;
#endif
    int index = gl_VertexIndex % 6;
    vec2 corner = vec2(index == 1 || index == 2 || index == 4 ? 1.0 : -1.0, index == 2 || index == 4 || index == 5 ? 1.0 : -1.0);
    vec2 center = light.xy * (1.0 - element.x);
    vec2 half_size = vec2(element.y / element.z, element.y);
    vec2 whole = center + corner * half_size * (seen > 0.0 ? 1.0 : 0.0);
    gl_Position = vec4((whole - place.zw) * place.xy, 0.0, 1.0);
    uv = corner * 0.5 + 0.5;
    flare_color = vec4(light_color.rgb * seen, element.w);
}
@end

@fs flare3d_visibility_fs
@include_block haylen_stereo3d

// The light: its place in the clip space of the view divided by w, its distance along the camera, or 0 for a light at infinity, and 1 while it lies in front of the camera. The occlusion: the radius in pixels of the points that it reads, the depth that the depth image holds where no surface drew and 1 for a light with a place. The numbers of the view that turn a depth into a distance, whose size row holds the size of the view in pixels. A view of two eyes holds the light and the numbers of each eye, which a light that one eye does not see in front of it holds with a 0 in the last number of its light.
layout(binding=0) uniform haylen_flare3d_visibility_params {
#ifdef HAYLEN_STEREO
    vec4 eye_light[2];
    vec4 occlusion;
    vec4 eye_view_size[2];
    vec4 eye_view_projection[2];
    vec4 eye_view_offsets[2];
    vec4 eye_view_depth[2];
#else
    vec4 light;
    vec4 occlusion;
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
#endif
};
#ifdef HAYLEN_STEREO
#define light eye_light[haylen_eye]
#define view_size eye_view_size[haylen_eye]
#define view_projection eye_view_projection[haylen_eye]
#define view_offsets eye_view_offsets[haylen_eye]
#define view_depth eye_view_depth[haylen_eye]
#endif
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture depth_image;
layout(binding=0) uniform sampler depth_sampler;

out vec4 frag_color;

@include_block haylen_view3d

// Whether no surface hides the light at a pixel of the view: no surface drew there, or for a light with a place, the surface there lies past the light. A pixel outside the view hides the light.
float sees(ivec2 pixel) {
    bool inside = all(greaterThanEqual(pixel, ivec2(0))) && all(lessThan(pixel, ivec2(view_size.xy)));
    float depth = texelFetch(haylen_layer_sampler(depth_image, depth_sampler), haylen_layer_texel(clamp(pixel, ivec2(0), ivec2(view_size.xy) - 1)), 0).r;
    bool past = occlusion.z > 0.5 && haylen_view_distance(depth, view_size, view_offsets, view_depth) >= light.z;
    return inside && (depth == occlusion.y || past) ? 1.0 : 0.0;
}

// The light sits at the middle of the pixel that its place in clip space falls on.
void main() {
    vec2 pixel = vec2(light.x * 0.5 + 0.5, 0.5 - light.y * 0.5) * view_size.xy;
    float seen = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            seen += sees(ivec2(pixel + vec2(float(x), float(y)) * occlusion.x * 0.5));
        }
    }
    frag_color = vec4(seen / 25.0 * light.w);
}
@end

@fs flare3d_fs
layout(binding=0) uniform texture2D element_image;
layout(binding=0) uniform sampler element_sampler;

in vec2 uv;
in vec4 flare_color;
out vec4 frag_color;

void main() {
    // The image of the element is read before the soft disc takes its place, so its lookup keeps the slopes of its coordinates in every pixel.
    vec3 image = texture(sampler2D(element_image, element_sampler), uv).rgb;
    float radius = length(uv * 2.0 - 1.0);
    float disc = 1.0 - smoothstep(0.0, 1.0, radius);
    vec3 shape = flare_color.a > 0.5 ? image : vec3(disc * disc);
    frag_color = vec4(flare_color.rgb * shape, 0.0);
}
@end

@fs flare3d_combine_fs
// The settings: 1 for a view whose light is compressed as x / (1 + x), as in a view of 8 bits.
layout(binding=0) uniform flare3d_combine_params {
    vec4 settings;
};

@include_block haylen_stereo3d

@sampler_type light_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;
@sampler_type flares_sampler nonfiltering
layout(binding=1) uniform haylen_layer_texture flares_image;
layout(binding=1) uniform sampler flares_sampler;

out vec4 frag_color;

@include_block haylen_tone3d

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 light = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(pixel), 0);
    vec3 flares = texelFetch(haylen_layer_sampler(flares_image, flares_sampler), haylen_layer_texel(pixel), 0).rgb;
    vec3 color = settings.x > 0.5 ? haylen_expand_light(light.rgb) : light.rgb;
    color += flares;
    if (settings.x > 0.5) {
        color = color / (1.0 + color);
    }
    frag_color = vec4(color, light.a);
}
@end

@program flare3d flare3d_vs flare3d_fs
@program flare3d_combine stereo3d_vs flare3d_combine_fs
@program flare3d_visibility stereo3d_vs flare3d_visibility_fs
@variants * [stereo]
