// A tone mapping of the test project that takes each channel of light x to 1 - exp(-x times the first of the tone settings of the camera), a soft curve that test G3D-010 offers next to the curves of the engine.
@include haylen/3d/output3d.glsl

@fs soft_fs
@include_block haylen_output3d_fragment

vec3 haylen_tone_map(vec3 light) {
    return 1.0 - exp(-light * tone_settings.x);
}

@include_block haylen_output3d_main
@end

@program soft haylen_output3d_vs soft_fs
