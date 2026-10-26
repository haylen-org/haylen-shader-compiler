// The output of a 3D view, which draws the image of the view into its area of the destination through the grading and the tone mapping of its camera, in the color space of its output. Every tone mapping, those of the engine and those of apps and plugins, is a source that includes this file, defines `vec3 haylen_tone_map(vec3 light)` between the blocks `haylen_output3d_fragment` and `haylen_output3d_main` of its fragment stage and declares its program with the vertex stage `haylen_output3d_vs`. The tone mapping takes light without channels below 0 in the primaries of the output, after the exposure and the grading of the light, and returns linear colors of the output from 0 to 1, which an output of encoded colors clamps, while an output of linear colors keeps what lies above 1. Its program compiles with the feature `lut` for a camera whose grading ends in a color table, `auto` for a camera whose exposure adapts, and both, so a tone mapping `aces` holds `aces`, `aces_lut`, `aces_auto` and `aces_lut_auto`.
@include haylen/screen.glsl
@include haylen/tone3d.glsl

@feature lut HAYLEN_LUT
@feature auto HAYLEN_AUTO_EXPOSURE
@variants * [lut] [auto]

@vs haylen_output3d_vs
@include_block haylen_screen_vertex
@end

@block haylen_output3d_fragment
// The settings: the lines that the view covers in the first number, 0 for all of them, 1 for columns and 2 for rows, the parity of those lines in the second, and 1 in the third when the camera grades its colors. The area is the rectangle that the view covers, in pixels of the destination from its top-left corner. The grading takes the light through the rows of its matrix of white balance, hue and saturation, then its contrast, in the fourth number of the first row, around middle gray, and after the curve takes the colors through the brightness, in the fourth number of the second row, the lift, the inverse of the gamma and the gain. The fourth number of the third row is the white point of the curve of Reinhard, and the look of AgX is its slope, its power and, in the fourth number of the slope, its saturation, with 1 in the fourth number of the power for a look other than the base. The fourth number of `lut` is 1 for a view of 8 bits, whose image holds its light compressed. The rows of `to_output` take light from the primaries of sRGB to those of the output and the rows of `from_output` back, `output_space` holds the weights of the luminance of the output and 1 in its fourth number when the output encodes its colors with the curve of sRGB, and `tone_settings` holds the four numbers of the camera that a tone mapping reads as it likes.
layout(binding=0) uniform output3d_params {
    vec4 settings;
    vec4 area;
    vec4 grade_red;
    vec4 grade_green;
    vec4 grade_blue;
    vec4 lift;
    vec4 inverse_gamma;
    vec4 gain;
    vec4 look_slope;
    vec4 look_power;
    vec4 lut;
    vec4 to_output_red;
    vec4 to_output_green;
    vec4 to_output_blue;
    vec4 from_output_red;
    vec4 from_output_green;
    vec4 from_output_blue;
    vec4 output_space;
    vec4 tone_settings;
};
layout(binding=0) uniform texture2D view_texture;
layout(binding=0) uniform sampler view_sampler;
#ifdef HAYLEN_AUTO_EXPOSURE
layout(binding=2) uniform texture2D exposure_texture;
layout(binding=2) uniform sampler exposure_sampler;
#endif
#ifdef HAYLEN_LUT
// The color table reads each color at the center of its steps, the scale and the offset of the first two numbers of `lut`, and mixes the graded color in by the strength in its third.
layout(binding=1) uniform texture3D lut_texture;
layout(binding=1) uniform sampler lut_sampler;
#endif

in vec2 uv;
out vec4 frag_color;

@include_block haylen_tone3d

// Only values past the linear segment take the curve, which are positive, so the power takes a base that cannot be negative.
vec3 haylen_encode_srgb(vec3 linear) {
    vec3 low = linear * 12.92;
    vec3 high = 1.055 * pow(max(linear, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055;
    return mix(high, low, vec3(lessThanEqual(linear, vec3(0.0031308))));
}

// Moves light from the primaries of sRGB to those of the output, and back, which a curve that works in other primaries, such as AgX, takes its light and its colors through.
vec3 haylen_to_output(vec3 light) {
    return vec3(dot(to_output_red.rgb, light), dot(to_output_green.rgb, light), dot(to_output_blue.rgb, light));
}

vec3 haylen_from_output(vec3 light) {
    return vec3(dot(from_output_red.rgb, light), dot(from_output_green.rgb, light), dot(from_output_blue.rgb, light));
}
@end

@block haylen_output3d_main
// The image holds light premultiplied by its alpha, which takes its curve and its encoding without its alpha and is premultiplied again. A view of half floats keeps the colors of textures of Display P3 that sRGB cannot show, and the light of the view comes into the gamut of the output with its hue kept before its contrast and its curve. An eye of a stereo view that covers alternate columns or rows of the display leaves the lines of the other eye, which the coordinates of the area give in the turn of the display.
void main() {
    if (settings.x > 0.5) {
        vec2 pixel = floor(area.xy + uv * area.zw);
        float line = settings.x > 1.5 ? pixel.y : pixel.x;
        if (mod(line, 2.0) != settings.y) {
            discard;
        }
    }

    vec4 light = texture(sampler2D(view_texture, view_sampler), uv);
    vec3 straight = light.a > 0.0 ? light.rgb / light.a : vec3(0.0);
    if (lut.w > 0.5) {
        straight = haylen_expand_light(straight);
    }
#ifdef HAYLEN_AUTO_EXPOSURE
    straight *= exp2(texture(sampler2D(exposure_texture, exposure_sampler), vec2(0.5)).r);
#endif
    bool graded = settings.z > 0.5;
    if (graded) {
        straight = haylen_grade_light(straight, grade_red, grade_green, grade_blue);
    }

    vec3 shown = haylen_fit_gamut(haylen_to_output(straight), output_space.rgb);
    if (graded) {
        shown = haylen_contrast(shown, grade_red.a);
    }

    // An output of linear colors keeps light above 1 for a render target of floats that later passes read as light, while an output of encoded colors stops at 1.
    bool encodes = output_space.a > 0.5;
    shown = encodes ? clamp(haylen_tone_map(shown), 0.0, 1.0) : max(haylen_tone_map(shown), vec3(0.0));

    // The grading of the screen works on the encoded colors, where the lift, the gamma and the gain act on what a person sees as darks, middle tones and lights.
    vec3 encoded = encodes ? haylen_encode_srgb(shown) : shown;
    if (graded) {
        encoded *= grade_green.a;
        encoded = pow(max(encoded * gain.rgb + lift.rgb * (1.0 - encoded), vec3(0.0)), inverse_gamma.rgb);
        encoded = encodes ? clamp(encoded, 0.0, 1.0) : encoded;
#ifdef HAYLEN_LUT
        vec3 table = texture(sampler3D(lut_texture, lut_sampler), encoded * lut.x + lut.y).rgb;
        encoded = clamp(mix(encoded, table, lut.z), 0.0, 1.0);
#endif
    }

    frag_color = vec4(encoded * light.a, light.a);
}
@end
