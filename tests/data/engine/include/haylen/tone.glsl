// The decoding of sRGB values into linear light, which a program pastes in with `@include_block haylen_srgb`. The curve decodes the size of each value and keeps its sign, so the values of a texture of Display P3 below 0 decode as the mirror of those above it, and the power always takes a positive base.
@block haylen_srgb
vec3 haylen_decode_srgb(vec3 encoded) {
    vec3 size = abs(encoded);
    vec3 low = size / 12.92;
    vec3 high = pow((size + 0.055) / 1.055, vec3(2.4));
    return sign(encoded) * mix(high, low, vec3(lessThanEqual(size, vec3(0.04045))));
}
@end

// The encoding of linear colors with the curve of sRGB, which a program pastes in with `@include_block haylen_encode`. Only values past the linear segment take the curve, which are positive, so the power takes a base that cannot be negative.
@block haylen_encode
vec3 haylen_encode_srgb(vec3 linear) {
    vec3 low = linear * 12.92;
    vec3 high = 1.055 * pow(max(linear, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055;
    return mix(high, low, vec3(lessThanEqual(linear, vec3(0.0031308))));
}
@end

// The curves that take linear light, which knows no top, to the linear colors of a display, which the tone mappings of every renderer share, and which a program pastes in with `@include_block haylen_tone`. Each curve takes the peak of the display, the brightest light that it shows as a multiple of the white of standard content, which is 1 on a display of standard range, and returns colors from 0 to that peak that may reach a little past them, which the output clamps. A curve on a peak of 1 is the curve of standard range, and a higher peak keeps its middle gray where standard range puts it and rolls the bright light off toward the peak instead of toward white.
@block haylen_tone
// The polynomial that follows the sigmoid of AgX over its range of exposure.
vec3 haylen_agx_contrast(vec3 x) {
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}

// AgX works in the primaries of Rec. 2020, which hold every color of Display P3: it insets them toward white, takes the light of the primaries of sRGB as stops from 12.47 below middle gray to 4.03 above it through its sigmoid, outsets the primaries and returns to the primaries of sRGB, so bright light rolls off toward white without a hard edge or a shift of hue. Above standard range the curve takes the light over the peak and grows its colors by the peak, which keeps the shape of the curve over the range of the display and middle gray within a few hundredths of where standard range puts it. A look other than the base grades the encoded values of the curve by the slope, the power and, in the fourth number of the slope, the saturation of the decision lists of the ASC, and 1 in the fourth number of the power says that there is one.
vec3 haylen_agx(vec3 light, vec4 look_slope, vec4 look_power, float peak) {
    const mat3 to_rec2020 = mat3(vec3(0.6274039, 0.0690973, 0.0163914), vec3(0.3292830, 0.9195404, 0.0880133), vec3(0.0433131, 0.0113623, 0.8955953));
    const mat3 inset = mat3(vec3(0.856627153315983, 0.137318972929847, 0.11189821299995), vec3(0.0951212405381588, 0.761241990602591, 0.0767994186031903), vec3(0.0482516061458583, 0.101439036467562, 0.811302368396859));
    const mat3 outset = mat3(vec3(1.1271005818144368, -0.1413297634984383, -0.14132976349843826), vec3(-0.11060664309660323, 1.157823702216272, -0.11060664309660294), vec3(-0.016493938717834573, -0.016493938717834257, 1.2519364065950405));
    const mat3 to_srgb = mat3(vec3(1.6604910, -0.1245505, -0.0181508), vec3(-0.5876411, 1.1328999, -0.1005789), vec3(-0.0728499, -0.0083494, 1.1187297));
    const float min_stops = -12.47393;
    const float max_stops = 4.026069;

    vec3 color = inset * (to_rec2020 * (light / peak));
    color = clamp((log2(max(color, vec3(1e-10))) - min_stops) / (max_stops - min_stops), 0.0, 1.0);
    color = haylen_agx_contrast(color);
    if (look_power.a > 0.5) {
        float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
        color = pow(max(color * look_slope.rgb, vec3(0.0)), look_power.rgb);
        color = luma + look_slope.a * (color - luma);
    }

    color = pow(max(outset * color, vec3(0.0)), vec3(2.2));
    return peak * (to_srgb * color);
}

// The rational curve of the fit of the reference transforms of ACES, and the light that the curve takes to a value below its top, which solves its quadratic.
vec3 haylen_aces_curve(vec3 light) {
    vec3 numerator = light * (light + 0.0245786) - 0.000090537;
    vec3 denominator = light * (0.983729 * light + 0.4329510) + 0.238081;
    return numerator / denominator;
}

float haylen_aces_inverse(float value) {
    float a = 1.0 - 0.983729 * value;
    float b = 0.0245786 - 0.4329510 * value;
    float c = -(0.000090537 + 0.238081 * value);
    return (-b + sqrt(b * b - 4.0 * a * c)) / (2.0 * a);
}

// The fit of the reference rendering and output transforms of ACES: the light of the primaries of sRGB goes into the working primaries of ACES, through the curve of the transforms and back. Above standard range the curve runs on the light scaled so middle gray reaches the same color as on standard range once the colors grow by the peak, which keeps the darks and the middle tones and leaves the room up to the peak to the bright light.
vec3 haylen_aces(vec3 light, float peak) {
    const mat3 to_aces = mat3(vec3(0.59719, 0.07600, 0.02840), vec3(0.35458, 0.90834, 0.13383), vec3(0.04823, 0.01566, 0.83777));
    const mat3 to_srgb = mat3(vec3(1.60475, -0.10208, -0.00327), vec3(-0.53108, 1.10813, -0.07276), vec3(-0.07367, -0.00605, 1.07602));

    float gray = haylen_aces_curve(vec3(0.18)).x;
    float scale = haylen_aces_inverse(gray / peak) / 0.18;
    vec3 color = to_aces * (light * scale);
    return peak * (to_srgb * haylen_aces_curve(color));
}

// The extended curve of Reinhard compresses each channel on its own, so the white point reaches the peak and a bright color rolls toward the peak as its channels near it, while dim light stays close to itself on every peak.
vec3 haylen_reinhard(vec3 light, float white, float peak) {
    vec3 scaled = light / peak;
    float scaled_white = white / peak;
    return peak * scaled * (1.0 + scaled / (scaled_white * scaled_white)) / (1.0 + scaled);
}

// The filmic curve of Hejl and Burgess-Dawson, which gives the encoded values of a film print, so its result goes back to linear light through a gamma of 2.2, and the light that the curve takes to a value below 1, which solves its quadratic.
vec3 haylen_cineon_curve(vec3 light) {
    vec3 color = max(light - 0.004, vec3(0.0));
    color = (color * (6.2 * color + 0.5)) / (color * (6.2 * color + 1.7) + 0.06);
    return pow(color, vec3(2.2));
}

float haylen_cineon_inverse(float value) {
    float encoded = pow(value, 1.0 / 2.2);
    float a = 6.2 * (1.0 - encoded);
    float b = 0.5 - 1.7 * encoded;
    return (-b + sqrt(b * b + 0.24 * a * encoded)) / (2.0 * a) + 0.004;
}

// The curve of Cineon above standard range runs on the light scaled so middle gray reaches the same color as on standard range once the colors grow by the peak.
vec3 haylen_cineon(vec3 light, float peak) {
    float gray = haylen_cineon_curve(vec3(0.18)).x;
    float scale = haylen_cineon_inverse(gray / peak) / 0.18;
    return peak * haylen_cineon_curve(light * scale);
}

// The neutral curve keeps light below 0.76 as it is, apart from a small offset of the darkest channel, and compresses the light above it toward the peak, desaturating what it compresses, so base colors under a light of 1 keep their colors.
vec3 haylen_neutral(vec3 light, float peak) {
    const float compression_start = 0.76;
    const float desaturation = 0.15;

    float lowest = min(light.r, min(light.g, light.b));
    float offset = lowest < 0.08 ? lowest - 6.25 * lowest * lowest : 0.04;
    vec3 color = light - offset;
    float top = max(color.r, max(color.g, color.b));
    if (top < compression_start) {
        return color;
    }

    float headroom = peak - compression_start;
    float new_top = peak - headroom * headroom / (top + headroom - compression_start);
    color *= new_top / top;
    float toward_white = 1.0 - 1.0 / (desaturation * (top - new_top) + 1.0);
    return mix(color, vec3(new_top), toward_white);
}
@end
