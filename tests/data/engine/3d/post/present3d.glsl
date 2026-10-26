// The copies of the colors of a 3D view whose camera runs effects of the display or the output: the encoding of the linear colors of the display into the colors of the output for the effects of the output, and the copy of the colors that the last effect returned into the area of the view in the destination, which encodes them there when no effect of the output ran. The program compiles with the feature `additive` for a view that keeps the light that its blended surfaces add to what lies behind it, whose colors hold that light, which the image of the added light holds alone, so the encoding takes it apart from the colors that the surfaces cover. A view of two eyes encodes the colors of both eyes at once in passes of two views with the feature `stereo`, and copies the colors of each eye into its destination with the feature `layer`, which reads the layer of the eye that the third number of `display` names.
@include haylen/3d/stereo3d.glsl
@include haylen/3d/tone3d.glsl

@feature additive HAYLEN_ADDITIVE
@feature layer HAYLEN_LAYER
@variants * [additive] [stereo|layer]

@fs present3d_fs
// The settings: the lines that the view covers in its first two numbers, as `haylen_lines3d` reads them, 1 in the third to encode linear colors with the curve of sRGB, and 1 in the fourth when the image holds the added light alone, which covers nothing. The area is the rectangle that the view covers in pixels of the destination, the first number of `display` is the peak of the display, the brightest light that the colors reach, which is 1 on standard range, its second number is 1 for a view on a screen of Display P3, whose linear colors of sRGB reach below 0 for the colors beyond sRGB, and its third number is the layer of the eye that the variant `layer` reads.
layout(binding=0) uniform present3d_params {
    vec4 settings;
    vec4 area;
    vec4 display;
};

@include_block haylen_stereo3d

#ifdef HAYLEN_LAYER
layout(binding=0) uniform texture2DArray colors_image;
#else
layout(binding=0) uniform haylen_layer_texture colors_image;
#endif
layout(binding=0) uniform sampler colors_sampler;
#ifdef HAYLEN_ADDITIVE
#ifdef HAYLEN_LAYER
layout(binding=1) uniform texture2DArray additive_image;
#else
layout(binding=1) uniform haylen_layer_texture additive_image;
#endif
layout(binding=1) uniform sampler additive_sampler;
#endif

in vec2 uv;
out vec4 frag_color;

@include_block haylen_encode
@include_block haylen_wide3d
@include_block haylen_lines3d

// Reads an image of the colors at the point, in the layer of the eye of the pixel in a pass of two views, or in the layer of the eye that `display` names for the copy of one eye.
#ifdef HAYLEN_LAYER
#define read_colors(image, image_sampler, point) texture(sampler2DArray(image, image_sampler), vec3(point, display.z))
#else
#define read_colors(image, image_sampler, point) texture(haylen_layer_sampler(image, image_sampler), haylen_layer_point(point))
#endif

// Encodes linear colors of the display within its gamut up to its peak.
vec3 encode_display(vec3 linear) {
    if (display.y > 0.5) {
        return haylen_encode_extended(haylen_clamp_display_p3(linear, display.x));
    }

    return haylen_encode_srgb(clamp(linear, 0.0, display.x));
}

// The image holds colors premultiplied by their alpha, which take their encoding without their alpha and are premultiplied again, and the added light that falls where the surfaces do not cover the pixel takes its encoding on its own.
void main() {
    if (haylen_skips_line(settings.xy, area, uv)) {
        discard;
    }

    vec4 color = read_colors(colors_image, colors_sampler, uv);
    if (settings.z < 0.5) {
        frag_color = color;
        return;
    }

    if (settings.w > 0.5) {
        frag_color = vec4(encode_display(color.rgb), color.a);
        return;
    }

    vec3 covered = color.rgb;
    vec3 added = vec3(0.0);
#ifdef HAYLEN_ADDITIVE
    added = read_colors(additive_image, additive_sampler, uv).rgb;
    covered -= (1.0 - color.a) * added;
#endif
    vec3 straight = color.a > 0.0 ? covered / color.a : vec3(0.0);
    vec3 encoded = encode_display(straight) * color.a + encode_display(added) * (1.0 - color.a);
    frag_color = vec4(encoded, color.a);
}
@end

@program present3d stereo3d_vs present3d_fs
