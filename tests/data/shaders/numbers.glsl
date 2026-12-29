// The functions of numbers, vectors and matrices, and the bits of floats and integers. Every value comes from a uniform block, so no compiler folds it.
@vs numbers_vs
@include_block numbers_params
in vec3 position;
out vec3 point;

void main() {
    mat3 frame = transpose(mat3(basis));
    point = inverse(frame) * position * determinant(basis);
    gl_Position = basis * vec4(position, 1.0);
}
@end

@block numbers_params
layout(binding=0) uniform numbers_params {
    mat4 basis;
    vec4 a;
    vec4 b;
    ivec4 whole;
};
@end

@fs numbers_fs
@include_block numbers_params
in vec3 point;
layout(location=0) out vec4 frag_color;
layout(location=1) out uvec4 frag_bits;

struct Pair {
    vec2 first;
    float second[2];
};

Pair make_pair(vec4 value) {
    float parts[2] = float[2](value.z, value.w);
    return Pair(value.xy, parts);
}

vec4 waves() {
    vec4 wave = sin(a) + cos(b) + atan(a, b) + atan(b);
    return wave + asin(clamp(a, -1.0, 1.0)) + acos(clamp(b, -1.0, 1.0)) + tan(a);
}

vec4 powers() {
    return exp(a) + exp2(b) + log(abs(a) + 1.0) + log2(abs(b) + 1.0) + sqrt(abs(a)) + inversesqrt(abs(b) + 1.0) + pow(abs(a), vec4(1.5));
}

vec4 steps() {
    vec4 stepped = floor(a) + ceil(b) + trunc(a) + fract(b) + sign(a) + mod(a, b) + round(b);
    return stepped + min(a, b) + max(a, 0.0) + mix(a, b, 0.25) + mix(a, b, greaterThan(a, b)) + step(a, b) + smoothstep(0.0, 1.0, b);
}

vec3 spaces() {
    vec3 across = cross(a.xyz, b.xyz);
    vec3 turned = mat2x3(a.xyz, b.xyz) * across.xy;
    return normalize(across) + reflect(a.xyz, point) + refract(normalize(point), b.xyz, 0.7) + turned * distance(a, b) * length(point);
}

bool compares() {
    bool every = all(lessThan(a, b)) || all(lessThanEqual(a, b)) || all(greaterThanEqual(whole, ivec4(1)));
    return every || any(equal(whole, ivec4(2))) || any(notEqual(whole.xy, whole.zw));
}

void main() {
    Pair pair = make_pair(a);
    const vec3 kScales[3] = vec3[3](vec3(1.0), vec3(0.5), vec3(0.25));
    vec4 sum = waves() + powers() + steps() + vec4(spaces() * kScales[whole.x % 3], pair.second[whole.y & 1] + a[whole.z & 3]);
    frag_color = compares() ? sum : sum.wzyx + pair.first.xyxy;

    uint packed = packHalf2x16(a.xy);
    uint bits = floatBitsToUint(a.x) ^ (uint(whole.x) << 3u) ^ (packed >> 2u);
    vec2 opened = unpackHalf2x16(packed) + uintBitsToFloat(uvec2(bits, packed));
    frag_bits = uvec4(bits, packed | 1u, ~packed & 255u, floatBitsToUint(opened.x + opened.y));
}
@end

@program numbers numbers_vs numbers_fs
