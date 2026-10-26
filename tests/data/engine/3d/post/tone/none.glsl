// The tone mapping `none` of 3D views, which keeps the light as it is, so the output clips it at the peak of the display.
@include haylen/3d/output3d.glsl

@fs none_fs
@include_block haylen_output3d_fragment

vec3 haylen_tone_map(vec3 light) {
    return light;
}

@include_block haylen_output3d_main
@end

@program none haylen_output3d_vs none_fs
