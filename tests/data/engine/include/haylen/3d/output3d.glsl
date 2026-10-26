// The output of a 3D view, which draws the image of the view into its area of the destination through the grading and the tone mapping of its camera, in the color space of its output. Every tone mapping, those of the engine and those of apps and plugins, is a source that includes this file, defines `vec3 haylen_tone_map(vec3 light)` between the blocks `haylen_output3d_fragment` and `haylen_output3d_main` of its fragment stage and declares its program with the vertex stage `haylen_output3d_vs`. The tone mapping takes light without channels below 0 in the primaries of the output, after the exposure and the grading of the light, and returns linear colors of the output from 0 to the peak of the display in the first number of `display`, which is 1 on standard range and the headroom of the display for a view on the screen of a window of extended range, and an output of encoded colors clamps what it returns to that peak, while an output of linear colors keeps what lies above it. Its program compiles with the feature `lut` for a camera whose grading ends in a color table, `auto` for a camera whose exposure adapts `additive` for a view of a camera that clears only its depth whose blended surfaces add light to what lies behind it, `layer` for one eye of a view of two eyes, whose image is an array of two layers, and `untoned` for a view whose surfaces without tone mapping lay their light over the toned light, in every combination, so a tone mapping `aces` holds thirty-two programs, from `aces` to `aces_lut_auto_additive_layer_untoned`.
@include haylen/screen.glsl
@include haylen/3d/tone3d.glsl

@feature lut HAYLEN_LUT
@feature auto HAYLEN_AUTO_EXPOSURE
@feature additive HAYLEN_ADDITIVE
@feature layer HAYLEN_LAYER
@feature untoned HAYLEN_UNTONED
@variants * [lut] [auto] [additive] [layer] [untoned]

@vs haylen_output3d_vs
@include_block haylen_screen_vertex
@end

@block haylen_output3d_fragment
// The settings: the lines that the view covers in the first number, 0 for all of them, 1 for columns and 2 for rows, the parity of those lines in the second, 1 in the third when the camera grades its colors, and in the fourth 1 when the output writes the linear colors of the display for the effects of the display in place of the encoded colors of the output, or 2 when it writes the added light alone in those colors. The area is the rectangle that the view covers, in pixels of the destination from its top-left corner. The grading takes the light through the rows of its matrix of white balance, hue and saturation, then its contrast, in the fourth number of the first row, around middle gray, and after the curve takes the colors through the brightness, in the fourth number of the second row, the lift, the inverse of the gamma and the gain. The fourth number of the third row is the white point of the curve of Reinhard, and the look of AgX is its slope, its power and, in the fourth number of the slope, its saturation, with 1 in the fourth number of the power for a look other than the base. The fourth number of `lut` is 1 for a view of 8 bits, whose image holds its light compressed. The rows of `to_output` take light from the primaries of sRGB to those of the output and the rows of `from_output` back, `output_space` holds the weights of the luminance of the output and in its fourth number 1 when the output encodes its colors with the curve of sRGB, or 2 when it writes the colors of a screen of Display P3 in the primaries of sRGB, whose curve continues below 0 for the colors beyond sRGB, `tone_settings` holds the four numbers of the camera that a tone mapping reads as it likes, and `display` holds the peak of the display in its first number and the layer of the eye that a variant with `layer` reads in its third.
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
    vec4 display;
};
#ifdef HAYLEN_LAYER
layout(binding=0) uniform texture2DArray view_texture;
#else
layout(binding=0) uniform texture2D view_texture;
#endif
layout(binding=0) uniform sampler view_sampler;
#ifdef HAYLEN_AUTO_EXPOSURE
layout(binding=2) uniform texture2D exposure_texture;
layout(binding=2) uniform sampler exposure_sampler;
#endif
#ifdef HAYLEN_ADDITIVE
// The light that the blended surfaces of a view that clears only its depth add to what lies behind them, premultiplied as the image of the view is.
#ifdef HAYLEN_LAYER
layout(binding=3) uniform texture2DArray additive_texture;
#else
layout(binding=3) uniform texture2D additive_texture;
#endif
layout(binding=3) uniform sampler additive_sampler;
#endif
#ifdef HAYLEN_UNTONED
// The light of the surfaces without tone mapping, premultiplied by their alpha, in an image of one layer, since a view that draws them draws each eye apart.
layout(binding=4) uniform texture2D untoned_texture;
layout(binding=4) uniform sampler untoned_sampler;
#endif
#ifdef HAYLEN_LUT
// The color table reads each color at the center of its steps, the scale and the offset of the first two numbers of `lut`, and mixes the graded color in by the strength in its third.
layout(binding=1) uniform texture3D lut_texture;
layout(binding=1) uniform sampler lut_sampler;
#endif

in vec2 uv;
out vec4 frag_color;

@include_block haylen_tone3d

@include_block haylen_encode
@include_block haylen_wide3d
@include_block haylen_srgb
@include_block haylen_lines3d

// Moves light from the primaries of sRGB to those of the output, and back, which a curve that works in other primaries, such as AgX, takes its light and its colors through.
vec3 haylen_to_output(vec3 light) {
    return vec3(dot(to_output_red.rgb, light), dot(to_output_green.rgb, light), dot(to_output_blue.rgb, light));
}

vec3 haylen_from_output(vec3 light) {
    return vec3(dot(from_output_red.rgb, light), dot(from_output_green.rgb, light), dot(from_output_blue.rgb, light));
}

// The light of the view at the point, in the layer of its eye for one eye of a view of two eyes.
vec4 haylen_read_view(vec2 point) {
#ifdef HAYLEN_LAYER
    return texture(sampler2DArray(view_texture, view_sampler), vec3(point, display.z));
#else
    return texture(sampler2D(view_texture, view_sampler), point);
#endif
}

#ifdef HAYLEN_ADDITIVE
vec3 haylen_read_added(vec2 point) {
#ifdef HAYLEN_LAYER
    return texture(sampler2DArray(additive_texture, additive_sampler), vec3(point, display.z)).rgb;
#else
    return texture(sampler2D(additive_texture, additive_sampler), point).rgb;
#endif
}
#endif
@end

@block haylen_output3d_main
// Hands the colors of the output on, or the linear colors of the display for a view whose effects of the display run after its output. A view on a screen of Display P3 fits its light into that gamut and hands it back in the primaries of sRGB, with channels below 0 for the colors beyond sRGB.
vec3 haylen_finish_output(vec3 encoded) {
    if (output_space.a > 1.5) {
        vec3 light = haylen_from_output(haylen_decode_srgb(encoded));
        return settings.w > 0.5 ? light : haylen_encode_extended(light);
    }

    return settings.w > 0.5 && output_space.a > 0.5 ? haylen_decode_srgb(encoded) : encoded;
}

// Takes light without its alpha through the exposure, the grading, the curve and the encoding of the output, and back to linear colors of the display for a view whose effects of the display run after its output.
vec3 haylen_output_light(vec3 straight, float exposure) {
    if (lut.w > 0.5) {
        straight = haylen_expand_light(straight);
    }
    straight *= exposure;
    bool graded = settings.z > 0.5;
    if (graded) {
        straight = haylen_grade_light(straight, grade_red, grade_green, grade_blue);
    }

    vec3 shown = haylen_fit_gamut(haylen_to_output(straight), output_space.rgb);
    if (graded) {
        shown = haylen_contrast(shown, grade_red.a);
    }

    // An output of linear colors keeps light above the peak for a render target of floats that later passes read as light, while an output of encoded colors stops at the peak, whose encoding continues the curve of sRGB past 1 above standard range.
    bool encodes = output_space.a > 0.5;
    float peak = display.x;
    shown = encodes ? clamp(haylen_tone_map(shown), 0.0, peak) : max(haylen_tone_map(shown), vec3(0.0));

    // The grading of the screen works on the encoded colors, where the lift, the gamma and the gain act on what a person sees as darks, middle tones and lights.
    vec3 encoded = encodes ? haylen_encode_srgb(shown) : shown;
    if (graded) {
        float top = haylen_encode_srgb(vec3(peak)).x;
        encoded *= grade_green.a;
        encoded = pow(max(encoded * gain.rgb + lift.rgb * (1.0 - encoded), vec3(0.0)), inverse_gamma.rgb);
        encoded = encodes ? clamp(encoded, 0.0, top) : encoded;
#ifdef HAYLEN_LUT
        // The color table covers the colors up to white, and the colors above white keep how far they lie above it.
        vec3 standard = min(encoded, vec3(1.0));
        vec3 table = texture(sampler3D(lut_texture, lut_sampler), standard * lut.x + lut.y).rgb;
        encoded = clamp(mix(standard, table, lut.z) + (encoded - standard), 0.0, top);
#endif
    }

    return haylen_finish_output(encoded);
}

#ifdef HAYLEN_UNTONED
// Takes the light of a surface without tone mapping, without its alpha, into the colors of the output as it is, without the exposure, the grading and the curve of the view, so an unlit color shows as it is written.
vec3 haylen_output_untoned(vec3 straight) {
    if (lut.w > 0.5) {
        straight = haylen_expand_light(straight);
    }

    bool encodes = output_space.a > 0.5;
    vec3 shown = haylen_fit_gamut(haylen_to_output(straight), output_space.rgb);
    shown = encodes ? clamp(shown, 0.0, display.x) : max(shown, vec3(0.0));
    return haylen_finish_output(encodes ? haylen_encode_srgb(shown) : shown);
}
#endif

// The image holds light premultiplied by its alpha, which takes its curve and its encoding without its alpha and is premultiplied again. A view of half floats keeps the colors of textures of Display P3 that sRGB cannot show, and the light of the view comes into the gamut of the output with its hue kept before its contrast and its curve. An eye of a stereo view that covers alternate columns or rows of the display leaves the lines of the other eye, which the coordinates of the area give in the turn of the display.
void main() {
    if (haylen_skips_line(settings.xy, area, uv)) {
        discard;
    }

    vec4 light = haylen_read_view(uv);
    float exposure = 1.0;
#ifdef HAYLEN_AUTO_EXPOSURE
    exposure = exp2(texture(sampler2D(exposure_texture, exposure_sampler), vec2(0.5)).r);
#endif
#ifdef HAYLEN_ADDITIVE
    // The surfaces cover the share of the pixel in the alpha, which takes their light with the share of the added light that falls on them, and the added light that falls on the rest of the pixel adds to what lies behind the view through the same curve, without what the curve gives to no light, so a pixel that nothing lights adds nothing. A view whose effects of the display run after its output draws that added light alone into an image of its own as well, with 2 in the fourth number of the settings.
    vec3 added = haylen_read_added(uv);
    vec3 uncovered = haylen_output_light(added, exposure) - haylen_output_light(vec3(0.0), exposure);
    if (settings.w > 1.5) {
        frag_color = vec4(uncovered, 0.0);
        return;
    }

    vec3 covered = light.rgb - (1.0 - light.a) * added;
    vec3 straight = light.a > 0.0 ? covered / light.a : vec3(0.0);
    frag_color = vec4(haylen_output_light(straight, exposure) * light.a + uncovered * (1.0 - light.a), light.a);
#else
    vec3 straight = light.a > 0.0 ? light.rgb / light.a : vec3(0.0);
    frag_color = vec4(haylen_output_light(straight, exposure) * light.a, light.a);
#endif
#ifdef HAYLEN_UNTONED
    // The surfaces without tone mapping lay their light over the toned light of the view by their alpha, in the colors of the output.
    vec4 untoned = texture(sampler2D(untoned_texture, untoned_sampler), uv);
    vec3 shown_untoned = untoned.a > 0.0 ? haylen_output_untoned(untoned.rgb / untoned.a) * untoned.a : vec3(0.0);
    frag_color = vec4(frag_color.rgb * (1.0 - untoned.a) + shown_untoned, frag_color.a * (1.0 - untoned.a) + untoned.a);
#endif
}
@end
