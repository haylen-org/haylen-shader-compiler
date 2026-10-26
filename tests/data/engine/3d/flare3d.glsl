// The flares of a lens over a 3D view, the rings and spots that a bright light scatters inside a lens along the line from the light through the middle of the view. The program `flare3d_visibility` measures, into one texel of an image for each light, the share of points around the light where the depth of the view sees past it, so a light fades out as a surface slides in front of it. The program `flare3d` draws one element of the flare of one light as a square that the blend of its pipeline adds to an image of the flares, faded by the texel of its light, and `flare3d_combine` adds that image to the light of the view, expanding and compressing again the light of a view of 8 bits. An element lies along the line by its distance, 0 at the light, 1 at the middle and 2 at the mirror of the light, sized as a share of the height of the view, with an image of its own or a soft disc. The line runs through the middle of the whole image that a tile of a capture draws a part of, and each tile draws the part of each element that falls inside it.
@include haylen/screen.glsl
@include haylen/view3d.glsl
@include haylen/tone3d.glsl

@vs flare3d_vs
// The light: its place in the clip space of the whole image divided by w. The color of the light times the intensity of the flare. The element: its distance along the line, its size, the aspect of the whole image and 1 for an element with an image. The place: the scale and the middle of the view in the clip space of the whole image, which take a place of the whole image into the clip space of the view. The texel of the light in the image of what the view sees of each light.
layout(binding=1) uniform flare3d_vs_params {
    vec4 light;
    vec4 light_color;
    vec4 element;
    vec4 place;
    vec4 seen_at;
};
@sample_type seen_image float
@sampler_type seen_sampler nonfiltering
layout(binding=1) uniform texture2D seen_image;
layout(binding=1) uniform sampler seen_sampler;

out vec2 uv;
out vec4 flare_color;

void main() {
    float seen = texelFetch(sampler2D(seen_image, seen_sampler), ivec2(int(seen_at.x), 0), 0).r;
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
// The light: its place in the clip space of the view divided by w, its distance along the camera, or 0 for a light at infinity, and 1 while it lies in front of the camera. The occlusion: the radius in pixels of the points that it reads, the depth that the depth image holds where no surface drew and 1 for a light with a place. The numbers of the view that turn a depth into a distance, whose size row holds the size of the view in pixels and 1 when its rows run from the bottom.
layout(binding=0) uniform flare3d_visibility_params {
    vec4 light;
    vec4 occlusion;
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
};
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform texture2D depth_image;
layout(binding=0) uniform sampler depth_sampler;

out vec4 frag_color;

@include_block haylen_view3d

// Whether no surface hides the light at a pixel of the view: no surface drew there, or for a light with a place, the surface there lies past the light. A pixel outside the view hides the light.
float sees(ivec2 pixel) {
    bool inside = all(greaterThanEqual(pixel, ivec2(0))) && all(lessThan(pixel, ivec2(view_size.xy)));
    float depth = texelFetch(sampler2D(depth_image, depth_sampler), clamp(pixel, ivec2(0), ivec2(view_size.xy) - 1), 0).r;
    bool past = occlusion.z > 0.5 && haylen_view_distance(depth, view_size, view_offsets, view_depth) >= light.z;
    return inside && (depth == occlusion.y || past) ? 1.0 : 0.0;
}

// The light sits at the middle of the pixel that its place in clip space falls on.
void main() {
    vec2 pixel = (light.xy * 0.5 + 0.5) * view_size.xy;
    if (view_size.z < 0.5) {
        pixel.y = view_size.y - pixel.y;
    }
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
@sampler_type light_sampler nonfiltering
layout(binding=0) uniform texture2D light_image;
layout(binding=0) uniform sampler light_sampler;
@sampler_type flares_sampler nonfiltering
layout(binding=1) uniform texture2D flares_image;
layout(binding=1) uniform sampler flares_sampler;

out vec4 frag_color;

@include_block haylen_tone3d

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 light = texelFetch(sampler2D(light_image, light_sampler), pixel, 0);
    vec3 flares = texelFetch(sampler2D(flares_image, flares_sampler), pixel, 0).rgb;
    vec3 color = settings.x > 0.5 ? haylen_expand_light(light.rgb) : light.rgb;
    color += flares;
    if (settings.x > 0.5) {
        color = color / (1.0 + color);
    }
    frag_color = vec4(color, light.a);
}
@end

@program flare3d flare3d_vs flare3d_fs
@program flare3d_combine screen_vs flare3d_combine_fs
@program flare3d_visibility screen_vs flare3d_visibility_fs
