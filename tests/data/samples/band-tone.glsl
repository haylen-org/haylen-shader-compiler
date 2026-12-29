// A tone mapping of the test project that rolls light off with the soft curve of the first tone setting of the camera and then steps its brightness into as many flat bands as the second setting, with edges as soft as the third, the look of a cartoon that test PLG-029 offers.
@include haylen/3d/output3d.glsl

@fs band_fs
@include_block haylen_output3d_fragment

vec3 haylen_tone_map(vec3 light) {
    vec3 curve = 1.0 - exp(-light * tone_settings.x);
    float brightness = dot(curve, vec3(0.2126, 0.7152, 0.0722));
    float bands = max(tone_settings.y, 1.0);
    float softness = clamp(tone_settings.z, 0.01, 1.0) * 0.5;
    float level = brightness * bands;
    float base = floor(level);
    float banded = (base + smoothstep(0.5 - softness, 0.5 + softness, level - base)) / bands;
    return curve * (banded / max(brightness, 1.0e-4));
}

@include_block haylen_output3d_main
@end

@program band haylen_output3d_vs band_fs
