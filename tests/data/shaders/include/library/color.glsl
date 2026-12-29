// The colors that several shaders share, which each stage pastes once.
@block srgb
vec3 to_linear(vec3 color) {
    return mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), color));
}

vec3 to_srgb(vec3 color) {
    return mix(color * 12.92, 1.055 * pow(color, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), color));
}
@end

@block luminance
@include_block srgb
float luminance(vec3 color) {
    return dot(to_linear(color), vec3(0.2126, 0.7152, 0.0722));
}
@end
