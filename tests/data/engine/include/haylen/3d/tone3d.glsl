@include haylen/tone.glsl

// The fit of a color of light into the gamut of a color space, which a program pastes in with `@include_block haylen_gamut3d`. A color outside the gamut has a channel below 0 there, and the fit moves it toward the gray of the same luminance, by the weights of the luminance of the space, until that channel reaches 0, so it keeps its hue and its brightness and loses only the saturation that the space cannot show. Light without luminance goes to black.
@block haylen_gamut3d
vec3 haylen_fit_gamut(vec3 light, vec3 weights) {
    float lowest = min(light.r, min(light.g, light.b));
    if (lowest >= 0.0) {
        return light;
    }

    float luminance = dot(light, weights);
    if (luminance <= 0.0) {
        return vec3(0.0);
    }

    return luminance + (light - luminance) * (luminance / (luminance - lowest));
}
@end

// The colors of a view on a screen of Display P3, which the screen keeps as colors of sRGB whose curve continues below 0 for the colors beyond sRGB, which a program pastes in with `@include_block haylen_wide3d` after `haylen_encode` of `haylen/tone.glsl`. The curve encodes the size of each value and keeps its sign, and the clamp keeps linear colors of sRGB within the gamut of Display P3 up to a peak. The columns of each matrix are the primaries of one space seen in the other.
@block haylen_wide3d
vec3 haylen_encode_extended(vec3 linear) {
    return sign(linear) * haylen_encode_srgb(abs(linear));
}

vec3 haylen_clamp_display_p3(vec3 linear, float peak) {
    mat3 to_display_p3 = mat3(0.8224620, 0.0331942, 0.0170826, 0.1775379, 0.9668059, 0.0723974, 0.0, 0.0, 0.9105199);
    mat3 to_srgb = mat3(1.2249401, -0.0420569, -0.0196375, -0.2249400, 1.0420568, -0.0786360, 0.0, 0.0, 1.0982736);
    return to_srgb * clamp(to_display_p3 * linear, 0.0, peak);
}
@end

// The lines of the display that an eye of a stereo view leaves to the other eye, which a program pastes in with `@include_block haylen_lines3d`. The first number of `lines` is 0 for a view that covers every line, 1 for one that covers alternate columns and 2 for alternate rows, its second number is the parity of the lines it covers, and `area` is the rectangle of the view in pixels of the destination from its top-left corner, whose coordinates give the lines in the turn of the display.
@block haylen_lines3d
bool haylen_skips_line(vec2 lines, vec4 area, vec2 uv) {
    if (lines.x < 0.5) {
        return false;
    }

    vec2 pixel = floor(area.xy + uv * area.zw);
    float line = lines.x > 1.5 ? pixel.y : pixel.x;
    return mod(line, 2.0) != lines.y;
}
@end

// The expansion of the light that a view of 8 bits keeps compressed as x / (1 + x) on each channel back into light, up to 255 times white for a channel that reached 1, which a program pastes in with `@include_block haylen_expand3d`.
@block haylen_expand3d
vec3 haylen_expand_light(vec3 compressed) {
    return compressed / max(1.0 - compressed, vec3(1.0 / 256.0));
}
@end

// The curves of `haylen/tone.glsl` that take the linear light of a 3D view to the linear colors of a display, the grading of the light before them, the expansion of the light that a view of 8 bits keeps compressed, and the fit of the gamut above, which the output of a view and the tone mappings of `haylen/3d/output3d.glsl` run. A program pastes them into its fragment stage with `@include_block haylen_tone3d`. Each curve takes the peak of the display, the brightest light that it shows as a multiple of the white of standard content, which is 1 on a display of standard range, and returns colors from 0 to that peak that may reach a little past them, which the output clamps. A curve on a peak of 1 is the curve of standard range, and a higher peak keeps its middle gray where standard range puts it and rolls the bright light off toward the peak instead of toward white.
@block haylen_tone3d
// Takes the light through the rows of the matrix of white balance, hue and saturation of a grading.
vec3 haylen_grade_light(vec3 light, vec4 red, vec4 green, vec4 blue) {
    return vec3(dot(red.rgb, light), dot(green.rgb, light), dot(blue.rgb, light));
}

// Takes light without channels below 0 through the contrast of a grading, as a factor of its stops around middle gray.
vec3 haylen_contrast(vec3 light, float contrast) {
    return 0.18 * pow(light / 0.18, vec3(contrast));
}

@include_block haylen_tone
@include_block haylen_gamut3d
@include_block haylen_expand3d
@end
